/* settings.c -- the settings shared by the encoder and decoder screens.   [STARTER]
 *
 * The Settings screen (ui_settings) edits g_set; the other screens turn it into
 * an encoder or decoder configuration with settings_enc_cfg / settings_dec_cfg.
 * The decoder's first guess of the sender's speed is the encoder's speed setting. */
#include "settings.h"
#include "ui.h"
#include "audio.h"
#include <stdlib.h>
#include <string.h>

mw_settings_t g_set;

void settings_init(void) { 
    // initialize the global settings structure with default values
    g_set.wpm = MW_DEFAULT_WPM;
    g_set.tone_hz = MW_DEFAULT_TONE_HZ;
    g_set.volume = MW_DEFAULT_VOLUME;
    g_set.sensitivity = 5;
    g_set.in_device = g_set.out_device = -1;
    g_set.rate = MW_DEFAULT_RATE;
 }

void settings_enc_cfg(mw_enc_cfg_t *c) { 
    // initialize the encoder configuration structure with default 
    // values and copy the relevant settings from g_set
    mw_enc_cfg_default(c);
    c -> rate = g_set.rate; 
    c -> tone_hz = g_set.tone_hz; 
    c -> wpm = g_set.wpm; 
    c -> volume = g_set.volume;
 }

void settings_dec_cfg(mw_dec_cfg_t *c) { 
    // initialize decoder configuration structure with default
    // values and copy the relevant setings from g_set
    mw_dec_cfg_default(c);
    c -> rate = g_set.rate;
    c -> tone_hz = g_set.tone_hz;
    c -> sensitivity = g_set.sensitivity;
    c -> initial_wpm = g_set.wpm;
}

void ui_settings(void) {
    for (;;) {
        ui_clear();
        ui_header("Settings");
        char dev[200];
        ui_line(7,  "   [1]  Speed             %5.1f WPM        encoder  (5 - 40)" , g_set.wpm);
        ui_line(8,  "   [2]  Tone pitch        %5.0f Hz         both sides must use the SAME pitch" , g_set.tone_hz);
        ui_line(9,  "   [3]  Volume            %5.0f %%          encoder  (5 - 100)" , g_set.volume * 100.0);
        ui_line(10, "   [4]  Sensitivity       %5d            decoder  (1 strict ... 9 hears faint beeps)" , g_set.sensitivity);
        device_line(dev, sizeof dev, g_set.out_device, 1);
        ui_line(11, "   [5]  Speaker           %.60s", dev);
        device_line(dev, sizeof dev, g_set.in_device, 0);
        ui_line(12, "   [6]  Microphone        %.60s", dev);
        ui_line(14, "   [B]  Back to the main menu");
        ui_line(16, "   Tip: on both laptops keep the pitch the same. The decoder adapts to the");
        ui_line(17, "   sender's speed by itself, so the speed does not have to match.");
        ui_footer("Press a number to change a setting, B to go back");
        term_flush();
        int k = ui_wait_key();
        if (k == 'b' || k == 'B' || k == 'q' || k == 'Q') return;
        if (k == '1') edit_number("speed", "5 to 40 WPM", MW_MIN_WPM, MW_MAX_WPM, &g_set.wpm, 1.0);
        else if (k == '2') edit_number("pitch", "300 to 2500 Hz", MW_MIN_TONE_HZ, MW_MAX_TONE_HZ, &g_set.tone_hz, 1.0);
        else if (k == '3') edit_number("volume", "5 to 100 %", 0.05, 1.0, &g_set.volume, 100.0);
        else if (k == '4') {
            double v = g_set.sensitivity;
            edit_number("sensitivity", "1 to 9", 1, 9, &v, 1.0);
            g_set.sensitivity = (int)(v + 0.5);
        }
        else if (k == '5') pick_device(1);
        else if (k == '6') pick_device(0);
    }
}
