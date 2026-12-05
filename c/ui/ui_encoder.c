/* ui_encoder.c -- the Encoder screens.   [STARTER]
 *
 * ui_encoder(): menu  [1] Text file   [2] Type a message   [3] Back
 *
 * Both modes finish the same way:
 *   1. mw_encode_text() with settings_enc_cfg(); show the Morse notation (wrap it with
 *      ui_wrap), the number of beeps and the duration; warn about skipped characters
 *   2. ask for the .wav file name (default ui_timestamp_name("morse_", ".wav")) and save
 *      it with mw_wav_write()
 *   3. ask "play it now?" -> 3 second countdown, then mw_player_start(); show progress
 *      with mw_player_position() until mw_player_finished() or a key is pressed
 *   Handle every error with mw_strerror(); free what you malloc'd.
 *
 * Mode [1] asks for a file path (mw_load_text_file); mode [2] reads a line of text.
 */
#include "ui.h"
#include "settings.h"
#include "encoder.h"
#include "audio.h"

void ui_encoder(void)
{
    /* TODO */
}
