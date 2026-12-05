/* ui_decoder.c -- the Decoder screens.   [STARTER]
 *
 * ui_decoder(): menu  [1] Listen (microphone)   [2] Decode a WAV file   [3] Back
 *
 * [2] WAV file: ask for the path, mw_wav_read(), detect the pitch with
 *     mw_detect_tone_hz() (fall back to the Settings pitch), mw_decode_samples(),
 *     show the text.  NO SOUND IS PLAYED.  Offer to save the text to a file.
 *
 * [1] Listen: mw_recorder_start(); loop: mw_recorder_read() -> mw_decoder_feed(); redraw
 *     about 20 times a second: input level bar (term_progress_bar of rms_dbfs), a BEEP
 *     lamp (tone_on), estimated speed (wpm), the letter being built (partial) and the
 *     text so far.  Keys: C clear (mw_decoder_reset), W save the text, R save what the
 *     microphone heard as a .wav (keep a copy of the samples), Q back.
 */
#include "ui.h"
#include "settings.h"
#include "decoder.h"
#include "audio.h"

void ui_decoder(void)
{
    /* TODO */
}
