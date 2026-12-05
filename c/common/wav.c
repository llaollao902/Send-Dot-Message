/* wav.c -- reading and writing 16-bit PCM WAV files.   [STARTER]
 *
 * The 44-byte header is written by the assembly routine mw_wav_header
 * (asm/encoder/wavhdr.asm); fields are read with mw_load_le16 / mw_load_le32. */
#include "audio.h"
#include "asm_interface.h"
#include <stdlib.h>
#include <string.h>

/* TODO: open `path` for writing ("wb"; MW_ERR_IO if it fails), build the header
 * with mw_wav_header(), write header + n samples (little endian, which is how
 * an x86 stores int16 already), close.  Return MW_OK, or MW_ERR_IO if anything
 * failed (check fclose too). */
int mw_wav_write(const char *path, const int16_t *samples, size_t n, uint32_t rate)
{
    MW_UNUSED(path); MW_UNUSED(samples); MW_UNUSED(n); MW_UNUSED(rate);
    return MW_ERR_IO;
}

/* TODO: read a WAV file:
 *   1. the first 12 bytes must be "RIFF" .... "WAVE"      (else MW_ERR_FORMAT)
 *   2. walk the chunks: 8 bytes (4-letter name + 4-byte length) each; skip chunks
 *      you do not need (chunks are padded to an even length)
 *   3. "fmt " chunk: format (must be 1 = PCM), channels (1 or 2), sample rate,
 *      bits per sample (must be 16)
 *   4. "data" chunk: the samples.  Stereo -> average the two channels to mono.
 *   *samples is malloc'd; the caller frees it.  Return MW_OK / MW_ERR_*. */
int mw_wav_read(const char *path, int16_t **samples, size_t *n, uint32_t *rate)
{
    MW_UNUSED(path); MW_UNUSED(rate);
    *samples = NULL; *n = 0;
    return MW_ERR_IO;
}
