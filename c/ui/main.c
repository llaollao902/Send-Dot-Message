/* main.c -- MorseWave entry point.
 *
 *   morsewave                           interactive menu (Encoder / Decoder / Settings)
 *   morsewave encode ... / decode ...   non-interactive commands for scripts and tests
 */
#define _POSIX_C_SOURCE 200809L
#include "ui.h"
#include "settings.h"
#include "audio.h"
#include "encoder.h"
#include "decoder.h"
#include "morse.h"
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Strict Numeric Argument Parsers
 *
 * Reject empty strings, trailing garbage (e.g. "20abc"), NaN/Inf, and integer
 * overflow so typos fail immediately instead of silently turning into 0.
 * --------------------------------------------------------------------------- */
static int parse_num(const char *s, double *out)
{
    if (!s || !*s) return 0;
    errno = 0;
    char *end = NULL;
    double v = strtod(s, &end);
    if (errno != 0 || end == s || *end != '\0' || !isfinite(v)) return 0;
    *out = v;
    return 1;
}

static int parse_int(const char *s, int *out)
{
    if (!s || !*s) return 0;
    errno = 0;
    char *end = NULL;
    long v = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || v < INT_MIN || v > INT_MAX) return 0;
    *out = (int)v;
    return 1;
}

/* ---------------------------------------------------------------------------
 * CLI Help Output
 * --------------------------------------------------------------------------- */
static void usage(FILE *out)
{
    fprintf(out,
        "MorseWave %s - Morse code over sound (C + 32-bit x86 assembly)\n\n"
        "  morsewave                        start the interactive menu\n"
        "  morsewave encode (--text \"MSG\" | --file FILE.txt) -o OUT.wav [--wpm N] [--tone HZ] [--volume V] [--rate HZ]\n"
        "  morsewave decode IN.wav [--tone HZ] [--sensitivity 1-9] [-o OUT.txt]\n"
        "  morsewave devices                list audio devices\n"
        "  morsewave --help | --version\n", MW_VERSION_STRING);
}

/* ---------------------------------------------------------------------------
 * Non-Interactive Encode Subcommand
 * --------------------------------------------------------------------------- */
static int cmd_encode(int argc, char **argv)
{
    const char *text = NULL, *file = NULL, *out = NULL;
    mw_enc_cfg_t cfg;
    mw_enc_cfg_default(&cfg);

    for (int i = 2; i < argc; i++) {
        const char *a = argv[i];
        int more = i + 1 < argc;
        if (!strcmp(a, "--text") && more) text = argv[++i];
        else if (!strcmp(a, "--file") && more) file = argv[++i];
        else if ((!strcmp(a, "-o") || !strcmp(a, "--out")) && more) out = argv[++i];
        else if (!strcmp(a, "--wpm") && more) {
            if (!parse_num(argv[++i], &cfg.wpm)) { fprintf(stderr, "Invalid --wpm value.\n"); return 2; }
        } else if (!strcmp(a, "--tone") && more) {
            if (!parse_num(argv[++i], &cfg.tone_hz)) { fprintf(stderr, "Invalid --tone value.\n"); return 2; }
        } else if (!strcmp(a, "--volume") && more) {
            if (!parse_num(argv[++i], &cfg.volume)) { fprintf(stderr, "Invalid --volume value.\n"); return 2; }
        } else if (!strcmp(a, "--rate") && more) {
            int rate = 0;
            if (!parse_int(argv[++i], &rate) || rate <= 0) { fprintf(stderr, "Invalid --rate value.\n"); return 2; }
            cfg.rate = (uint32_t)rate;
        } else {
            fprintf(stderr, "Unknown or incomplete option: %s\n", a);
            usage(stderr);
            return 2;
        }
    }
    if (!out || (!text && !file) || (text && file)) {
        usage(stderr);
        return 2;
    }

    char *loaded = NULL;
    if (file) {
        int rc = mw_load_text_file(file, &loaded);
        if (rc != MW_OK) { fprintf(stderr, "Cannot read %s: %s\n", file, mw_strerror(rc)); return 1; }
        text = loaded;
    }

    int16_t *pcm = NULL; size_t n = 0;
    mw_enc_report_t rep = {0};
    int rc = mw_encode_text(text, &cfg, &pcm, &n, &rep);
    if (rc != MW_OK) {
        fprintf(stderr, "Cannot encode: %s\n", mw_strerror(rc));
        free(rep.notation); free(loaded);
        return 1;
    }

    rc = mw_wav_write(out, pcm, n, cfg.rate);
    if (rc != MW_OK) fprintf(stderr, "Cannot write %s: %s\n", out, mw_strerror(rc));
    else {
        printf("Morse:  %s\n", rep.notation);
        if (rep.skipped) printf("Skipped %zu character(s) with no Morse code: %s\n", rep.skipped, rep.skipped_list);
        printf("Wrote %s  (%zu beeps, %.1f s, %.1f WPM, %.0f Hz)\n", out, rep.beeps, rep.seconds, cfg.wpm, cfg.tone_hz);
    }

    free(pcm); free(rep.notation); free(loaded);
    return rc == MW_OK ? 0 : 1;
}

