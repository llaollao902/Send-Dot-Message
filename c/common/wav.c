/* wav.c -- reading and writing 16-bit PCM WAV files.   [STARTER]
 *
 * The 44-byte header is written by the assembly routine mw_wav_header
 * (asm/encoder/wavhdr.asm); fields are read with mw_load_le16 / mw_load_le32. */
#include "audio.h"
#include "asm_interface.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* open `path` for writing ("wb"; MW_ERR_IO if it fails), build the header
 * with mw_wav_header(), write header + n samples (little endian, which is how
 * an x86 stores int16 already), close.  Return MW_OK, or MW_ERR_IO if anything
 * failed (check fclose too). */
int mw_wav_write(const char *path, const int16_t *samples, size_t n, uint32_t rate)
{
    // error on no path, samples, and n > 0 or max
    if (!path || (!samples && n > 0) || n > UINT32_MAX/2u) {
        return MW_ERR_IO;
    }

    // open path for writing 
    FILE *fp = fopen(path, "wb");

    // errors on fail
    if (!fp) {
        return MW_ERR_IO;
    }

    // builds the 44-byte header 
    uint8_t hdr[44];
    mw_wav_header(hdr, (uint32_t)n, rate);

    // error checks on fwrie and fclose
    if (fwrite(hdr, 1, sizeof(hdr), fp) != sizeof(hdr)) {
        fclose(fp);
        return MW_ERR_IO;
    }

    if (n > 0 && fwrite(samples, sizeof(int16_t), n, fp) != n) {
        fclose(fp);
        return MW_ERR_IO;
    }

    if (fclose(fp) != 0) {
        return MW_ERR_IO;
    }

    // success build
    return MW_OK;
}

/* read a WAV file:
 *   1. the first 12 bytes must be "RIFF" .... "WAVE"      (else MW_ERR_FORMAT)
 *   2. walk the chunks: 8 bytes (4-letter name + 4-byte length) each; skip chunks
 *      you do not need (chunks are padded to an even length)
 *   3. "fmt " chunk: format (must be 1 = PCM), channels (1 or 2), sample rate,
 *      bits per sample (must be 16)
 *   4. "data" chunk: the samples.  Stereo -> average the two channels to mono.
 *   *samples is malloc'd; the caller frees it.  Return MW_OK / MW_ERR_*. */

int mw_wav_read(const char *path, int16_t **samples, size_t *n, uint32_t *rate)
{
    // error on no path, samples, n, or rate
    if (!path || !samples || !n || !rate) {
        return MW_ERR_IO;
    }

    // initializes references
    *samples = NULL;
    *n = 0;
    *rate = 0;

    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return MW_ERR_IO;
    }

    // verify 12-byte RIFF / WAVE header
    // reads and compare
    uint8_t riff[12];
    if (fread(riff, 1, sizeof(riff), fp) != sizeof(riff) ||
        memcmp(riff, "RIFF", 4) != 0 ||
        memcmp(riff + 8, "WAVE", 4) != 0) {
        fclose(fp);
        return MW_ERR_FORMAT;
    }

    int have_fmt = 0;
    int have_data = 0;
    uint32_t channels = 0;
    uint32_t samp_rate = 0;
    uint8_t *raw_data = NULL;
    uint32_t data_bytes = 0;

    // walk subchunks until both "fmt " and "data" are read
    uint8_t chdr[8];
    while (!(have_fmt && have_data) && fread(chdr, 1, sizeof(chdr), fp) == sizeof(chdr)) {
        uint32_t chunk_len = mw_load_le32(chdr + 4);
        uint32_t pad = chunk_len & 1u;

        if (memcmp(chdr, "fmt ", 4) == 0) {
            if (have_fmt || chunk_len < 16u) {
                free(raw_data);
                fclose(fp);
                return MW_ERR_FORMAT;
            }

            uint8_t fmt[16];
            if (fread(fmt, 1, sizeof(fmt), fp) != sizeof(fmt)) {
                free(raw_data);
                fclose(fp);
                return MW_ERR_FORMAT;
            }

            // validate PCM format (1), channels (1 or 2), rate, and 16-bit depth 
            uint32_t audio_fmt = mw_load_le16(fmt + 0);
            channels = mw_load_le16(fmt + 2);
            samp_rate = mw_load_le32(fmt + 4);
            uint32_t bits_per_sample = mw_load_le16(fmt + 14);

            if (audio_fmt != 1u || (channels != 1u && channels != 2u) ||
                samp_rate == 0u || bits_per_sample != 16u) {
                free(raw_data);
                fclose(fp);
                return MW_ERR_FORMAT;
            }

            uint32_t skip = (chunk_len - 16u) + pad;
            if (skip > (uint32_t)LONG_MAX ||
                (skip > 0u && fseek(fp, (long)skip, SEEK_CUR) != 0)) {
                free(raw_data);
                fclose(fp);
                return MW_ERR_FORMAT;
            }

            have_fmt = 1;
        } else if (memcmp(chdr, "data", 4) == 0) {
            if (have_data) {
                free(raw_data);
                fclose(fp);
                return MW_ERR_FORMAT;
            }

            data_bytes = chunk_len;
            if (data_bytes > 0u) {
                raw_data = malloc(data_bytes);
                if (!raw_data) {
                    fclose(fp);
                    return MW_ERR_IO;
                }
                if (fread(raw_data, 1, data_bytes, fp) != data_bytes) {
                    free(raw_data);
                    fclose(fp);
                    return MW_ERR_FORMAT;
                }
            }

            if (pad > 0u && fseek(fp, 1L, SEEK_CUR) != 0) {
                free(raw_data);
                fclose(fp);
                return MW_ERR_FORMAT;
            }

            have_data = 1;
        } else {
            // skip unknown chunks (e.g., LIST, INFO, JUNK) plus even-byte padding
            if (chunk_len > (uint32_t)LONG_MAX - pad ||
                fseek(fp, (long)(chunk_len + pad), SEEK_CUR) != 0) {
                free(raw_data);
                fclose(fp);
                return MW_ERR_FORMAT;
            }
        }
    }

    fclose(fp);

    if (!have_fmt || !have_data) {
        free(raw_data);
        return MW_ERR_FORMAT;
    }

    // convert 16-bit PCM frames to mono int16_t array
    size_t frame_bytes = (size_t)channels * 2u;
    if (data_bytes % frame_bytes != 0u) {
        free(raw_data);
        return MW_ERR_FORMAT;
    }

    size_t num_frames = data_bytes / frame_bytes;
    int16_t *out = malloc(num_frames > 0u ? num_frames * sizeof(int16_t) : sizeof(int16_t));
    if (!out) {
        free(raw_data);
        return MW_ERR_IO;
    }

    if (channels == 1u) {
        for (size_t i = 0; i < num_frames; i++) {
            out[i] = (int16_t)mw_load_le16(raw_data + i * 2u);
        }
    } else {
        for (size_t i = 0; i < num_frames; i++) {
            int32_t left  = (int16_t)mw_load_le16(raw_data + i * 4u);
            int32_t right = (int16_t)mw_load_le16(raw_data + i * 4u + 2u);
            out[i] = (int16_t)((left + right) / 2);
        }
    }

    free(raw_data);
    *samples = out;
    *n = num_frames;
    *rate = samp_rate;
    return MW_OK;
}