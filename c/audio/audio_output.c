/* audio_output.c -- PortAudio backend and speaker playback.   [STARTER]
 *
 * PortAudio is the only third-party library.  Docs: http://www.portaudio.com
 * Use  #ifdef MW_HAVE_PORTAUDIO  around the real code (the Makefile defines it when
 * PortAudio is installed) so the project still builds without it.
 *
 * Without PortAudio every function must fail politely: available() = 0,
 * init() returns MW_ERR_AUDIO and fills `err` with an explanation.
 *
 * With PortAudio, roughly:
 *   mw_audio_init        Pa_Initialize() once (remember it); error text from Pa_GetErrorText
 *   mw_audio_terminate   Pa_Terminate()
 *   device functions     Pa_GetDeviceCount / Pa_GetDeviceInfo / Pa_GetHostApiInfo /
 *                        Pa_GetDefaultOutputDevice / Pa_GetDefaultInputDevice
 *   mw_player_*          Pa_OpenStream with paInt16 output and a CALLBACK that copies
 *                        the next samples (silence at the end); mono data may need
 *                        duplicating to 2 channels.  position() = samples handed to the
 *                        callback minus the output latency.  finished() when all played.
 *                        Pa_AbortStream + Pa_CloseStream in stop().
 */
#include "audio.h"
#include <stdio.h>
#include <string.h>

/* TODO: return 1 when built with PortAudio */
int mw_audio_available(void) { return 0; }

int mw_audio_init(char *err, size_t errcap)
{
    if (err && errcap) snprintf(err, errcap, "Audio is not implemented yet.");   /* TODO */
    return MW_ERR_AUDIO;
}

void mw_audio_terminate(void) { /* TODO */ }

/* TODO: print one line per device: index, name, input/output channels */
void mw_audio_list_devices(FILE *out) { fprintf(out, "No audio devices (not implemented yet).\n"); }

int mw_audio_default_output(void) { return -1; }                                  /* TODO */
int mw_audio_default_input(void)  { return -1; }                                  /* TODO */

const char *mw_audio_device_name(int index, int output)
{
    MW_UNUSED(index); MW_UNUSED(output);
    return "(none)";                                                              /* TODO */
}

int mw_audio_device_count(void) { return 0; }                                     /* TODO */

int mw_audio_device_info(int index, char *name, size_t cap, int *in_ch, int *out_ch)
{
    MW_UNUSED(index); MW_UNUSED(name); MW_UNUSED(cap); MW_UNUSED(in_ch); MW_UNUSED(out_ch);
    return MW_ERR_AUDIO;                                                          /* TODO */
}

int mw_player_start(mw_player_t **out, const int16_t *samples, size_t n,
                    uint32_t rate, int device, char *err, size_t errcap)
{
    MW_UNUSED(samples); MW_UNUSED(n); MW_UNUSED(rate); MW_UNUSED(device);
    *out = NULL;
    return mw_audio_init(err, errcap);                                            /* TODO */
}

size_t mw_player_position(const mw_player_t *p) { MW_UNUSED(p); return 0; }       /* TODO */
int    mw_player_finished(const mw_player_t *p) { MW_UNUSED(p); return 1; }       /* TODO */
void   mw_player_stop(mw_player_t *p)           { MW_UNUSED(p); }                 /* TODO */
