/* audio_output.c -- PortAudio backend: device enumeration and speaker playback.
 *
 * Manages PortAudio initialization, audio device discovery, and asynchronous
 * speaker playback via a lock-free callback. When built without PortAudio
 * (MW_HAVE_PORTAUDIO undefined), fallback stubs allow WAV-only commands to run.
 */
#include "audio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef MW_HAVE_PORTAUDIO
#include <portaudio.h>
#include <stdatomic.h>

// PA lifecycle and queries
static int g_pa_ready;

int mw_audio_available(void) { return 1; }

// initializes PA once; subsequent calls return MW_OK immediately
int mw_audio_init(char *err, size_t errcap)
{
    if (g_pa_ready) return MW_OK;
    PaError e = Pa_Initialize();
    if (e != paNoError) {
        if (err && errcap) {
            snprintf(err, errcap, "PortAudio initialisation failed: %s", Pa_GetErrorText(e));
        }
        return MW_ERR_AUDIO;
    }
    g_pa_ready = 1;
    return MW_OK;
}

void mw_audio_terminate(void)
{
    if (g_pa_ready) { Pa_Terminate(); g_pa_ready = 0; }
}

int mw_audio_default_output(void)
{
    if (!g_pa_ready) return -1;
    PaDeviceIndex d = Pa_GetDefaultOutputDevice();
    return d == paNoDevice ? -1 : (int)d;
}

int mw_audio_default_input(void)
{
    if (!g_pa_ready) return -1;
    PaDeviceIndex d = Pa_GetDefaultInputDevice();
    return d == paNoDevice ? -1 : (int)d;
}

const char *mw_audio_device_name(int index, int output)
{
    if (!g_pa_ready) return "(audio not initialised)";
    if (index < 0) index = output ? mw_audio_default_output() : mw_audio_default_input();
    if (index < 0) return "(none)";
    const PaDeviceInfo *di = Pa_GetDeviceInfo(index);
    return di ? di->name : "(none)";
}

int mw_audio_device_count(void)
{
    if (!g_pa_ready) return 0;
    int n = Pa_GetDeviceCount();
    return n < 0 ? 0 : n;
}

int mw_audio_device_info(int index, char *name, size_t cap, int *in_ch, int *out_ch)
{
    if (!g_pa_ready) return MW_ERR_AUDIO;
    const PaDeviceInfo *di = Pa_GetDeviceInfo(index);
    if (!di) return MW_ERR_PARAM;
    const PaHostApiInfo *ha = Pa_GetHostApiInfo(di->hostApi);
    if (name && cap) snprintf(name, cap, "%s (%s)", di->name, ha ? ha->name : "?");
    if (in_ch) *in_ch = di->maxInputChannels;
    if (out_ch) *out_ch = di->maxOutputChannels;
    return MW_OK;
}

// prints all detected input/output devices and marks the system defaults
void mw_audio_list_devices(FILE *out)
{
    if (!out) return;
    if (!g_pa_ready) { fprintf(out, "Audio backend not initialised.\n"); return; }
    int n = Pa_GetDeviceCount();
    int din = mw_audio_default_input(), dout = mw_audio_default_output();
    fprintf(out, "Audio devices:\n");
    for (int i = 0; i < n; i++) {
        const PaDeviceInfo *di = Pa_GetDeviceInfo(i);
        if (!di) continue;
        const PaHostApiInfo *ha = Pa_GetHostApiInfo(di->hostApi);
        fprintf(out, "  [%2d] %-44.44s %-14.14s in:%d out:%d %5.0f Hz%s%s\n", i, di->name,
                ha ? ha->name : "?", di->maxInputChannels, di->maxOutputChannels,
                di->defaultSampleRate, i == din ? "  <default input>" : "",
                i == dout ? "  <default output>" : "");
    }
    if (n <= 0) fprintf(out, "  (no audio devices found)\n");
}


// realtime speaker and callback
 struct mw_player {
    PaStream *stream;           // Active PortAudio output stream handle
    int16_t *samples;           // Heap-owned copy of mono 16-bit PCM samples
    size_t n;                   // Total mono sample count
    atomic_size_t pos;          // Number of mono samples handed to callback so far
    int channels;               // Opened hardware output channels (1 or 2) 
    double latency_samples;     // Hardware buffer delay in samples for position tracking
};

/* Called by PortAudio whenever the speaker hardware needs `frames` more PCM
 * frames. Duplicates mono samples across stereo channels if needed and pads
 * the end of the final buffer with silence before signaling paComplete. */
static int play_callback(const void *in, void *outv, unsigned long frames,
                         const PaStreamCallbackTimeInfo *ti, PaStreamCallbackFlags fl, void *user)
{
    (void)in; (void)ti; (void)fl;
    mw_player_t *p = user;
    int16_t *out = outv;

    size_t pos = atomic_load_explicit(&p->pos, memory_order_relaxed);
    size_t avail = p->n > pos ? p->n - pos : 0;
    size_t take = avail < frames ? avail : frames;

    // Copy available mono samples (duplicating across channels if stereo)
    for (size_t i = 0; i < take; i++)
        for (int c = 0; c < p->channels; c++) out[i * p->channels + c] = p->samples[pos + i];

    // Fill any trailing frames in the final hardware buffer with silence (0)
    for (size_t i = take; i < frames; i++)
        for (int c = 0; c < p->channels; c++) out[i * p->channels + c] = 0;

    atomic_store_explicit(&p->pos, pos + take, memory_order_release);

    /* Returning paComplete lets PortAudio drain all queued samples out of the
     * sound card before marking the stream inactive. */
    return take < frames ? paComplete : paContinue;
}

