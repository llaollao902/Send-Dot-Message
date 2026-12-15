/* decoder.c -- streaming Morse decoder.
 *
 * Read docs/MORSE.md first.  The decoder works in two stages.
 *
 * STAGE 1 -- frames (every 5 ms of audio):
 *   * asm mw_goertzel_power: energy at the beep pitch;  asm mw_signal_stats: loudness
 *   * decide "beep or not": the tone must dominate the frame's energy, be loud enough
 *     (relative to the loudest beep heard recently, which decays slowly) and clearly
 *     above the background level measured between beeps
 *   * push the on/off decision into a 64-bit history (asm mw_bits_push); a change of
 *     state counts when the newest 2 frames agree (asm mw_bits_run_length), dated at
 *     the first frame of that run
 *
 * STAGE 2 -- timing (runs of tone and silence, measured in frames):
 *   * estimate the length of one unit from the last ~24 runs (beeps ~ 1 or 3 units,
 *     silences ~ 1, 3 or 7), so uneven or different speeds still work
 *   * a beep >= 2 units is a dash (asm mw_beeps_to_pattern), a silence > 2 units
 *     ends the letter, > 5 units ends the word
 *   * pack the pattern and look the letter up (asm mw_morse_char); unknown -> '#'
 *
 * ---------------------------------------------------------------------------
 * DEFENSE GUIDE -- the 6 steps, and where each one lives in this file
 * ---------------------------------------------------------------------------
 *   1. FRAMES       mw_decoder_feed()   cuts the audio into 5 ms frames
 *                   process_frame()     measures each one (detect.asm)
 *   2. BEEP OR NOT  process_frame()     3 tests + debounce (bits.asm)
 *   3. RUNS         beep_ended()        "beep of N frames", "silence of N frames"
 *   4. SPEED        estimate_unit()     which unit length explains the runs best
 *   5. LETTERS      check_gap(), emit_letter()  lengths -> ".-" (letters.asm) -> 'A'
 *   6. TWO PASSES   mw_decode_samples() a WAV file is decoded twice
 *   (+) PITCH       mw_detect_tone_hz() finds the beep pitch when it is not known
 *
 * The decoder is a STREAMING STATE MACHINE: everything it needs to remember is
 * in mw_decoder_t (decoder.h), and audio can arrive in blocks of any size.  So
 * the same code decodes a WAV file (one big block) and the live microphone
 * (many small blocks): ui_decoder.c calls mw_decoder_feed() in a loop, while
 * main.c / ui_decoder.c call mw_decode_samples() for a file.
 *
 * Units used below:
 *   * lengths are counted in FRAMES (1 frame = 5 ms)
 *   * d->unit = the length of one Morse unit (a dot), in frames.
 *     At 15 WPM: 1 unit = 1.2 / 15 s = 80 ms = 16 frames.
 *   * amplitudes are in sample units: 32768 = full scale = 0 dBFS
 *
 * Likely questions:
 *   Q: Why not just "loud = beep"?   A: claps, voices and music are loud too.
 *      We require the energy to be AT THE PITCH (dominance), above the learned
 *      background at that pitch, and close to the loudest recent beep (echoes).
 *   Q: Why not a fixed speed?        A: humans and other programs do not send
 *      at exactly the Settings speed; the unit is re-fitted after every run.
 *   Q: Why logarithms in the fit?    A: timing errors are proportional (a 3u
 *      dash that is 20 % long is as wrong as a 1u dot 20 % long); on a log
 *      scale both are the same distance, and 1u/3u/7u are evenly comparable.
 *   Q: Known limits?  "TTT" and "S" have the same rhythm up to the speed, so
 *      the first letters of a LIVE message depend on the speed guess; a sudden
 *      speed change can misread one letter; a strong 50 ms echo fills the gaps.
 */
#include "decoder.h"
#include "morse.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ---- tuning (see docs/MORSE.md) ------------------------------------------ */
/* Why these values:
 *   FRAME_SECONDS 5 ms   short enough that a dot (80 ms at 15 WPM, 25 ms even at
 *                        48 WPM) spans many frames, long enough for Goertzel to
 *                        hear the pitch (resolution ~ 1/5 ms = 200 Hz).
 *   CONFIRM_FRAMES 2     debounce: a change of state must last 10 ms.
 *   MIN_BEEP 15 ms       a click or a crackle is shorter than any real dot.
 *   PEAK_RATIO 45 %      an echo or a reflection is quieter than the beep itself.
 *   NOISE_RISE/FALL      the background tracker climbs slowly (so the start of a
 *                        beep does not raise it much) and falls fast (so it
 *                        recovers quickly after a loud noise).
 *   CARRIER 7u and 1 s   a beep longer than the longest Morse element (the 7u
 *                        word gap) and than 1 s is a steady hum, not Morse.
 *   LETTER/WORD/DASH     thresholds HALFWAY between the ideal lengths:
 *                        dash 2u is between 1u and 3u, letter gap 2u is between
 *                        1u and 3u, word gap 5u is between 3u and 7u.  That
 *                        leaves the most room for a sender's sloppy timing. */
