/* PortAudio device discovery, stream setup and speaker playback. */
#include "audio.h"
#include <stdio.h>

#ifdef MW_HAVE_PORTAUDIO
#include "audio_stream.h"

static int audio_initialized;

int mw_audio_available(void) { return 1; }

int mw_audio_init(char *err, size_t errcap)
{
    if (audio_initialized) return MW_OK;

    PaError status = Pa_Initialize();
    if (status != paNoError) {
        if (err && errcap) snprintf(err, errcap, "%s", Pa_GetErrorText(status));
        return MW_ERR_AUDIO;
    }
    audio_initialized = 1;
    return MW_OK;
}

void mw_audio_terminate(void)
{
    if (!audio_initialized) return;
    Pa_Terminate();
    audio_initialized = 0;
}

int mw_audio_default_output(void)
{
    return audio_initialized ? Pa_GetDefaultOutputDevice() : -1;
}

int mw_audio_default_input(void)
{
    return audio_initialized ? Pa_GetDefaultInputDevice() : -1;
}

static const PaDeviceInfo *device_info(int index)
{
    return audio_initialized && index >= 0 ? Pa_GetDeviceInfo(index) : NULL;
}

const char *mw_audio_device_name(int index, int output)
{
    if (index < 0) index = output ? mw_audio_default_output() : mw_audio_default_input();
    const PaDeviceInfo *info = device_info(index);
    return info ? info->name : "(none)";
}

int mw_audio_device_count(void)
{
    PaDeviceIndex count = audio_initialized ? Pa_GetDeviceCount() : 0;
    return count < 0 ? 0 : count;
}

int mw_audio_device_info(int index, char *name, size_t cap, int *in_ch, int *out_ch)
{
    const PaDeviceInfo *info = device_info(index);
    if (!info) return MW_ERR_AUDIO;
    if (name && cap) snprintf(name, cap, "%s", info->name);
    if (in_ch) *in_ch = info->maxInputChannels;
    if (out_ch) *out_ch = info->maxOutputChannels;
    return MW_OK;
}

void mw_audio_list_devices(FILE *out)
{
    int was_initialized = audio_initialized;
    char err[128];
    fprintf(out, "%s\n", Pa_GetVersionText());
    if (mw_audio_init(err, sizeof err) != MW_OK) {
        fprintf(out, "Audio device discovery failed: %s\n", err);
        return;
    }

    int count = mw_audio_device_count();
    if (!count) fprintf(out, "No audio devices found.\n");
    for (int index = 0; index < count; ++index) {
        const PaDeviceInfo *info = device_info(index);
        if (info) {
            fprintf(out, "%d: %s (%d in, %d out)\n", index, info->name,
                    info->maxInputChannels, info->maxOutputChannels);
        }
    }
    if (!was_initialized) mw_audio_terminate();
}

void mw_close_stream(PaStream *stream)
{
    if (Pa_IsStreamActive(stream) == 1) Pa_AbortStream(stream);
    Pa_CloseStream(stream);
}

int mw_open_stream(PaStream **stream, int output, int device, uint32_t rate,
                   PaStreamCallback *callback, void *state, int *channels,
                   char *err, size_t errcap)
{
    if (mw_audio_init(err, errcap) != MW_OK) return MW_ERR_AUDIO;
    if (device < 0) device = output ? mw_audio_default_output() : mw_audio_default_input();
    const PaDeviceInfo *info = device_info(device);
    PaError status = paInvalidDevice;
    if (info) {
        int max = output ? info->maxOutputChannels : info->maxInputChannels;
        PaStreamParameters params = {
            device, 1, paInt16,
            output ? info->defaultLowOutputLatency : info->defaultLowInputLatency, NULL
        };
        /* Some devices only accept stereo. Set the stride before starting. */
        for (int n = 1; n <= 2 && n <= max; ++n) {
            params.channelCount = n;
            status = Pa_OpenStream(stream, output ? NULL : &params, output ? &params : NULL,
                                   rate, paFramesPerBufferUnspecified, paNoFlag, callback, state);
            if (status != paNoError) continue;
            *channels = n;
            status = Pa_StartStream(*stream);
            if (status == paNoError) return MW_OK;
            Pa_CloseStream(*stream);
            break;
        }
    }
    if (err && errcap) snprintf(err, errcap, "%s", Pa_GetErrorText(status));
    return MW_ERR_AUDIO;
}

