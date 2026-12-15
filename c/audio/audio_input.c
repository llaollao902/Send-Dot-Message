/* audio_input.c -- PortAudio microphone capture into a lock-free ring buffer.
 *
 * The PortAudio callback (real-time audio thread) copies incoming microphone
 * samples into a circular buffer without locking, while the main/UI thread
 * drains samples asynchronously via mw_recorder_read().
 */
#include "audio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef MW_HAVE_PORTAUDIO
#include <portaudio.h>
#include <stdatomic.h>

/* Power-of-two ring buffer size (1,048,576 samples = ~23.8 s at 44.1 kHz).
 * Using a power of two allows fast bitwise-AND wrap-around masking. */
#define RING_SAMPLES (1u << 20)

// internal state for an active microphone capture session
struct mw_recorder {
    PaStream *stream;           /* Active PortAudio input stream handle */
    int16_t *ring;              /* Circular sample buffer shared between threads */
    atomic_size_t head, tail;   /* Monotonic write (head) and read (tail) counters */
    atomic_uint overruns;       /* Count of buffer overflows / dropped sample chunks */
    int channels;               /* Opened hardware input channels (1 = mono, 2 = stereo) */
};

/* Real-Time Audio Callback (Producer Thread)
 *
 * Invoked by PortAudio whenever new audio frames arrive from the microphone.
 * Runs on a high-priority OS audio thread, so it must never block or call
 * malloc/free/printf.  */
static int rec_callback(const void *inv, void *out, unsigned long frames,
                        const PaStreamCallbackTimeInfo *ti, PaStreamCallbackFlags fl, void *user)
{
    (void)out; (void)ti;
    mw_recorder_t *r = user;
    const int16_t *in = inv;

    // Track driver-level input dropouts reported by PortAudio.
    if (fl & paInputOverflow) atomic_fetch_add(&r->overruns, 1);
    if (!in) return paContinue;

    /* Compute available free slots in the ring buffer using atomic indices.
     * Unsigned subtraction (head - tail) stays accurate across integer wrap. */
    size_t head = atomic_load_explicit(&r->head, memory_order_relaxed);
    size_t tail = atomic_load_explicit(&r->tail, memory_order_acquire);
    size_t space = RING_SAMPLES - (head - tail);

    /* If the main thread fell behind and the ring is full, drop excess frames
     * and increment the overrun counter rather than overwriting unread audio. */
    if (frames > space) {
        atomic_fetch_add(&r->overruns, 1);
        frames = (unsigned long)space;
    }

    /* Copy samples into the circular buffer, downmixing stereo (L+R)/2 to mono
     * if the hardware driver required opening 2 input channels. */
    for (unsigned long i = 0; i < frames; i++) {
        int v = in[i * r->channels];
        if (r->channels > 1) v = (v + in[i * r->channels + 1]) / 2;
        r->ring[(head + i) & (RING_SAMPLES - 1)] = (int16_t)v;
    }

    /* Publish the updated write position with release ordering so the consumer
     * sees all newly written samples before seeing the new head index. */
    atomic_store_explicit(&r->head, head + frames, memory_order_release);
    return paContinue;
}

/* Stream Initialization & Start
 *
 * Validates the input device, allocates the ring buffer, opens a 16-bit PCM
 * input stream (trying mono first, then stereo fallback), and starts capture.*/
