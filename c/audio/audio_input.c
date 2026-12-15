/* Microphone capture. The callback produces frames and the UI consumes them. */
#include "audio.h"

#ifdef MW_HAVE_PORTAUDIO
#include "audio_stream.h"

/* A power of two keeps indexing valid when the unsigned counters wrap. */
#define RING_SIZE 65536u

struct mw_recorder {
    PaStream *stream;
    int channels;
    atomic_uint read_pos, write_pos, overruns;
    int16_t ring[RING_SIZE];
};

static int record(const void *input, void *output, unsigned long frames,
                  const PaStreamCallbackTimeInfo *time, PaStreamCallbackFlags flags, void *state)
{
    MW_UNUSED(output); MW_UNUSED(time);
    mw_recorder_t *r = state;
    const int16_t *src = input;
    unsigned pos = atomic_load(&r->write_pos);
    unsigned used = pos - atomic_load(&r->read_pos);
    if (!src || frames > RING_SIZE - used) {
        atomic_fetch_add(&r->overruns, 1);
        return paContinue;
    }
    if (flags & paInputOverflow) atomic_fetch_add(&r->overruns, 1);
    for (unsigned long i = 0; i < frames; ++i) {
        int sample = src[0];
        if (r->channels == 2) sample = (sample + src[1]) / 2;
        r->ring[pos++ % RING_SIZE] = (int16_t)sample;
        src += r->channels;
    }
    atomic_store(&r->write_pos, pos);
    return paContinue;
}

int mw_recorder_start(mw_recorder_t **out, uint32_t rate, int device, char *err, size_t errcap)
{
    *out = NULL;
    mw_recorder_t *r = calloc(1, sizeof *r);
    if (!r) {
        if (err && errcap) snprintf(err, errcap, "Cannot allocate recording buffer.");
        return MW_ERR_MEMORY;
    }
    atomic_init(&r->read_pos, 0);
    atomic_init(&r->write_pos, 0);
    atomic_init(&r->overruns, 0);
    int rc = mw_open_stream(&r->stream, 0, device, rate, record, r, &r->channels, err, errcap);
    if (rc != MW_OK) { free(r); return rc; }
    *out = r;
    return MW_OK;
}

size_t mw_recorder_read(mw_recorder_t *r, int16_t *dst, size_t max)
{
    unsigned pos = atomic_load(&r->read_pos);
    size_t n = atomic_load(&r->write_pos) - pos;
    if (n > max) n = max;
    for (size_t i = 0; i < n; ++i) dst[i] = r->ring[pos++ % RING_SIZE];
    atomic_store(&r->read_pos, pos);
    return n;
}

uint32_t mw_recorder_overruns(const mw_recorder_t *r) { return atomic_load(&r->overruns); }

void mw_recorder_stop(mw_recorder_t *r)
{
    if (!r) return;
    mw_close_stream(r->stream);
    free(r);
}
#else
int mw_recorder_start(mw_recorder_t **out, uint32_t rate, int device, char *err, size_t errcap)
{
    MW_UNUSED(rate); MW_UNUSED(device);
    *out = NULL;
    return mw_audio_init(err, errcap);
}

size_t mw_recorder_read(mw_recorder_t *r, int16_t *dst, size_t max)
{
    MW_UNUSED(r); MW_UNUSED(dst); MW_UNUSED(max);
    return 0;
}

uint32_t mw_recorder_overruns(const mw_recorder_t *r) { MW_UNUSED(r); return 0; }
void mw_recorder_stop(mw_recorder_t *r) { MW_UNUSED(r); }
#endif
