/* ui_encoder.c -- the Encoder screens: text file or typed message. */
#define _POSIX_C_SOURCE 200809L
#include "ui.h"
#include "settings.h"
#include "audio.h"
#include "encoder.h"
#include "decoder.h"
#include "morse.h"
#include <stdlib.h>
#include <string.h>

#define MAX_TYPED 4096

void ui_encoder(void) {
    for (;;) {
        ui_clear();
        ui_header("Encoder   text  ->  Morse beeps");
        ui_line(8,  "   [1]  Text file            read a message from a .txt file, make a .wav");
        ui_line(10, "   [2]  Type a message       type the text here, make a .wav");
        ui_line(12, "   [3]  Back");
        ui_line(14, "   Speed %.1f WPM  |  Pitch %.0f Hz  |  Volume %.0f%%   (change in Settings)" ,
                g_set.wpm, g_set.tone_hz, g_set.volume * 100.0);
        ui_footer("Press 1, 2 or 3");
        term_flush();
        int k = ui_wait_key();
        if (k == '1') mode_file();
        else if (k == '2') mode_typed();
        else if (k == '3' || k == 'b' || k == 'B' || k == 'q' || k == 'Q') return;
    }
}
