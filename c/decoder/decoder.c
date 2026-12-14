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
#define PEAK_HALF_LIFE    3.0       /* seconds for the remembered peak to halve */
#define LEVEL_HALF_LIFE   0.3       /* seconds, for the input level display    */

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

/* TODO: append samples to the current frame; every time a frame is full, run
 * STAGE 1 on it.  Blocks of ANY size must give the same result. */
void mw_decoder_feed(mw_decoder_t *d, const int16_t *samples, size_t n)
{
    MW_UNUSED(d); MW_UNUSED(samples); MW_UNUSED(n);
}

/* TODO: end of input: close a beep still in progress and emit the last letter */
void mw_decoder_finish(mw_decoder_t *d) { MW_UNUSED(d); }

/* TODO: decode a whole recording.  Run it twice: pass 1 learns the typical unit,
 * pass 2 starts from it.  *text is malloc'd; hand back the decoder in
 * *final_state if the caller wants it (else free it). */
int mw_decode_samples(const int16_t *x, size_t n, const mw_dec_cfg_t *cfg,
                      char **text, mw_decoder_t **final_state)
{
    MW_UNUSED(x); MW_UNUSED(n); MW_UNUSED(cfg); MW_UNUSED(final_state);
    *text = NULL;
    return MW_ERR_PARAM;
}

/* TODO: scan 300..2500 Hz (e.g. every 10 Hz) with mw_goertzel_power over a
 * recording and return the strongest frequency, or 0 if there is no signal. */
double mw_detect_tone_hz(const int16_t *x, size_t n, uint32_t rate)
{
    MW_UNUSED(x); MW_UNUSED(n); MW_UNUSED(rate);
    return 0.0;
}
