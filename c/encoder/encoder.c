/* encoder.c -- text -> Morse audio.   [STARTER]
 *
 * Pipeline:  text --(asm: mw_morse_encode_asm)--> notation ".- / -..."
 *            --(asm: mw_notation_to_runs)--> runs of beep/silence in units
 *            --(asm: mw_synth_tone + mw_apply_fade)--> int16 samples
 *
 * Timing (PARIS standard):  unit = 1.2 / wpm seconds; dot 1 unit, dash 3 units,
 * gaps 1 / 3 / 7 units (inside a letter / between letters / between words).
 * The audio has `lead_s` of silence first and `tail_s` after the last beep.
 */
#include "encoder.h"
#include "morse.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define MAX_SECONDS    1200.0       /* refuse messages longer than 20 minutes */
#define FADE_SECONDS   0.005        /* 5 ms fade at the start/end of each beep */
#define MAX_TEXT_FILE  (1024u * 1024u)

#define TWO_PI         6.283185307179586476925286766559

/* TODO: fill in the defaults from the MW_DEFAULT_* constants (morsewave.h);
 * lead_s = MW_LEAD_SECONDS, tail_s = MW_TAIL_SECONDS. */
void mw_enc_cfg_default(mw_enc_cfg_t *c)
{
    memset(c, 0, sizeof *c);
    c->rate    = MW_DEFAULT_RATE;
    c->tone_hz = MW_DEFAULT_TONE_HZ;
    c->wpm     = MW_DEFAULT_WPM;
    c->volume  = MW_DEFAULT_VOLUME;
    c->lead_s  = MW_LEAD_SECONDS;
    c->tail_s  = MW_TAIL_SECONDS;
}

/* TODO: MW_OK if the rate is 8000..192000, tone_hz is MW_MIN_TONE_HZ..MW_MAX_TONE_HZ
 * and below 0.45 * rate, wpm is MW_MIN_WPM..MW_MAX_WPM, volume is 0..1, lead_s and
 * tail_s are >= 0; otherwise MW_ERR_PARAM. */
int mw_enc_cfg_valid(const mw_enc_cfg_t *c)
{
    if (!c) return MW_ERR_PARAM;
    /* Written as "!(a <= x && x <= b)" so a NaN also fails every check. */
    if (!(c->rate >= 8000u && c->rate <= 192000u))                    return MW_ERR_PARAM;
    if (!(c->tone_hz >= MW_MIN_TONE_HZ && c->tone_hz <= MW_MAX_TONE_HZ)) return MW_ERR_PARAM;
    if (!(c->tone_hz < 0.45 * (double)c->rate))                       return MW_ERR_PARAM;
    if (!(c->wpm >= MW_MIN_WPM && c->wpm <= MW_MAX_WPM))              return MW_ERR_PARAM;
    if (!(c->volume >= 0.0 && c->volume <= 1.0))                      return MW_ERR_PARAM;
    if (!(c->lead_s >= 0.0))                                          return MW_ERR_PARAM;
    if (!(c->tail_s >= 0.0))                                          return MW_ERR_PARAM;
    return MW_OK;
}

/* TODO: 1.2 / wpm */
double mw_unit_seconds(double wpm)
{
    return 1.2 / wpm;
}

/* Builds the 4096-entry Q15 sine table the assembly oscillator reads.
 * Built once (static); the table never changes afterwards. */
static const int16_t *sine_table(void)
{
    static int16_t lut[MW_SINE_LUT_SIZE];
    static int     ready = 0;
    if (!ready) {
        for (int i = 0; i < MW_SINE_LUT_SIZE; i++)
            lut[i] = (int16_t)lround(32767.0 * sin(TWO_PI * i / MW_SINE_LUT_SIZE));
        ready = 1;
    }
    return lut;
}