/* ---------------------------------------------------------------------------
 * Non-Interactive Decode Subcommand
 * --------------------------------------------------------------------------- */
static int cmd_decode(int argc, char **argv)
{
    if (argc < 3) { usage(stderr); return 2; }
    const char *in = argv[2], *out = NULL;
    double tone = 0;
    mw_dec_cfg_t dc;
    mw_dec_cfg_default(&dc);

    for (int i = 3; i < argc; i++) {
        int more = i + 1 < argc;
        if (!strcmp(argv[i], "--tone") && more) {
            if (!parse_num(argv[++i], &tone) || tone <= 0.0) { fprintf(stderr, "Invalid --tone value.\n"); return 2; }
        } else if (!strcmp(argv[i], "--sensitivity") && more) {
            if (!parse_int(argv[++i], &dc.sensitivity) ||
                dc.sensitivity < 1 || dc.sensitivity > 9) {
                fprintf(stderr, "Invalid --sensitivity value.\n");
                return 2;
            }
        } else if ((!strcmp(argv[i], "-o") || !strcmp(argv[i], "--out")) && more) {
            out = argv[++i];
        } else {
            fprintf(stderr, "Unknown or incomplete option: %s\n", argv[i]);
            usage(stderr);
            return 2;
        }
    }

    int16_t *x = NULL; size_t n = 0; uint32_t rate = 0;
    int rc = mw_wav_read(in, &x, &n, &rate);
    if (rc != MW_OK) { fprintf(stderr, "Cannot read %s: %s (16-bit PCM WAV only)\n", in, mw_strerror(rc)); return 1; }

    if (tone <= 0) tone = mw_detect_tone_hz(x, n, rate);
    if (tone <= 0) { fprintf(stderr, "No signal found in %s.\n", in); free(x); return 1; }

    dc.rate = rate;
    dc.tone_hz = tone;
    char *text = NULL; mw_decoder_t *d = NULL;
    rc = mw_decode_samples(x, n, &dc, &text, &d);
    if (rc != MW_OK) { fprintf(stderr, "Cannot decode: %s\n", mw_strerror(rc)); free(x); return 1; }

    if (d->beeps == 0) {
        fprintf(stderr, "No beeps detected at %.0f Hz in %s.\n", tone, in);
        mw_decoder_free(d);
        free(text);
        free(x);
        return 1;
    }

    printf("%s\n", text);
    fprintf(stderr, "[%.0f Hz, %.1f WPM, %u beeps, %u letters, %u words]\n", tone, d->wpm, d->beeps, d->letters, d->words);

    if (out) {
        FILE *f = fopen(out, "wb");
        if (!f) {
            rc = MW_ERR_IO;
        } else {
            if (fprintf(f, "%s\n", text) < 0) rc = MW_ERR_IO;
            if (fclose(f) != 0) rc = MW_ERR_IO;
        }
        if (rc != MW_OK) fprintf(stderr, "Cannot write %s\n", out);
    }

    mw_decoder_free(d);
    free(text);
    free(x);
    return rc == MW_OK ? 0 : 1;
}

/* ---------------------------------------------------------------------------
 * Program Entry Point
 * --------------------------------------------------------------------------- */
int main(int argc, char **argv)
{
    mw_morse_init();                     /* build the lookup arrays (assembly) before any thread */
    if (argc >= 2) {
        if (!strcmp(argv[1], "--help") || !strcmp(argv[1], "-h")) { usage(stdout); return 0; }
        if (!strcmp(argv[1], "--version")) { printf("MorseWave %s\n", MW_VERSION_STRING); return 0; }
        if (!strcmp(argv[1], "encode")) return cmd_encode(argc, argv);
        if (!strcmp(argv[1], "decode")) return cmd_decode(argc, argv);
        if (!strcmp(argv[1], "devices")) {
            char err[300];
            if (mw_audio_init(err, sizeof err) != MW_OK) { fprintf(stderr, "%s\n", err); return 1; }
            mw_audio_list_devices(stdout);
            mw_audio_terminate();
            return 0;
        }
        fprintf(stderr, "Unknown command '%s'.\n\n", argv[1]);
        usage(stderr);
        return 2;
    }
    if (!term_is_interactive()) {
        fprintf(stderr, "Interactive mode requires a terminal. Use --help for commands.\n");
        return 2;
    }
    settings_init();
    term_init();
    ui_main();
    term_shutdown();
    return 0;
}