#define FRAME_SECONDS    0.005     /* one on/off decision per 5 ms            */
#define MIN_BEEP_SECONDS  0.015     /* shorter beeps are thrown away as noise  */
#define CONFIRM_FRAMES    2         /* a change of state must last 10 ms       */
#define PEAK_RATIO        0.45      /* a beep is >= 45 % of the loudest recent */
#define PEAK_HALF_LIFE    3.0       /* seconds for the remembered peak to halve */
#define LEVEL_HALF_LIFE   0.3       /* seconds, for the input level display    */
#define NOISE_RISE        0.02      /* noise tracker: slow up ...              */
#define NOISE_FALL        0.20      /* ... fast down                           */
#define CARRIER_UNITS     7.0       /* a "beep" longer than 7u ...             */
#define CARRIER_SECONDS   1.0       /* ... and 1 s is a steady tone, not Morse */

#define LETTER_GAP_UNITS  2.0       /* silence > 2u ends the letter            */
#define WORD_GAP_UNITS    5.0       /* silence > 5u ends the word              */
#define DASH_UNITS        2.0       /* beep >= 2u is a dash                    */

#define UNIT_MIN_SECONDS  0.010     /* fit range: 120 WPM ...                  */
#define UNIT_MAX_SECONDS  0.500     /* ... down to 2.4 WPM                     */
#define UNIT_GRID         MW_DEC_UNIT_BINS  /* log-spaced candidates for the unit */
#define FIT_OUTLIER       0.59      /* |log residual| beyond log(1.8) is ignored */
#define FIT_PRIOR         0.5       /* weak pull towards the previous unit     */

/* The speed fit tries units from 10 ms to 500 ms.  FIT_OUTLIER caps how much one
 * strange run (a run more than 1.8x off from every allowed length) can pull the
 * fit; FIT_PRIOR is a weak preference for the previous estimate so the speed
 * does not jump around on one run. */

/* The first speed guess may be anywhere from half the slowest to twice the
 * fastest Settings speed (pass 2 can start from a measured speed outside them). */
#define WPM_GUESS_MIN     (MW_MIN_WPM / 2.0)
#define WPM_GUESS_MAX     (MW_MAX_WPM * 2.0)