int mw_recorder_start(mw_recorder_t **out, uint32_t rate, int device, char *err, size_t errcap)
{
    if (!out || rate == 0) return MW_ERR_PARAM;
    *out = NULL;
    if (mw_audio_init(err, errcap) != MW_OK) return MW_ERR_AUDIO;

    // Resolve default microphone if device < 0 and verify it has input channels.
    int dev = device >= 0 ? device : mw_audio_default_input();
    if (dev < 0) {
        if (err && errcap) {
            snprintf(err, errcap, "No microphone (audio input device) is available. Check that one is "
                                  "connected and that microphone access is allowed.");
        }
        return MW_ERR_AUDIO;
    }
    const PaDeviceInfo *di = Pa_GetDeviceInfo(dev);
    if (!di || di->maxInputChannels < 1) {
        if (err && errcap) {
            snprintf(err, errcap, "Device %d cannot record (no input channels). Run 'morsewave devices'.", dev);
        }
        return MW_ERR_AUDIO;
    }

    // Allocate recorder state and the 1M-sample ring buffer on the heap.
    mw_recorder_t *r = calloc(1, sizeof *r);
    if (!r) return MW_ERR_MEMORY;
    r->ring = malloc(RING_SAMPLES * sizeof(int16_t));
    if (!r->ring) { free(r); return MW_ERR_MEMORY; }

    /* Open the PortAudio input stream: try 1 channel (mono) first, then fall
     * back to 2 channels (stereo) for Windows/ALSA drivers that reject mono. */
    PaError e = paInvalidDevice;
    for (int ch = 1; ch <= 2 && ch <= di->maxInputChannels; ch++) {
        PaStreamParameters sp;
        memset(&sp, 0, sizeof sp);
        sp.device = dev;
        sp.channelCount = ch;
        sp.sampleFormat = paInt16;
        sp.suggestedLatency = di->defaultHighInputLatency;
        r->channels = ch;
        e = Pa_OpenStream(&r->stream, &sp, NULL, rate, paFramesPerBufferUnspecified, paClipOff,
                          rec_callback, r);
        if (e == paNoError) break;
    }
    if (e != paNoError) {
        if (err && errcap) {
            snprintf(err, errcap, "Cannot open microphone '%s' at %u Hz: %s. If it is blocked, enable "
                                  "microphone access for desktop apps in Windows privacy settings.",
                     di->name, rate, Pa_GetErrorText(e));
        }
        free(r->ring); free(r);
        return MW_ERR_AUDIO;
    }

    /* Start the background audio capture thread. */
    e = Pa_StartStream(r->stream);
    if (e != paNoError) {
        if (err && errcap) {
            snprintf(err, errcap, "Cannot start microphone capture: %s", Pa_GetErrorText(e));
        }
        Pa_CloseStream(r->stream); free(r->ring); free(r);
        return MW_ERR_AUDIO;
    }

    *out = r;
    return MW_OK;
}

//Non-Blocking Main-Thread Read & Teardown
size_t mw_recorder_read(mw_recorder_t *r, int16_t *dst, size_t max)
{
    if (!r || !dst || max == 0) return 0;

    // Read up to `max` unread samples currently sitting in the ring buffer
    size_t head = atomic_load_explicit(&r->head, memory_order_acquire);
    size_t tail = atomic_load_explicit(&r->tail, memory_order_relaxed);
    size_t n = head - tail;
    if (n > max) n = max;

    for (size_t i = 0; i < n; i++) dst[i] = r->ring[(tail + i) & (RING_SAMPLES - 1)];

    // Advance tail with release ordering so those slots can be reused.
    atomic_store_explicit(&r->tail, tail + n, memory_order_release);
    return n;
}

uint32_t mw_recorder_overruns(const mw_recorder_t *r)
{
    if (!r) return 0;
    return atomic_load_explicit((atomic_uint *)&r->overruns, memory_order_relaxed);
}

void mw_recorder_stop(mw_recorder_t *r)
{
    if (!r) return;
    Pa_AbortStream(r->stream);
    Pa_CloseStream(r->stream);
    free(r->ring);
    free(r);
}

#else  // w/o PA fallback stubs

int mw_recorder_start(mw_recorder_t **out, uint32_t rate, int device, char *err, size_t errcap)
{
    (void)rate; (void)device;
    if (out) *out = NULL;
    return mw_audio_init(err, errcap);
}
size_t mw_recorder_read(mw_recorder_t *r, int16_t *d, size_t m) { (void)r; (void)d; (void)m; return 0; }
uint32_t mw_recorder_overruns(const mw_recorder_t *r) { (void)r; return 0; }
void mw_recorder_stop(mw_recorder_t *r) { (void)r; }
#endif