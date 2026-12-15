/* ui_decoder.c -- the Decoder screens: live microphone and WAV file. */
#define _POSIX_C_SOURCE 200809L
#include "ui.h"
#include "settings.h"
#include "audio.h"
#include "decoder.h"
#include <stdlib.h>
#include <string.h>

#define MAX_CAPTURE_SECONDS 300

/* Draws the decoded text, wrapped, from `first_row` to `last_row`; shows the end of long text. */
static void draw_text(const char *text, size_t len, int first_row, int last_row, int cols)
{
    enum { MAXL = 400 };
    static char lines[MAXL][128];
    int n = 0, width = cols - 6;
    if (width > 100) width = 100;
    if (width < 20) width = 20;
    /* only wrap the tail of very long texts */
    const char *start = text;
    if (len > 4000) start = text + len - 4000;
    ui_wrap(start, width, lines, MAXL, &n);
    int room = last_row - first_row + 1;
    if (room < 1) room = 1;
    int from = n > room ? n - room : 0;
    for (int r = 0; r < room; r++) {
        int i = from + r;
        if (i < n) ui_line(first_row + r, "    %s%s", lines[i], (i == n - 1) ? "_" : "");
        else ui_line(first_row + r, "");
    }
}

static int save_text(const char *name, const mw_decoder_t *d)
{
    FILE *f = fopen(name, "wb");
    if (!f) return 0;
    int ok = fwrite(d->text, 1, d->text_len, f) == d->text_len && fputc('\n', f) != EOF;
    return fclose(f) == 0 && ok;
}

/* ---- live listening -------------------------------------------------------------- */

static void live_listen(void)
{
    char err[300];
    mw_dec_cfg_t dc;
    settings_dec_cfg(&dc);
    mw_decoder_t *d = mw_decoder_new(&dc);
    if (!d) { ui_message("Decoder", "Invalid settings (check pitch and sensitivity)."); return; }
    mw_recorder_t *rec = NULL;
    if (mw_recorder_start(&rec, dc.rate, g_set.in_device, err, sizeof err) != MW_OK) {
        ui_message("Decoder", "Cannot listen.\n%s", err);
        mw_decoder_free(d);
        return;
    }
    size_t cap_max = (size_t)dc.rate * MAX_CAPTURE_SECONDS, cap_n = 0;
    int16_t *cap = malloc(cap_max * sizeof *cap);
    int16_t block[4096];
    char note[200] = "";
    double note_until = 0, last_draw = 0;
    const double t0 = mw_now_seconds();

    ui_clear();
    for (;;) {
        size_t got;
        /* Bound each drain so a busy device cannot starve the keyboard. */
        for (int i = 0; i < 16; ++i) {
            got = mw_recorder_read(rec, block, sizeof block / sizeof block[0]);
            if (!got) break;
            mw_decoder_feed(d, block, got);
            if (cap && cap_n + got <= cap_max) { memcpy(cap + cap_n, block, got * sizeof block[0]); cap_n += got; }
        }
        int k = term_poll_key();
        if (k == 'q' || k == 'Q') break;
        if (k == 'c' || k == 'C') { mw_decoder_reset(d); snprintf(note, sizeof note, "Cleared."); note_until = mw_now_seconds() + 3; }
        if (k == 'w' || k == 'W') {
            char name[80], abs[600];
            ui_timestamp_name("morse_decoded", "txt", name, sizeof name);
            if (save_text(name, d)) {
                ui_abs_path(name, abs, sizeof abs);
                snprintf(note, sizeof note, "Text saved to %.150s", abs);
            } else { snprintf(note, sizeof note, "Could not write %s", name); }
            note_until = mw_now_seconds() + 6;
        }
        if ((k == 'r' || k == 'R') && cap) {
            char name[80], abs[600];
            ui_timestamp_name("morse_mic", "wav", name, sizeof name);
            if (mw_wav_write(name, cap, cap_n, dc.rate) == MW_OK) {
                ui_abs_path(name, abs, sizeof abs);
                snprintf(note, sizeof note, "Recording saved to %.150s", abs);
            } else snprintf(note, sizeof note, "Could not write %s", name);
            note_until = mw_now_seconds() + 6;
        }

        double now = mw_now_seconds();
        if (now - last_draw >= 0.05) {
            last_draw = now;
            int cols, rows;
            term_get_size(&cols, &rows);
            ui_header("Decoder > Listening to the microphone");
            ui_line(7, "  Input: %.60s   |   pitch %.0f Hz   |   sensitivity %d" ,
                    mw_audio_device_name(g_set.in_device, 0), dc.tone_hz, dc.sensitivity);

            const char *hint;
            if (now - t0 > 2.0 && d->rms_dbfs < -75.0)
                hint = "No sound from the microphone. Check the input device (Settings) and Windows microphone permission." ;
            else if (d->beeps == 0 && d->tone_on == 0)
                hint = "Waiting for beeps ..." ;
            else if (d->tone_on) hint = "Receiving" ;
            else if (d->seconds_since_tone > 8.0) hint = "Idle (no beep for a while)" ;
            else hint = "Listening" ;
            ui_line(8, "  Status: %s", hint);

            char bar[200];
            double frac = (d->rms_dbfs + 80.0) / 80.0;
            term_progress_bar(bar, sizeof bar, frac, 30);
            ui_line(10, "  Input level   %s %4.0f dBFS", bar, d->rms_dbfs);
            ui_line(11, "  Beep          %s   tone strength %4.0f dBFS",
                    d->tone_on ? "  BEEP  " : "  ----  " , d->tone_dbfs);
            ui_line(12, "  Speed         %.1f WPM  (one dot ~ %.0f ms)", d->wpm, d->unit_ms);

            char recent[200] = "";
            size_t o = 0;
            int from = d->log_count > 6 ? d->log_count - 6 : 0;
            for (int i = from; i < d->log_count && o + 24 < sizeof recent; i++)
                o += (size_t)snprintf(recent + o, sizeof recent - o, " %c=%s", d->log[i].ch, d->log[i].pattern);
            ui_line(13, "  Letter now    %-8s  recent:%s", d->partial, recent);
            ui_line(15, "  Decoded message   (%u letters, %u words)", d->letters, d->words);
            int last = rows - 3;
            draw_text(d->text, d->text_len, 16, last < 19 ? 19 : last, cols);
            if (note[0] && now < note_until) ui_line(rows - 1, "  %s" , note);
            else ui_line(rows - 1, "");
            ui_footer("Q = back   C = clear   W = save text   R = save recording (WAV)");
            term_flush();
        }
        mw_sleep_ms(5);
    }
    mw_recorder_stop(rec);
    mw_decoder_free(d);
    free(cap);
}