static double clampd(double v, double lo, double hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

/* ======================================================================== */
/*  configuration and lifecycle                                             */
/* ======================================================================== */

void mw_dec_cfg_default(mw_dec_cfg_t *c)
{
    memset(c, 0, sizeof *c);
    c->rate = MW_DEFAULT_RATE;
    c->tone_hz = MW_DEFAULT_TONE_HZ;
    c->sensitivity = 5;
    c->initial_wpm = MW_DEFAULT_WPM;
}

/* Rejects settings the decoder cannot work with.  Note tone_hz < rate/2: a pitch
 * above half the sample rate (the Nyquist limit) cannot be represented at all. */
static int cfg_valid(const mw_dec_cfg_t *c)
{
    return c && c->rate >= 8000 && c->rate <= 192000
        && c->tone_hz >= MW_MIN_TONE_HZ && c->tone_hz <= MW_MAX_TONE_HZ
        && c->tone_hz < c->rate / 2.0
        && c->sensitivity >= 1 && c->sensitivity <= 9
        && c->initial_wpm >= WPM_GUESS_MIN && c->initial_wpm <= WPM_GUESS_MAX;
}

/* Stores the unit (frames) and the two read-outs the UI shows.
 * unit = 1.2 / WPM seconds, so WPM = 1.2 / unit_seconds = 1200 / unit_ms. */
static void set_unit(mw_decoder_t *d, double unit)
{
    d->unit = unit;
    d->unit_ms = unit * d->frame_sec * 1000.0;
    d->wpm = 1200.0 / d->unit_ms;
}

/* Everything derived from the configuration; the rest of *d must be zero. */
static void decoder_init(mw_decoder_t *d, const mw_dec_cfg_t *c)
{
    d->cfg = *c;
    d->rate = c->rate;
    d->tone_hz = c->tone_hz;

    /* framing: 5 ms in samples (220 at 44.1 kHz), and its EXACT length in seconds
     * (rounding the sample count makes it slightly different from 5 ms) */
    d->frame_len = (uint32_t)lround(c->rate * FRAME_SECONDS);
    d->frame_sec = (double)d->frame_len / c->rate;
    /* the Goertzel coefficient for detect.asm, computed once, not per frame */
    d->coeff = 2.0 * cos(2.0 * M_PI * c->tone_hz / c->rate);
    /* 15 ms in whole frames, rounded up: 3 at 48 kHz, 4 at 44.1 kHz (where a
     * frame is 4.99 ms, so 3 frames are just under 15 ms).  The -1e-9 stops a
     * rounding error (3.0000000001) from turning an exact 3 into 4. */
    d->min_beep = (uint32_t)ceil(MIN_BEEP_SECONDS / d->frame_sec - 1e-9);

    /* sensitivity 5 is normal; each step stricter multiplies the thresholds by 1.6
     *   k = 1.6^(5 - sensitivity):  sensitivity 1 -> k = 6.6 (strict, needs a clear
     *   beep), 5 -> k = 1, 9 -> k = 0.15 (very sensitive, hears quiet beeps but
     *   also more noise).  Three thresholds scale with k:
     *     abs_floor      the quietest beep accepted (60 = about -55 dBFS at 5)
     *     min_dominance  the share of the frame's energy that must be at the pitch
     *     noise_ratio    how far above the background the beep must be (3x at 5)
     *   peak_decay / level_decay: per-frame factors so that a remembered value
     *   halves in PEAK_HALF_LIFE / LEVEL_HALF_LIFE seconds (0.5^(frames per
     *   half-life) per frame). */
    double k = pow(1.6, 5 - c->sensitivity);
    d->abs_floor = 60.0 * k;                            /* -55 dBFS at 5  */
    d->min_dominance = clampd(0.15 * sqrt(k), 0.03, 0.5);
    d->noise_ratio = fmax(1.5, 3.0 * sqrt(k));
    d->peak_decay = pow(0.5, d->frame_sec / PEAK_HALF_LIFE);
    d->level_decay = pow(0.5, d->frame_sec / LEVEL_HALF_LIFE);

    /* the first speed guess: the Settings speed (or, in pass 2, the measured one) */
    set_unit(d, 1.2 / c->initial_wpm / d->frame_sec);
    d->rms_dbfs = d->tone_dbfs = d->noise_dbfs = -120.0;
}

/* calloc zeroes the whole state (empty text, no history, silence); then
 * decoder_init fills in what depends on the configuration. */
mw_decoder_t *mw_decoder_new(const mw_dec_cfg_t *cfg)
{
    if (!cfg_valid(cfg)) return NULL;
    mw_decoder_t *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    decoder_init(d, cfg);
    return d;
}

void mw_decoder_free(mw_decoder_t *d)
{
    free(d);
}

/* Start over with the same settings (the live screen uses it to clear). */
void mw_decoder_reset(mw_decoder_t *d)
{
    if (!d) return;
    mw_dec_cfg_t c = d->cfg;
    memset(d, 0, sizeof *d);
    decoder_init(d, &c);
}

/* ======================================================================== */
/*  STAGE 2 -- timing, letters and words                                    */
/* ======================================================================== */

/* ---- STAGE 4: the sender's speed ------------------------------------------
 * The decoder never trusts the Settings speed.  It keeps the last 24 runs (beeps
 * AND silences) and asks: "which unit u makes these lengths look most like Morse?"
 * A beep should be 1u or 3u long, a silence 1u, 3u or 7u.
 *
 * Everything is done on LOGARITHMS: log(length) = log(k) + log(u) for the right
 * k in {1, 3, 7}.  So for a candidate lu = log(u), a run's error is
 *     r = | log(length) - log(k) - lu |      (k chosen to make r smallest)
 * r = 0.1 means "10 % off", whatever the length.  The cost is the sum of r^2
 * (least squares), with two safety measures:
 *   * each r is capped at FIT_OUTLIER (log 1.8): one odd run (a long pause
 *     while the sender thinks, a merged echo) cannot drag the whole fit;
 *   * + FIT_PRIOR * (lu - lprev)^2: a weak pull towards the previous unit.
 *
 * Example at 15 WPM (16 frames per unit): runs 16, 16, 48, 48
 *   try u = 16: 16/16=1 (k=1), 48/16=3 (k=3) -> all r ~ 0  -> cost ~ 0  (best)
 *   try u = 8:  16/8=2 is neither 1 nor 3 (r = log 3/2 = 0.41) -> clearly larger
 */

/* Robust cost of explaining every recent run with unit exp(lu). */
static double fit_cost(const mw_decoder_t *d, double lu, double lprev)
{
    static const double lk[3] = { 0.0, 1.0986122886681098, 1.9459101090932196 }; /* log 1,3,7 */
    double cost = FIT_PRIOR * (lu - lprev) * (lu - lprev);
    for (unsigned i = 0; i < d->run_n; i++) {
        int nk = d->run_tone[i] ? 2 : 3;                /* beeps 1u/3u, silences 1u/3u/7u */
        double best = INFINITY;
        /* match the run to its nearest allowed length (1u, 3u or 7u) */
        for (int j = 0; j < nk; j++) {
            double r = fabs(d->run_log[i] - lk[j] - lu);
            if (r < best) best = r;
        }
        if (best > FIT_OUTLIER) best = FIT_OUTLIER;
        cost += best * best;
    }
    return cost;
}

/* Choose the unit that best explains the last runs (least squares on the logs). */
/* The grid of candidate units: exp(lo + g*step) frames for g = 0..UNIT_GRID-1. */
static void unit_grid(const mw_decoder_t *d, double *lo, double *step)
{
    *lo = log(UNIT_MIN_SECONDS / d->frame_sec);
    *step = (log(UNIT_MAX_SECONDS / d->frame_sec) - *lo) / (UNIT_GRID - 1);
}

/* Two steps, called after every run:
 *   1. COARSE: try all 160 candidate units (10 ms .. 500 ms, log-spaced) and keep
 *      the cheapest.  Trying everything avoids getting stuck on a wrong answer
 *      that is only locally good (for example u three times too long, which
 *      would read dashes as dots).
 *   2. FINE: with each run now matched to 1, 3 or 7 units, the least-squares
 *      best lu has a closed form: the average of log(length) - log(k) over the
 *      runs (outliers left out), blended with the previous lu by FIT_PRIOR.
 * Each result is also counted in unit_votes[], a histogram used by
 * typical_wpm() for the second pass. */
static void estimate_unit(mw_decoder_t *d)
{
    static const double lk[3] = { 0.0, 1.0986122886681098, 1.9459101090932196 };
    const double lprev = log(d->unit);
    double lo, step;
    unit_grid(d, &lo, &step);
    const double hi = lo + (UNIT_GRID - 1) * step;

    /* coarse: the best of a log-spaced grid (avoids local minima) */
    double best_lu = lprev, best_cost = fit_cost(d, lprev, lprev);
    for (int g = 0; g < UNIT_GRID; g++) {
        double lu = lo + g * step, cost = fit_cost(d, lu, lprev);
        if (cost < best_cost) { best_cost = cost; best_lu = lu; }
    }

    /* fine: with each run matched to 1, 3 or 7 units, the least-squares unit */
    double sum = FIT_PRIOR * lprev, weight = FIT_PRIOR;
    for (unsigned i = 0; i < d->run_n; i++) {
        int nk = d->run_tone[i] ? 2 : 3, bj = 0;
        double br = INFINITY;
        for (int j = 0; j < nk; j++) {
            double r = fabs(d->run_log[i] - lk[j] - best_lu);
            if (r < br) { br = r; bj = j; }
        }
        if (br <= FIT_OUTLIER) { sum += d->run_log[i] - lk[bj]; weight += 1.0; }
    }
    double lu = clampd(sum / weight, lo, hi);
    set_unit(d, exp(lu));
    d->unit_votes[lround((lu - lo) / step)]++;
}

/* The sender's typical speed: the median of every unit estimate so far, so a
 * short stretch at another speed (or a wrong first guess) does not count. */
static double typical_wpm(const mw_decoder_t *d)
{
    uint64_t total = 0, seen = 0;
    for (int g = 0; g < UNIT_GRID; g++) total += d->unit_votes[g];
    if (total == 0) return d->wpm;
    int g = 0;
    /* walk the histogram until half of the votes are behind us: the median */
    while (g < UNIT_GRID - 1 && (seen += d->unit_votes[g]) * 2 < total) g++;
    double lo, step;
    unit_grid(d, &lo, &step);
    return 1.2 / (exp(lo + g * step) * d->frame_sec);
}

/* Records one run in a circular buffer of the last MW_DEC_HIST (24) runs, then
 * re-fits the speed.  run_next is where the next run goes; when the buffer is
 * full the oldest run is overwritten (% wraps the index back to 0). */
static void add_run(mw_decoder_t *d, int tone, uint64_t frames)
{
    d->run_log[d->run_next] = log((double)frames);
    d->run_tone[d->run_next] = (uint8_t)tone;
    d->run_next = (d->run_next + 1) % MW_DEC_HIST;
    if (d->run_n < MW_DEC_HIST) d->run_n++;
    estimate_unit(d);
}

/* ---- STAGE 5: letters and words ------------------------------------------- */

/* A beep this long (frames) or longer is a dash: 2 units, rounded up, at least
 * 1 frame.  15 WPM: unit 16 frames -> dash_at 32.  Passed to letters.asm. */
static uint32_t dash_threshold(const mw_decoder_t *d)
{
    double t = ceil(DASH_UNITS * d->unit);
    return t < 1.0 ? 1u : (uint32_t)t;
}

/* Copies the first len symbols of a pattern into dst (cap bytes), NUL-terminated. */
static void copy_pattern(char *dst, size_t cap, const char *pat, size_t len)
{
    if (len > cap - 1) len = cap - 1;
    memcpy(dst, pat, len);
    dst[len] = '\0';
}

/* The dots and dashes of the letter still being received, for the live screen.
 * Recomputed after every beep because the unit (and so the dash threshold) may
 * have changed since the previous beep. */
static void update_partial(mw_decoder_t *d)
{
    char pat[MW_DEC_MAX_BEEPS + 1];
    mw_beeps_to_pattern(d->cur, d->cur_n, dash_threshold(d), pat);
    copy_pattern(d->partial, sizeof d->partial, pat, d->cur_n);
}

/* Returns 0 when the text is full and the character was not stored. */
static int append_char(mw_decoder_t *d, char ch)
{
    if (d->text_len + 1 >= MW_DEC_MAX_TEXT) return 0;
    d->text[d->text_len++] = ch;
    d->text[d->text_len] = '\0';
    return 1;
}

/* Adds an accepted beep's length to the letter being built.  Lengths are kept,
 * not dots/dashes: the decision is made when the letter ends, with the best
 * speed estimate available then.  More than 16 beeps cannot be any character,
 * so the letter is only marked as overflowed (it will print as '#'). */
static void add_beep(mw_decoder_t *d, uint64_t frames)
{
    d->beeps++;
    if (d->cur_n < MW_DEC_MAX_BEEPS)
        d->cur[d->cur_n++] = frames > UINT32_MAX ? UINT32_MAX : (uint32_t)frames;
    else
        d->cur_overflow = 1;
    update_partial(d);
}

/* The silence after the beeps is long enough: turn them into a character. */
static void emit_letter(mw_decoder_t *d)
{
    if (d->cur_n == 0) return;

    /* lengths -> ".-" (letters.asm) -> 'A' (Morse Core, morse_table.asm, which
     * packs the pattern into a number with the recursive mw_pack_pattern_rec
     * and looks it up); 0 means "no such character" */
    char pat[MW_DEC_MAX_BEEPS + 1];
    mw_beeps_to_pattern(d->cur, d->cur_n, dash_threshold(d), pat);
    int ch = d->cur_overflow ? 0 : mw_morse_char(pat, d->cur_n);
    int known = ch != 0;
    if (!known) ch = MW_UNKNOWN_CHAR;

    /* the counters and the log describe the text, so they skip what did not fit */
    int new_word = d->text_len == 0 || d->text[d->text_len - 1] == ' ';
    if (append_char(d, (char)ch)) {
        d->letters++;
        if (new_word) d->words++;
        if (!known) d->unknown_letters++;

        /* the live screen's list of the last 12 letters: when full, shift
         * everything one place left to drop the oldest */
        if (d->log_count == MW_DEC_LOG) {
            memmove(d->log, d->log + 1, (MW_DEC_LOG - 1) * sizeof d->log[0]);
            d->log_count--;
        }
        mw_dec_letter_t *e = &d->log[d->log_count++];
        copy_pattern(e->pattern, sizeof e->pattern, pat, d->cur_n);
        e->ch = (char)ch;
    }

    /* start the next letter empty */
    d->cur_n = 0;
    d->cur_overflow = 0;
    d->partial[0] = '\0';
}

/* Called on every silent frame: end the letter or the word as soon as the
 * pause is long enough, so live decoding does not wait for the next beep. */
static void check_gap(mw_decoder_t *d)
{
    /* frames of silence so far (state_start = the first silent frame) */
    double gap = (double)(d->frame_no - d->state_start);
    /* > 2u: the letter is over.  emit_letter does nothing if it was already
     * emitted, so calling it on every later silent frame is harmless. */
    if (gap > LETTER_GAP_UNITS * d->unit) emit_letter(d);
    /* > 5u: the word is over -> ONE space (never two, never at the start) */
    if (gap > WORD_GAP_UNITS * d->unit && d->text_len > 0 && d->text[d->text_len - 1] != ' ')
        append_char(d, ' ');
}

/* Longest run that can still be a Morse beep (frames). */
static double carrier_frames(const mw_decoder_t *d)
{
    return fmax(CARRIER_UNITS * d->unit, CARRIER_SECONDS / d->frame_sec);
}

/* ---- STAGE 3: runs --------------------------------------------------------
 * A beep that started at `start` ended at frame `end` (exclusive).
 * Its length is checked first:
 *   * too short (< 15 ms): a click.  Too long (> 7u and > 1 s): a hum.  Either
 *     way it is erased: the decoder goes back to silence and the silence
 *     continues from where it was before the fake beep (state_start = gap_start),
 *     so the gap around it is measured as one gap.
 *   * otherwise it is a real beep: it updates the loudness reference (peak),
 *     the silence before it and the beep itself go to the speed fit, and its
 *     length joins the letter.  The silence before the FIRST beep is skipped:
 *     it is the lead-in (1 s in our WAV files), not a Morse gap. */
static void beep_ended(mw_decoder_t *d, uint64_t end)
{
    uint64_t len = end - d->state_start;
    if (len < d->min_beep || len > carrier_frames(d)) {
        /* a click or a steady tone: as if it never happened */
        d->state = 0;
        d->state_start = d->gap_start;
        return;
    }
    if (d->beep_max > d->peak) d->peak = d->beep_max;   /* a real beep sets the reference */
    if (d->beeps > 0)                           /* the silence before it (not the lead-in) */
        add_run(d, 0, d->state_start - d->gap_start);
    add_run(d, 1, len);
    add_beep(d, len);
    d->state = 0;
    d->state_start = end;
    d->last_tone_end = end;
}

/* ======================================================================== */
/*  STAGE 1 -- one frame: beep or not                                       */
/* ======================================================================== */

/* Called once per 5 ms frame.  In order:
 *   (a) measure the frame with the two assembly routines of detect.asm
 *   (b) decide "beep or not" for this one frame (3 tests + the peak test)
 *   (c) update the background (noise) level
 *   (d) debounce with the 64-frame bit history of bits.asm; when the state
 *       really changes, start a beep or end it (beep_ended, stage 3)
 *   (e) during silence, check whether the letter or word is over (stage 5)
 * The state machine has two confirmed states: d->state = 1 (in a beep) or
 * 0 (in a silence); d->state_start is the first frame of the current one. */
static void process_frame(mw_decoder_t *d)
{
    /* ---- (a) measure ---- */
    const double n = d->frame_len;
    double power = 0.0;
    uint64_t st[2];
    mw_goertzel_power(d->frame, d->frame_len, &d->coeff, &power);
    mw_signal_stats(d->frame, d->frame_len, st);

    /* a sine of amplitude A gives power (A*n/2)^2 and energy A^2*n/2 */
    /* so:  tone      = A, the amplitude of the pitch in this frame
     *      dominance = (energy of the pitch) / (energy of everything), about
     *                  1 for a pure beep, ~0.01 for noise, small for a clap */
    const double energy = (double)st[0];
    const double tone = 2.0 * sqrt(power) / n;
    const double dominance = energy > 0.0 ? (2.0 * power / n) / energy : 0.0;

    /* read-outs for the live screen's meters (dBFS: 0 = full scale) */
    d->level = fmax(sqrt(energy / n), d->level * d->level_decay);
    d->rms_dbfs = mw_amp_to_dbfs(d->level);
    d->tone_dbfs = mw_amp_to_dbfs(tone);

    /* ---- (b) beep or not, for this frame only ----
     * candidate = the 3 tests:  the pitch dominates the frame,
     *                           louder than the absolute floor,
     *                           clearly above the background at the pitch.
     * on        = candidate AND at least 45 % of the loudest recent beep
     *             (rejects echoes; the remembered peak decays so a sender who
     *             moves away or turns the volume down is followed). */
    int candidate = dominance >= d->min_dominance && tone >= d->abs_floor
                 && tone >= d->noise_ratio * d->noise;
    d->peak *= d->peak_decay;
    int on = candidate && tone >= PEAK_RATIO * d->peak;

    /* ---- (c) background level ----
     * An exponential moving average: noise moves a fraction `a` of the way to
     * the current tone level, slowly up (2 %) and quickly down (20 %). */
    /* learn the background between beeps, and from a tone that never stops:
     * a hum or carrier at the pitch must not hold the decoder in one endless beep */
    if (d->frame_no == 0) {
        d->noise = tone;
    } else if ((!on && !d->state)
               || (d->state && (double)(d->frame_no - d->state_start) > carrier_frames(d))) {
        double a = tone > d->noise ? NOISE_RISE : NOISE_FALL;
        d->noise += a * (tone - d->noise);
    }
    d->noise_dbfs = mw_amp_to_dbfs(d->noise);

    /* ---- (d) debounce and change of state ----
     * hist bit 0 = this frame.  The state changes only when the newest frame
     * disagrees with the confirmed state AND it has done so for 2+ frames.
     * The change is dated back to the FIRST frame of that run, so the 10 ms
     * confirmation delay does not shorten or lengthen anything. */
    /* debounce: the newest CONFIRM_FRAMES frames must agree */
    d->hist = mw_bits_push(d->hist, (uint32_t)on);
    uint32_t run = mw_bits_run_length(d->hist);
    if ((int)(d->hist & 1) != d->state && run >= CONFIRM_FRAMES) {
        uint64_t start = d->frame_no + 1 - run;  /* first frame of the new run */
        if (d->state) {
            beep_ended(d, start);           /* beep -> silence: stage 3 */
        } else {
            /* silence -> beep: remember where the silence began (needed for
             * its length, or to undo it if this beep turns out to be fake) */
            d->gap_start = d->state_start;
            d->state = 1;
            d->state_start = start;
            d->beep_max = 0.0;
        }
    }
    /* the loudest frame of this beep; it becomes the new peak only if the beep
     * is accepted (a click must not raise the reference) */
    if (d->state && candidate && tone > d->beep_max) d->beep_max = tone;
    d->frame_no++;

    /* ---- (e) end of letter / word ---- */
    /* a beep that is starting (not yet confirmed) already ends the gap */
    if (!d->state && !(d->hist & 1)) check_gap(d);
    d->tone_on = d->state;
}

/* Time-dependent read-outs for the user interface. */
static void update_clock(mw_decoder_t *d)
{
    d->seconds_fed = (double)d->samples_fed / d->rate;
    if (d->state)
        d->seconds_since_tone = 0.0;
    else if (d->beeps == 0)
        d->seconds_since_tone = d->seconds_fed;
    else
        d->seconds_since_tone = (double)(d->frame_no - d->last_tone_end) * d->frame_sec;
}

/* ---- STAGE 1: frames --------------------------------------------------------
 * Accepts n samples, any n.  They are copied into the 5 ms frame buffer; each
 * time it is full, the frame is processed and the buffer starts again.  Samples
 * left over (a frame not yet full) stay in d->frame for the NEXT call -- that is
 * what makes the decoder "streaming": the microphone can deliver 10 ms or
 * 100 ms at a time and the result is the same. */
void mw_decoder_feed(mw_decoder_t *d, const int16_t *samples, size_t n)
{
    if (!d || !samples) return;
    while (n > 0) {
        /* copy as much as fits in the current frame */
        size_t room = d->frame_len - d->frame_fill;
        size_t take = n < room ? n : room;
        memcpy(d->frame + d->frame_fill, samples, take * sizeof *samples);
        d->frame_fill += (uint32_t)take;
        d->samples_fed += take;
        samples += take;
        n -= take;
        if (d->frame_fill == d->frame_len) {
            process_frame(d);
            d->frame_fill = 0;
        }
    }
    update_clock(d);
}

/* The samples of an unfinished frame (under 5 ms) are dropped: a beep's end is
 * only known to one frame anyway, and a zero-padded frame would only be judged
 * by how much of it happens to be tone. */
/* End of input: close the beep that was cut off (if any), output the last
 * letter -- there is no silence after it to trigger check_gap -- and remove
 * trailing spaces. */
void mw_decoder_finish(mw_decoder_t *d)
{
    if (!d) return;
    if (d->state) {
        /* the beep ended where the newest silent frames (not yet confirmed) begin */
        uint64_t end = d->frame_no;
        if (!(d->hist & 1)) end -= mw_bits_run_length(d->hist);
        beep_ended(d, end);
    }
    emit_letter(d);
    while (d->text_len > 0 && d->text[d->text_len - 1] == ' ')
        d->text[--d->text_len] = '\0';
    d->tone_on = 0;
    update_clock(d);
}

/* ======================================================================== */
/*  whole recordings                                                        */
/* ======================================================================== */

/* ---- STAGE 6: two passes over a whole recording ----------------------------- */

/* One complete decode of a buffer: a fresh decoder, all the audio, finish. */
static mw_decoder_t *decode_pass(const int16_t *x, size_t n, const mw_dec_cfg_t *cfg)
{
    mw_decoder_t *d = mw_decoder_new(cfg);
    if (!d) return NULL;
    mw_decoder_feed(d, x, n);
    mw_decoder_finish(d);
    return d;
}

/* Why twice?  A live decoder must start from a GUESS of the speed (Settings),
 * so the first letters can be misread until the fit has seen a few runs.  A
 * file is complete, so pass 1 measures the sender's typical speed (the median
 * of all its estimates, robust to a bad start) and pass 2 starts from it.
 * If pass 1 heard no beep at all, pass 2 would learn nothing, so it is skipped.
 * Returns MW_OK and a malloc'd *text (the caller frees it); *final_state, if
 * asked for, is the pass-2 decoder, for statistics (caller frees it too). */
int mw_decode_samples(const int16_t *x, size_t n, const mw_dec_cfg_t *cfg,
                      char **text, mw_decoder_t **final_state)
{
    if (final_state) *final_state = NULL;
    if (!text) return MW_ERR_PARAM;
    *text = NULL;
    if (!cfg_valid(cfg) || (!x && n > 0)) return MW_ERR_PARAM;

    /* pass 1 learns the sender's typical speed ... */
    mw_decoder_t *d = decode_pass(x, n, cfg);
    if (!d) return MW_ERR_MEMORY;

    /* ... pass 2 starts from it, so even the first letters are timed right */
    if (d->beeps > 0) {
        mw_dec_cfg_t c2 = *cfg;
        c2.initial_wpm = clampd(typical_wpm(d), WPM_GUESS_MIN, WPM_GUESS_MAX);
        mw_decoder_t *d2 = decode_pass(x, n, &c2);
        mw_decoder_free(d);
        if (!d2) return MW_ERR_MEMORY;
        d = d2;
    }

    *text = malloc(d->text_len + 1);
    if (!*text) { mw_decoder_free(d); return MW_ERR_MEMORY; }
    memcpy(*text, d->text, d->text_len + 1);

    if (final_state) *final_state = d;
    else mw_decoder_free(d);
    return MW_OK;
}

/* ======================================================================== */
/*  pitch detection                                                         */
/* ======================================================================== */

/* Finds the beep pitch of a recording, so a file sent at e.g. 650 Hz decodes
 * without the user typing --tone.  Steps:
 *   1. cut the audio into 20 ms blocks and measure each block's energy
 *      (mw_signal_stats); silent audio -> 0 ("no signal")
 *   2. keep only the loud blocks (>= 10 % of the loudest) -- those are the
 *      beeps -- and at most ~400 of them, evenly spread, to bound the work
 *   3. for every pitch from 300 to 2500 Hz in 10 Hz steps, add up the Goertzel
 *      power (detect.asm) over those blocks; the largest sum wins
 *   4. reject the winner if it holds under 1 % of the energy (it is noise)
 *   5. refine between the 10 Hz steps: fit a parabola through the winner and
 *      its two neighbours and take the top of the parabola */
#define SCAN_STEP_HZ    10.0
#define SCAN_BLOCK_SEC  0.020       /* 20 ms blocks: ~50 Hz wide, finer than the step */
#define SCAN_MAX_BLOCKS 400         /* enough to find the pitch of a long file */
#define SCAN_MIN_RMS    30.0        /* about -61 dBFS: quieter is "no signal"  */
#define SCAN_MIN_SHARE  0.01        /* tone share of the energy (noise ~ 0.002) */

double mw_detect_tone_hz(const int16_t *x, size_t n, uint32_t rate)
{
    if (!x || n == 0 || rate == 0) return 0.0;

    size_t block = (size_t)lround(rate * SCAN_BLOCK_SEC);
    if (block == 0 || block > n) block = n;
    size_t nblocks = n / block;

    /* only the loud blocks (the beeps) are scanned */
    double *energy = malloc(nblocks * sizeof *energy);
    if (!energy) return 0.0;
    double emax = 0.0;
    for (size_t b = 0; b < nblocks; b++) {
        uint64_t st[2];
        mw_signal_stats(x + b * block, block, st);
        energy[b] = (double)st[0];
        if (energy[b] > emax) emax = energy[b];
    }
    if (sqrt(emax / block) < SCAN_MIN_RMS) { free(energy); return 0.0; }

    size_t loud = 0;
    for (size_t b = 0; b < nblocks; b++) loud += energy[b] >= 0.1 * emax;
    size_t stride = (loud + SCAN_MAX_BLOCKS - 1) / SCAN_MAX_BLOCKS;

    double total = 0.0;
    size_t *pick = malloc((loud / stride + 1) * sizeof *pick), npick = 0, seen = 0;
    if (!pick) { free(energy); return 0.0; }
    for (size_t b = 0; b < nblocks; b++) {
        if (energy[b] < 0.1 * emax) continue;
        if (seen++ % stride == 0) { pick[npick++] = b; total += energy[b]; }
    }
    free(energy);

    int nsteps = (int)((MW_MAX_TONE_HZ - MW_MIN_TONE_HZ) / SCAN_STEP_HZ) + 1;
    double *pw = calloc((size_t)nsteps, sizeof *pw);
    if (!pw) { free(pick); return 0.0; }
    int best = -1;
    for (int i = 0; i < nsteps; i++) {
        double hz = MW_MIN_TONE_HZ + i * SCAN_STEP_HZ;
        if (hz >= rate / 2.0) break;
        double c = 2.0 * cos(2.0 * M_PI * hz / rate);
        for (size_t k = 0; k < npick; k++) {
            double p = 0.0;
            mw_goertzel_power(x + pick[k] * block, (uint32_t)block, &c, &p);
            pw[i] += p;
        }
        if (best < 0 || pw[i] > pw[best]) best = i;
    }
    free(pick);

    double hz = 0.0;
    if (best >= 0 && total > 0.0 && (2.0 * pw[best] / block) / total >= SCAN_MIN_SHARE) {
        hz = MW_MIN_TONE_HZ + best * SCAN_STEP_HZ;
        /* parabola through the neighbours for a finer answer than the step */
        if (best > 0 && best + 1 < nsteps && pw[best + 1] > 0.0) {
            double a = pw[best - 1], b = pw[best], c = pw[best + 1];
            /* vertex of the parabola: offset 0.5*(a-c)/(a-2b+c) steps; den < 0
             * means the parabola opens downwards, i.e. it really has a top */
            double den = a - 2.0 * b + c;
            if (den < 0.0) hz += 0.5 * (a - c) / den * SCAN_STEP_HZ;
        }
    }
    free(pw);
    return hz;
}
