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
#define FRAME_SECONDS     0.005     /* one on/off decision per 5 ms            */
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

static int cfg_valid(const mw_dec_cfg_t *c)
{
    return c && c->rate >= 8000 && c->rate <= 192000
        && c->tone_hz >= MW_MIN_TONE_HZ && c->tone_hz <= MW_MAX_TONE_HZ
        && c->tone_hz < c->rate / 2.0
        && c->sensitivity >= 1 && c->sensitivity <= 9
        && c->initial_wpm >= WPM_GUESS_MIN && c->initial_wpm <= WPM_GUESS_MAX;
}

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

    d->frame_len = (uint32_t)lround(c->rate * FRAME_SECONDS);
    d->frame_sec = (double)d->frame_len / c->rate;
    d->coeff = 2.0 * cos(2.0 * M_PI * c->tone_hz / c->rate);
    d->min_beep = (uint32_t)ceil(MIN_BEEP_SECONDS / d->frame_sec - 1e-9);

    /* sensitivity 5 is normal; each step stricter multiplies the thresholds by 1.6 */
    double k = pow(1.6, 5 - c->sensitivity);
    d->abs_floor = 60.0 * k;                            /* -55 dBFS at 5  */
    d->min_dominance = clampd(0.15 * sqrt(k), 0.03, 0.5);
    d->noise_ratio = fmax(1.5, 3.0 * sqrt(k));
    d->peak_decay = pow(0.5, d->frame_sec / PEAK_HALF_LIFE);
    d->level_decay = pow(0.5, d->frame_sec / LEVEL_HALF_LIFE);

    set_unit(d, 1.2 / c->initial_wpm / d->frame_sec);
    d->rms_dbfs = d->tone_dbfs = d->noise_dbfs = -120.0;
}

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

/* Robust cost of explaining every recent run with unit exp(lu). */
static double fit_cost(const mw_decoder_t *d, double lu, double lprev)
{
    static const double lk[3] = { 0.0, 1.0986122886681098, 1.9459101090932196 }; /* log 1,3,7 */
    double cost = FIT_PRIOR * (lu - lprev) * (lu - lprev);
    for (unsigned i = 0; i < d->run_n; i++) {
        int nk = d->run_tone[i] ? 2 : 3;                /* beeps 1u/3u, silences 1u/3u/7u */
        double best = INFINITY;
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
    while (g < UNIT_GRID - 1 && (seen += d->unit_votes[g]) * 2 < total) g++;
    double lo, step;
    unit_grid(d, &lo, &step);
    return 1.2 / (exp(lo + g * step) * d->frame_sec);
}

static void add_run(mw_decoder_t *d, int tone, uint64_t frames)
{
    d->run_log[d->run_next] = log((double)frames);
    d->run_tone[d->run_next] = (uint8_t)tone;
    d->run_next = (d->run_next + 1) % MW_DEC_HIST;
    if (d->run_n < MW_DEC_HIST) d->run_n++;
    estimate_unit(d);
}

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

        if (d->log_count == MW_DEC_LOG) {
            memmove(d->log, d->log + 1, (MW_DEC_LOG - 1) * sizeof d->log[0]);
            d->log_count--;
        }
        mw_dec_letter_t *e = &d->log[d->log_count++];
        copy_pattern(e->pattern, sizeof e->pattern, pat, d->cur_n);
        e->ch = (char)ch;
    }

    d->cur_n = 0;
    d->cur_overflow = 0;
    d->partial[0] = '\0';
}

/* Called on every silent frame: end the letter or the word as soon as the
 * pause is long enough, so live decoding does not wait for the next beep. */
static void check_gap(mw_decoder_t *d)
{
    double gap = (double)(d->frame_no - d->state_start);
    if (gap > LETTER_GAP_UNITS * d->unit) emit_letter(d);
    if (gap > WORD_GAP_UNITS * d->unit && d->text_len > 0 && d->text[d->text_len - 1] != ' ')
        append_char(d, ' ');
}

/* Longest run that can still be a Morse beep (frames). */
static double carrier_frames(const mw_decoder_t *d)
{
    return fmax(CARRIER_UNITS * d->unit, CARRIER_SECONDS / d->frame_sec);
}

/* A beep that started at `start` ended at frame `end` (exclusive). */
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

static void process_frame(mw_decoder_t *d)
{
    const double n = d->frame_len;
    double power = 0.0;
    uint64_t st[2];
    mw_goertzel_power(d->frame, d->frame_len, &d->coeff, &power);
    mw_signal_stats(d->frame, d->frame_len, st);

    /* a sine of amplitude A gives power (A*n/2)^2 and energy A^2*n/2 */
    const double energy = (double)st[0];
    const double tone = 2.0 * sqrt(power) / n;
    const double dominance = energy > 0.0 ? (2.0 * power / n) / energy : 0.0;

    d->level = fmax(sqrt(energy / n), d->level * d->level_decay);
    d->rms_dbfs = mw_amp_to_dbfs(d->level);
    d->tone_dbfs = mw_amp_to_dbfs(tone);

    int candidate = dominance >= d->min_dominance && tone >= d->abs_floor
                 && tone >= d->noise_ratio * d->noise;
    d->peak *= d->peak_decay;
    int on = candidate && tone >= PEAK_RATIO * d->peak;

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

    /* debounce: the newest CONFIRM_FRAMES frames must agree */
    d->hist = mw_bits_push(d->hist, (uint32_t)on);
    uint32_t run = mw_bits_run_length(d->hist);
    if ((int)(d->hist & 1) != d->state && run >= CONFIRM_FRAMES) {
        uint64_t start = d->frame_no + 1 - run;  /* first frame of the new run */
        if (d->state) {
            beep_ended(d, start);
        } else {
            d->gap_start = d->state_start;
            d->state = 1;
            d->state_start = start;
            d->beep_max = 0.0;
        }
    }
    if (d->state && candidate && tone > d->beep_max) d->beep_max = tone;
    d->frame_no++;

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

void mw_decoder_feed(mw_decoder_t *d, const int16_t *samples, size_t n)
{
    if (!d || !samples) return;
    while (n > 0) {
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

static mw_decoder_t *decode_pass(const int16_t *x, size_t n, const mw_dec_cfg_t *cfg)
{
    mw_decoder_t *d = mw_decoder_new(cfg);
    if (!d) return NULL;
    mw_decoder_feed(d, x, n);
    mw_decoder_finish(d);
    return d;
}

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
            double den = a - 2.0 * b + c;
            if (den < 0.0) hz += 0.5 * (a - c) / den * SCAN_STEP_HZ;
        }
    }
    free(pw);
    return hz;
}