/* ---- decoding a WAV file --------------------------------------------------------------- */

static void show_result(const char *title, const mw_decoder_t *d, double hz, double seconds, const char *source)
{
    ui_clear();
    int cols, rows;
    term_get_size(&cols, &rows);
    ui_header(title);
    ui_line(8, "  Source:  %.70s", source);
    ui_line(9, "  Audio:   %.1f s  |  beep pitch %.0f Hz  |  speed about %.1f WPM", seconds, hz, d->wpm);
    ui_line(10, "  Found:   %u beeps  |  %u letters  |  %u words%s", d->beeps, d->letters, d->words,
            d->unknown_letters ? "   (some patterns were not letters, shown as #)" : "");
    ui_line(12, "  Decoded message");
    draw_text(d->text, d->text_len, 13, rows - 5 < 16 ? 16 : rows - 5, cols);
    ui_line(rows - 2, "  S = save the text to a file     any other key = back");
    ui_footer("");
    term_flush();
    int k = ui_wait_key();
    if (k == 's' || k == 'S') {
        char name[80], abs[600];
        ui_timestamp_name("morse_decoded", "txt", name, sizeof name);
        if (save_text(name, d)) {
            ui_abs_path(name, abs, sizeof abs);
            ui_message(title, "Text saved to:\n%s", abs);
        } else {
            ui_message(title, "Could not write '%s'.", name);
        }
    }
}

static void decode_file(void)
{
    ui_clear();
    ui_header("Decoder > WAV file");
    ui_line(8, "  Decodes a recorded Morse .wav without playing any sound.");
    ui_line(9, "  Type the path of the .wav file. Drag the file into this window to paste its path.");
    char path[600];
    ui_footer("Press Enter without typing anything to go back");
    ui_prompt(11, "  File: ", path, sizeof path);
    if (!path[0]) return;

    int16_t *x = NULL;
    size_t n = 0;
    uint32_t rate = 0;
    int rc = mw_wav_read(path, &x, &n, &rate);
    if (rc != MW_OK) {
        ui_message("Decoder", "Cannot read '%s' (%s).\nOnly uncompressed 16-bit PCM .wav files are supported.", path, mw_strerror(rc));
        return;
    }
    if (rate < 8000 || rate > 192000) {
        ui_message("Decoder", "Unsupported sample rate (%u Hz).", rate);
        free(x);
        return;
    }
    ui_line(13, "  Analysing ...");
    term_flush();

    double hz = mw_detect_tone_hz(x, n, rate);
    if (hz <= 0.0) {
        ui_message("Decoder", "No Morse beeps were found in this file (it is silent or too quiet).");
        free(x);
        return;
    }
    mw_dec_cfg_t dc;
    settings_dec_cfg(&dc);
    dc.rate = rate;
    dc.tone_hz = hz;
    mw_decoder_t *d = NULL;
    char *text = NULL;
    rc = mw_decode_samples(x, n, &dc, &text, &d);
    if (rc != MW_OK || !d) {
        ui_message("Decoder", "Cannot decode: %s", mw_strerror(rc));
        free(x); free(text);
        return;
    }
    if (d->beeps == 0) {
        ui_message("Decoder", "A tone near %.0f Hz was found but it never formed Morse beeps.\n"
                              "Try a higher sensitivity in Settings.", hz);
    } else {
        show_result("Decoder > Result", d, hz, (double)n / rate, path);
    }
    mw_decoder_free(d);
    free(text);
    free(x);
}

void ui_decoder(void)
{
    for (;;) {
        ui_clear();
        ui_header("Decoder   Morse beeps  ->  text");
        ui_line(8,  "   [1]  Listen (microphone)   decode beeps from the air, live");
        ui_line(10, "   [2]  Decode a WAV file     read a .wav directly, no sound is played");
        ui_line(12, "   [3]  Back");
        ui_line(14, "   Pitch %.0f Hz (live mode)  |  Sensitivity %d   (change in Settings)" ,
                g_set.tone_hz, g_set.sensitivity);
        ui_footer("Press 1, 2 or 3");
        term_flush();
        int k = ui_wait_key();
        if (k == '1') live_listen();
        else if (k == '2') decode_file();
        else if (k == '3' || k == 'b' || k == 'B' || k == 'q' || k == 'Q') return;
    }
}
