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

/* TODO: defaults from MW_DEFAULT_* in morsewave.h, sensitivity 5, devices -1 (default) */
void settings_init(void) { 
    g_set.wpm = MW_DEFAULT_WPM;
    g_set.tone_hz = MW_DEFAULT_TONE_HZ;
    g_set.volume = MW_DEFAULT_VOLUME;
    g_set.sensitivity = 5;
    g_set.in_device = g_set.out_device = -1;
    g_set.rate = MW_DEFAULT_RATE;
 }

/* TODO: copy wpm, tone_hz, volume, rate from g_set into the encoder configuration
 * (start from mw_enc_cfg_default) */
void settings_enc_cfg(mw_enc_cfg_t *c) { mw_enc_cfg_default(c); }

/* TODO: copy rate, tone_hz, sensitivity from g_set; initial_wpm = g_set.wpm */
void settings_dec_cfg(mw_dec_cfg_t *c) { mw_dec_cfg_default(c); }

/* TODO: the Settings screen: list the values with numbers, let the user pick one and
 * type a new value (validate the range), device pickers using mw_audio_device_info. */
void ui_settings(void) { /* TODO */ }