struct mw_player {
    PaStream *stream;
    const int16_t *samples;
    size_t length, latency;
    atomic_size_t position;
    int channels;
};

static int play(const void *input, void *output, unsigned long frames,
                const PaStreamCallbackTimeInfo *time, PaStreamCallbackFlags flags, void *state)
{
    MW_UNUSED(input); MW_UNUSED(time); MW_UNUSED(flags);
    mw_player_t *p = state;
    int16_t *dst = output;
    size_t pos = atomic_load(&p->position);
    for (unsigned long i = 0; i < frames; ++i) {
        int16_t sample = pos < p->length ? p->samples[pos++] : 0;
        *dst++ = sample;
        if (p->channels == 2) *dst++ = sample;
    }
    atomic_store(&p->position, pos);
    return pos == p->length ? paComplete : paContinue;
}

int mw_player_start(mw_player_t **out, const int16_t *samples, size_t n,
                    uint32_t rate, int device, char *err, size_t errcap)
{
    *out = NULL;
    mw_player_t *p = calloc(1, sizeof *p);
    if (!p) {
        if (err && errcap) snprintf(err, errcap, "Cannot allocate playback buffer.");
        return MW_ERR_MEMORY;
    }
    p->samples = samples;
    p->length = n;
    atomic_init(&p->position, 0);
    int rc = mw_open_stream(&p->stream, 1, device, rate, play, p, &p->channels, err, errcap);
    if (rc != MW_OK) { free(p); return rc; }
    const PaStreamInfo *info = Pa_GetStreamInfo(p->stream);
    if (info) p->latency = (size_t)(info->outputLatency * rate);
    *out = p;
    return MW_OK;
}

int mw_player_finished(const mw_player_t *p)
{
    return Pa_IsStreamActive(p->stream) != 1;
}

size_t mw_player_position(const mw_player_t *p)
{
    size_t pos = atomic_load(&p->position);
    if (mw_player_finished(p)) return pos;
    return pos > p->latency ? pos - p->latency : 0;
}

void mw_player_stop(mw_player_t *p)
{
    if (!p) return;
    mw_close_stream(p->stream);
    free(p);
}

#else
int mw_audio_available(void) { return 0; }

int mw_audio_init(char *err, size_t errcap)
{
    if (err && errcap) snprintf(err, errcap, "This build has no PortAudio support.");
    return MW_ERR_AUDIO;
}

void mw_audio_terminate(void) {}

void mw_audio_list_devices(FILE *out) { fprintf(out, "This build has no PortAudio support.\n"); }

int mw_audio_default_output(void) { return -1; }
int mw_audio_default_input(void)  { return -1; }

const char *mw_audio_device_name(int index, int output)
{
    MW_UNUSED(index); MW_UNUSED(output);
    return "(none)";
}

int mw_audio_device_count(void) { return 0; }

int mw_audio_device_info(int index, char *name, size_t cap, int *in_ch, int *out_ch)
{
    MW_UNUSED(index); MW_UNUSED(name); MW_UNUSED(cap); MW_UNUSED(in_ch); MW_UNUSED(out_ch);
    return MW_ERR_AUDIO;
}

int mw_player_start(mw_player_t **out, const int16_t *samples, size_t n,
                    uint32_t rate, int device, char *err, size_t errcap)
{
    MW_UNUSED(samples); MW_UNUSED(n); MW_UNUSED(rate); MW_UNUSED(device);
    *out = NULL;
    return mw_audio_init(err, errcap);
}

size_t mw_player_position(const mw_player_t *p) { MW_UNUSED(p); return 0; }
int    mw_player_finished(const mw_player_t *p) { MW_UNUSED(p); return 1; }
void   mw_player_stop(mw_player_t *p) { MW_UNUSED(p); }
#endif
