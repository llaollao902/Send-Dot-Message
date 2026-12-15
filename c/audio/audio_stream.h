/* Internal PortAudio stream setup shared by playback and capture. */
#ifndef MW_AUDIO_STREAM_H
#define MW_AUDIO_STREAM_H

#include "audio.h"
#include <portaudio.h>
#include <stdatomic.h>
#include <stdlib.h>

int mw_open_stream(PaStream **stream, int output, int device, uint32_t rate,
                   PaStreamCallback *callback, void *state, int *channels,
                   char *err, size_t errcap);
void mw_close_stream(PaStream *stream);

#endif
