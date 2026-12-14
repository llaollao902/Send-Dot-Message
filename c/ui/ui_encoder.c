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

/* ---- playback of a finished WAV buffer ------------------------------------------- */

static void play_samples(const int16_t *s, size_t n, uint32_t rate)
{
    char err[300];
    if (!mw_audio_available()) {
        ui_message("Encoder", "Playing needs PortAudio, which this build does not have.\n"
                              "The .wav file was saved; open it in any media player.");
        return;
    }
    ui_clear();
    ui_header("Encoder > Playing");
    ui_line(8, "  Output: %.70s", mw_audio_device_name(g_set.out_device, 1));
    ui_line(9, "  Place the laptops so the speaker faces the other laptop's microphone.");
    for (int c = 3; c >= 1; c--) {
        ui_line(11, "  Starting in %d ...   (Q = cancel)" , c);
        term_flush();
        for (int t = 0; t < 50; t++) {
            int k = term_poll_key();
            if (k == 'q' || k == 'Q') return;
            mw_sleep_ms(20);
        }
    }
    mw_player_t *p = NULL;
    if (mw_player_start(&p, s, n, rate, g_set.out_device, err, sizeof err) != MW_OK) {
        ui_message("Encoder", "Cannot play the sound.\n%s", err);
        return;
    }
    double total = (double)n / rate;
    for (;;) {
        size_t pos = mw_player_position(p);
        char bar[200];
        term_progress_bar(bar, sizeof bar, n ? (double)pos / (double)n : 1.0, 40);
        ui_line(11, "  Transmitting  %s  %4.1f / %.1f s", bar, (double)pos / rate, total);
        ui_footer("Q = stop");
        term_flush();
        if (mw_player_finished(p)) break;
        int k = term_poll_key();
        if (k == 'q' || k == 'Q') break;
        mw_sleep_ms(40);
    }
    mw_player_stop(p);
    ui_line(11, "  Finished.%60s", "");
    term_flush();
    mw_sleep_ms(500);
}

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
