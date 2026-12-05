/* audio_input.c -- microphone capture.   [STARTER]
 *
 * With PortAudio: open a paInt16 mono INPUT stream (try the requested rate) with a
 * callback that copies the samples into a ring buffer; mw_recorder_read() drains it
 * from the main thread without blocking.  A full ring drops data and counts
 * overruns.  Use atomics (<stdatomic.h>) for the read/write positions.
 * Without PortAudio: return MW_ERR_AUDIO like audio_output.c does. */
#include "audio.h"
#include <stdio.h>

int mw_recorder_start(mw_recorder_t **out, uint32_t rate, int device, char *err, size_t errcap)
{
    MW_UNUSED(rate); MW_UNUSED(device);
    *out = NULL;
    return mw_audio_init(err, errcap);                                            /* TODO */
}

size_t   mw_recorder_read(mw_recorder_t *r, int16_t *dst, size_t max)
{
    MW_UNUSED(r); MW_UNUSED(dst); MW_UNUSED(max);
    return 0;                                                                     /* TODO */
}

uint32_t mw_recorder_overruns(const mw_recorder_t *r) { MW_UNUSED(r); return 0; } /* TODO */
void     mw_recorder_stop(mw_recorder_t *r)           { MW_UNUSED(r); }           /* TODO */
