/* ui.c -- helpers shared by the screens, and the main menu.   [STARTER]
 *
 * SCREEN LAYOUT (rows are 1-based):
 *   rows 1-4  banner      row 5  subtitle      rows 7.. content      last row  key hints
 *
 * Helpers to write (all declared in include/ui.h):
 *   ui_clear         blank screen, term_invalidate()
 *   ui_header        draw the banner "MORSEWAVE  Morse code over sound" + subtitle
 *   ui_line          printf-style text on a row (vsnprintf, then term_put_line)
 *   ui_footer        key hints on the last row
 *   ui_wait_key      loop on term_poll_key() with a short wait until a key arrives
 *   ui_prompt        ask a question on a row, read a line (strip quotes around a
 *                    dragged-in file path)
 *   ui_yes_no        'Y'/'N' question with a default
 *   ui_message       show a message and wait for a key
 *   ui_wrap          cut text into lines of at most `width` characters
 *   ui_timestamp_name   "morse_20261205_093000.wav" from the clock (strftime)
 *   ui_abs_path      full path of a file for display (realpath / _fullpath)
 *
 * MAIN MENU:
 *   [1] Encoder  [2] Decoder  [3] Settings  [4] Morse chart  [5] Exit
 *   Call mw_audio_init quietly first and mw_audio_terminate before returning.
 */
#define _XOPEN_SOURCE 700
#include "ui.h"
#include "settings.h"
#include "audio.h"
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ctype.h>
#ifdef _WIN32
#  include <stdlib.h>
#else
#  include <limits.h>
#  include <unistd.h>
#endif

void ui_clear(void) { term_invalidate(); }

void ui_header(const char *subtitle) { 
    ui_line(1, "");
    ui_line(2, "  MORSEWAVE  Morse code over sound   v%s", MW_VERSION_STRING);
    ui_line(3, "  ------------------------------------------------------");
    ui_line(4, "");
    ui_line(5, "");
    ui_line(6, "  %s" , subtitle);
}

void ui_line(int row, const char *fmt, ...) { 
    char buf[400];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    term_put_line(row, buf);
}

void ui_footer(const char *hints) {
    int cols, rows;
    term_get_size(&cols, &rows);
    if (rows > MW_MAX_SCREEN_ROWS) rows = MW_MAX_SCREEN_ROWS;
    ui_line(rows, "  %s" , hints);
}

int  ui_wait_key(void) {
    for (;;) {
        int k = term_poll_key();
        if (k >= 0) return k;
        mw_sleep_ms(15);
    }
}

static void strip_quotes(char *buf) {
    char *start = buf;
    while (*start && isspace((unsigned char)*start)) start++;

    char *end = start + strlen(start);
    while (end > start && isspace((unsigned char)end[-1])) end--;
    *end = '\0';

    if (start != buf) memmove(buf, start, (size_t)(end - start) + 1);

    size_t len = strlen(buf);
    if (len >= 2 && ((buf[0] == '"' && buf[len - 1] == '"') ||
                     (buf[0] == '\'' && buf[len - 1] == '\''))) {
        memmove(buf, buf + 1, len - 1);
        buf[len - 2] = '\0';
    }
}

int ui_prompt(int row, const char *prompt, char *buf, size_t cap) {
    int ok = term_read_line(row, prompt, buf, cap);
    strip_quotes(buf);
    return ok;                                          
}

int ui_yes_no(int row, const char *question, int default_yes) {
    ui_line(row, "%s %s", question, default_yes ? "[Y/n]" : "[y/N]");
    term_flush();
    for (;;) {
        int k = ui_wait_key();
        if (k == 'y' || k == 'Y') return 1;
        if (k == 'n' || k == 'N') return 0;
        if (k == '\r' || k == '\n') return default_yes;
    }                               
}

void ui_message(const char *title, const char *fmt, ...) {
    // initialize char array to hold formatted message
    char text[600];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(text, sizeof text, fmt, ap);
    va_end(ap);
    ui_clear();
    ui_header(title);
    char lines[12][128];
    int n = 0;
    ui_wrap(text, 70, lines, 12, &n);
    for (int i = 0; i < n; i++) ui_line(8 + i, "  %s", lines[i]);
    ui_line(9 + n, " Press any key to continue.");
    term_flush();
    ui_wait_key();
}

// word-wraps 'text' (whiech may contain newlines) to 'width' columns
void ui_wrap(const char *text, int width, char lines[][128], int max_lines, int *count) {
    int n = 0, len = 0;
    char cur[128] = "";
    if (width > 120) width = 120;
    for (const char *p = text; ; p++) {
        char c = *p;
        if (c == '\n' || c == '\0') {
            if (n < max_lines) { memcpy(lines[n], cur, (size_t)len); lines[n][len] = '\0'; n++; }
            len = 0; cur[0] = '\0';
            if (c == '\0') break;
            continue;
        }

        // wrap at the last space if there is one
        if (len >= width) {                       
            int cut = len;
            while (cut > 0 && cur[cut - 1] != ' ') cut--;
            if (cut == 0) cut = len;
            if (n < max_lines) { memcpy(lines[n], cur, (size_t)cut); lines[n][cut] = '\0'; n++; }
            int rest = len - cut;
            memmove(cur, cur + cut, (size_t)rest);
            len = rest;
            while (len && cur[0] == ' ') { memmove(cur, cur + 1, (size_t)--len); }
        }
        if (len == 0 && c == ' ') continue;
        cur[len++] = c;
    }
    *count = n;
}

void ui_timestamp_name(const char *prefix, const char *ext, char *out, size_t cap) {
    time_t now = time(NULL);
    char stamp[32];
    strftime(stamp, sizeof stamp, "%Y%m%d_%H%M%S", localtime(&now));
    snprintf(out, cap, "%s_%s.%s", prefix, stamp, ext);
}

void ui_abs_path(const char *path, char *out, size_t cap) {
#ifdef _WIN32
    char full[1024];
    if (_fullpath(full, path, sizeof full)) { snprintf(out, cap, "%s", full); return; }
#else
    char full[PATH_MAX];
    if (realpath(path, full)) { snprintf(out, cap, "%s", full); return; }
#endif
    snprintf(out, cap, "%s", path);
}

/*----- main menu -----------------------------------------------------------------*/


// Draw the main menu on the screen.  The caller should call term_flush() after this.
static void draw_main(void) {
    ui_header("Main menu");
    ui_line(8,  "   [1]  Encoder       text -> Morse beeps");
    ui_line(10, "   [2]  Decoder       Morse beeps -> text");
    ui_line(12, "   [3]  Settings");
    ui_line(14, "   [4]  Morse chart");
    ui_line(16, "   [5]  Exit");
    if (!mw_audio_available())
        ui_line(18, "   No PortAudio in this build: only .wav files work (no speaker or microphone).");
    ui_footer("Press 1, 2, 3, 4 or 5");
    term_flush();
}

void ui_main(void)
{
    char err[200];
    mw_audio_init(err, sizeof err);              /* quietly; screens report problems themselves */
    for (;;) {
        ui_clear();
        draw_main();
        int k = ui_wait_key();
        if (k == '1' || k == 'e' || k == 'E') ui_encoder();
        else if (k == '2' || k == 'd' || k == 'D') ui_decoder();
        else if (k == '3' || k == 's' || k == 'S') ui_settings();
        else if (k == '4' || k == 'c' || k == 'C') ui_chart();
        else if (k == '5' || k == 'q' || k == 'Q' || k == 'x' || k == 'X') break;
    }
    mw_audio_terminate();
}