/* TODO:
 *   1. validate the arguments and cfg
 *   2. runs = malloc((2*strlen(notation)+2) * sizeof(mw_run_t));
 *      nr = mw_notation_to_runs(notation, runs, &beeps);   (no beeps -> MW_ERR_EMPTY)
 *   3. unit = round(mw_unit_seconds(wpm) * rate) samples;
 *      total = lead + mw_runs_total_units(runs, nr) * unit + tail   (> MAX_SECONDS: MW_ERR_TOO_LARGE)
 *   4. pcm = calloc(total, 2) (silence); an oscillator mw_osc_t with
 *        phase_inc = round(tone_hz * 2^32 / rate), amplitude_q15 = 32767 * volume,
 *        lut = a 4096-entry Q15 sine table (build it once, static)
 *   5. walk the runs: for a beep, phase = 0, mw_synth_tone(...) over runs[i].units*unit
 *      samples, then mw_apply_fade(..., ramp) with ramp = min(5 ms, unit/4);
 *      for a silence just advance the position
 *   6. *samples = pcm; *n = total; if (beeps) *beeps = number of beeps */
int mw_render_notation(const char *notation, const mw_enc_cfg_t *cfg,
                       int16_t **samples, size_t *n, size_t *beeps)
{
    /* ---- 1. validate ---------------------------------------------------- */
    if (!notation || !cfg || !samples || !n) return MW_ERR_PARAM;
    *samples = NULL;                    /* so the caller never sees stale values on error */
    *n = 0;
    if (beeps) *beeps = 0;
    int rc = mw_enc_cfg_valid(cfg);
    if (rc != MW_OK) return rc;

    /* ---- 2. notation -> runs of (beep | silence, units) ----------------- */
    size_t len = strlen(notation);
    mw_run_t *runs = malloc((2 * len + 2) * sizeof *runs);
    if (!runs) return MW_ERR_MEMORY;
    size_t nbeeps = 0;
    size_t nruns  = mw_notation_to_runs(notation, runs, &nbeeps);
    if (nbeeps == 0) {                  /* nothing to play (empty or only gaps) */
        free(runs);
        return MW_ERR_EMPTY;
    }

    /* ---- 3. sizes in samples -------------------------------------------- */
    size_t unit = (size_t)llround(mw_unit_seconds(cfg->wpm) * cfg->rate);
    if (unit == 0) unit = 1;            /* cannot happen with valid wpm/rate, but be safe */
    size_t lead = (size_t)llround(cfg->lead_s * cfg->rate);
    size_t tail = (size_t)llround(cfg->tail_s * cfg->rate);
    size_t units_total = mw_runs_total_units(runs, nruns);

    /* Check the length in floating point first so the size_t sum cannot overflow. */
    double seconds = cfg->lead_s + cfg->tail_s
                   + (double)units_total * (double)unit / (double)cfg->rate;
    if (seconds > MAX_SECONDS) {
        free(runs);
        return MW_ERR_TOO_LARGE;
    }
    size_t total = lead + units_total * unit + tail;

    /* ---- 4. buffer (all silence) and oscillator ------------------------- */
    int16_t *pcm = calloc(total ? total : 1, sizeof *pcm);
    if (!pcm) {
        free(runs);
        return MW_ERR_MEMORY;
    }
    mw_osc_t osc;
    memset(&osc, 0, sizeof osc);
    osc.phase_inc     = (uint32_t)llround(cfg->tone_hz * 4294967296.0 / cfg->rate);
    osc.amplitude_q15 = (int32_t)(32767.0 * cfg->volume);
    osc.lut           = sine_table();

    /* Fade length: 5 ms, but never more than a quarter of a unit (fast speeds). */
    size_t ramp = (size_t)llround(FADE_SECONDS * cfg->rate);
    if (ramp > unit / 4) ramp = unit / 4;

    /* ---- 5. walk the runs ----------------------------------------------- */
    size_t pos = lead;                  /* position of the next sample to write */
    for (size_t i = 0; i < nruns; i++) {
        size_t count = (size_t)runs[i].units * unit;
        if (runs[i].tone) {             /* beep: synthesize, then smooth the edges */
            osc.phase = 0;              /* every beep starts at phase 0 (a rising zero crossing) */
            mw_synth_tone(pcm + pos, count, &osc);
            mw_apply_fade(pcm + pos, count, ramp);
        }                               /* silence: the calloc'd zeros are already right */
        pos += count;
    }
    free(runs);

    /* ---- 6. hand the result over ---------------------------------------- */
    *samples = pcm;
    *n = total;
    if (beeps) *beeps = nbeeps;
    return MW_OK;
}

