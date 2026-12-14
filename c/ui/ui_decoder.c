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