/* Copies the PCM buffer, opens the output stream (mono with stereo fallback),
 * and starts asynchronous speaker playback. */
int mw_player_start(mw_player_t **out, const int16_t *samples, size_t n, uint32_t rate,
                    int device, char *err, size_t errcap)
{
    if (!out || (!samples && n > 0) || rate == 0) return MW_ERR_PARAM;
    *out = NULL;
    if (mw_audio_init(err, errcap) != MW_OK) return MW_ERR_AUDIO;

    // Resolve default speaker if device < 0 and verify it supports output
    int dev = device >= 0 ? device : mw_audio_default_output();
    if (dev < 0) {
        if (err && errcap) snprintf(err, errcap, "No speaker (audio output device) is available.");
        return MW_ERR_AUDIO;
    }
    const PaDeviceInfo *di = Pa_GetDeviceInfo(dev);
    if (!di || di->maxOutputChannels < 1) {
        if (err && errcap) {
            snprintf(err, errcap, "Device %d cannot play audio (no output channels). Run 'morsewave devices'.", dev);
        }
        return MW_ERR_AUDIO;
    }

    /* Own a private heap copy of the samples so playback stays memory-safe
     * even if the caller frees or reuses its buffer while audio is playing. */
    mw_player_t *p = calloc(1, sizeof *p);
    if (!p) return MW_ERR_MEMORY;
    if (n > 0) {
        p->samples = malloc(n * sizeof(int16_t));
        if (!p->samples) { free(p); return MW_ERR_MEMORY; }
        memcpy(p->samples, samples, n * sizeof(int16_t));
    }
    p->n = n;

    // Try 1-channel (mono) output first, falling back to 2-channel (stereo)
    PaError e = paInvalidDevice;
    for (int ch = 1; ch <= 2 && ch <= di->maxOutputChannels; ch++) {
        PaStreamParameters sp;
        memset(&sp, 0, sizeof sp);
        sp.device = dev;
        sp.channelCount = ch;
        sp.sampleFormat = paInt16;
        sp.suggestedLatency = di->defaultHighOutputLatency;
        p->channels = ch;
        e = Pa_OpenStream(&p->stream, NULL, &sp, rate, paFramesPerBufferUnspecified, paClipOff,
                          play_callback, p);
        if (e == paNoError) break;
    }
    if (e != paNoError) {
        if (err && errcap) {
            snprintf(err, errcap, "Cannot open '%s' at %u Hz: %s", di->name, rate, Pa_GetErrorText(e));
        }
        free(p->samples); free(p);
        return MW_ERR_AUDIO;
    }

    // convert reported output latency (seconds) to sample count for UI progress.
    const PaStreamInfo *si = Pa_GetStreamInfo(p->stream);
    p->latency_samples = si ? si->outputLatency * rate : 0.0;

    e = Pa_StartStream(p->stream);
    if (e != paNoError) {
        if (err && errcap) {
            snprintf(err, errcap, "Cannot start the audio stream: %s", Pa_GetErrorText(e));
        }
        Pa_CloseStream(p->stream);
        free(p->samples); free(p);
        return MW_ERR_AUDIO;
    }

    *out = p;
    return MW_OK;
}

//returns the estimated sample index currently audible at the physical speaker.
size_t mw_player_position(const mw_player_t *p)
{
    if (!p) return 0;
    size_t pos = atomic_load_explicit((atomic_size_t *)&p->pos, memory_order_acquire);
    double audible = (double)pos - p->latency_samples;
    if (audible < 0) return 0;
    return (size_t)audible > p->n ? p->n : (size_t)audible;
}

//returns 1 once playback finishes draining through hardware or stops early
int mw_player_finished(const mw_player_t *p)
{
    if (!p) return 1;
    size_t pos = atomic_load_explicit((atomic_size_t *)&p->pos, memory_order_acquire);
    if (pos < p->n) return Pa_IsStreamActive(p->stream) != 1;
    return mw_player_position(p) >= p->n || Pa_IsStreamActive(p->stream) != 1;
}

void mw_player_stop(mw_player_t *p)
{
    if (!p) return;
    Pa_AbortStream(p->stream);
    Pa_CloseStream(p->stream);
    free(p->samples);
    free(p);
}

#else  // w/o PA fallback stubs

int mw_audio_available(void) { return 0; }
int mw_audio_init(char *err, size_t errcap)
{
    if (err && errcap) snprintf(err, errcap, "This build has no PortAudio support.");
    return MW_ERR_AUDIO;
}
void mw_audio_terminate(void) {}
void mw_audio_list_devices(FILE *out) { if (out) fprintf(out, "No PortAudio support in this build.\n"); }
int mw_audio_default_output(void) { return -1; }
int mw_audio_default_input(void) { return -1; }
const char *mw_audio_device_name(int index, int output) { (void)index; (void)output; return "(none)"; }
int mw_audio_device_count(void) { return 0; }
int mw_audio_device_info(int i, char *n, size_t c, int *a, int *b) { (void)i; (void)n; (void)c; (void)a; (void)b; return MW_ERR_AUDIO; }
int mw_player_start(mw_player_t **out, const int16_t *s, size_t n, uint32_t r, int d, char *err, size_t cap)
{
    (void)s; (void)n; (void)r; (void)d;
    if (out) *out = NULL;
    return mw_audio_init(err, cap);
}
size_t mw_player_position(const mw_player_t *p) { (void)p; return 0; }
int mw_player_finished(const mw_player_t *p) { (void)p; return 1; }
void mw_player_stop(mw_player_t *p) { (void)p; }
#endif