/* TODO:
 *   1. notation buffer of strlen(text)*8+16 bytes; mw_morse_encode(text, ...) fills it
 *      and reports how many characters were skipped
 *   2. mw_render_notation(...)
 *   3. if `report` is not NULL fill it (characters, skipped, skipped_list, beeps,
 *      seconds, notation = the malloc'd buffer); otherwise free the buffer */
int mw_encode_text(const char *text, const mw_enc_cfg_t *cfg,
                   int16_t **samples, size_t *n, mw_enc_report_t *report)
{
    if (!text || !cfg || !samples || !n) return MW_ERR_PARAM;
    if (report) memset(report, 0, sizeof *report);   /* safe to free(report->notation) on error */

    /* ---- 1. text -> notation -------------------------------------------- */
    size_t cap = strlen(text) * 8 + 16;
    char *notation = malloc(cap);
    if (!notation) return MW_ERR_MEMORY;

    size_t skipped = 0;
    char   bad[16] = "";                /* up to a few different unsupported characters */
    mw_morse_encode(text, notation, cap, &skipped, bad, sizeof bad);

    /* ---- 2. notation -> audio -------------------------------------------- */
    size_t beeps = 0;
    int rc = mw_render_notation(notation, cfg, samples, n, &beeps);
    if (rc != MW_OK) {
        free(notation);
        return rc;
    }

    /* ---- 3. fill the report (or throw the notation away) ----------------- */
    if (report) {
        size_t non_space = 0;           /* characters of the text that are not white space */
        for (const char *p = text; *p; p++)
            if (*p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') non_space++;

        report->characters = non_space >= skipped ? non_space - skipped : 0;
        report->skipped    = skipped;
        strncpy(report->skipped_list, bad, sizeof report->skipped_list - 1);
        report->skipped_list[sizeof report->skipped_list - 1] = '\0';
        report->beeps      = beeps;
        report->seconds    = (double)*n / (double)cfg->rate;
        report->notation   = notation;  /* ownership moves to the caller */
    } else {
        free(notation);
    }
    return MW_OK;
}

/* TODO: read the whole file (MW_ERR_IO if it cannot be opened, MW_ERR_TOO_LARGE
 * over MAX_TEXT_FILE bytes) into a malloc'd, NUL-terminated string. Skip a UTF-8
 * byte order mark (EF BB BF) at the start; Windows Notepad adds one. */
int mw_load_text_file(const char *path, char **text)
{
    if (!text) return MW_ERR_PARAM;
    *text = NULL;
    if (!path) return MW_ERR_PARAM;

    FILE *f = fopen(path, "rb");
    if (!f) return MW_ERR_IO;

    /* Read at most MAX_TEXT_FILE + 1 bytes: one extra byte tells us the file is too big
     * without needing fseek/ftell (which fail on pipes and special files). */
    char *buf = malloc((size_t)MAX_TEXT_FILE + 2);
    if (!buf) {
        fclose(f);
        return MW_ERR_MEMORY;
    }
    size_t got = fread(buf, 1, (size_t)MAX_TEXT_FILE + 1, f);
    int failed = ferror(f);
    fclose(f);
    if (failed) {
        free(buf);
        return MW_ERR_IO;
    }
    if (got > MAX_TEXT_FILE) {
        free(buf);
        return MW_ERR_TOO_LARGE;
    }
    buf[got] = '\0';

    /* Skip a UTF-8 byte order mark (EF BB BF), which Windows Notepad adds. */
    size_t skip = 0;
    if (got >= 3 && (unsigned char)buf[0] == 0xEF
                 && (unsigned char)buf[1] == 0xBB
                 && (unsigned char)buf[2] == 0xBF)
        skip = 3;
    if (skip) memmove(buf, buf + skip, got - skip + 1);   /* +1 moves the NUL too */

    *text = buf;
    return MW_OK;
}