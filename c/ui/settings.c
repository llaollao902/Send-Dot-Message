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

/* TODO: the Settings screen: list the values with numbers, let the user pick one and
 * type a new value (validate the range), device pickers using mw_audio_device_info. */
void ui_settings(void) { /* TODO */ }
