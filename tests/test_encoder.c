/* test_encoder.c -- text -> audio, and WAV files.  [STARTER] */
#include "test_util.h"
#include "encoder.h"
#include "audio.h"

int main(void)
{
    TEST_BEGIN("encoder and WAV files");
    mw_enc_cfg_t c; mw_enc_cfg_default(&c);
    CHECK(c.rate == 44100 && c.wpm == 15.0 && c.tone_hz == 800.0 && mw_enc_cfg_valid(&c) == MW_OK, "defaults are valid");
    CHECK(fabs(mw_unit_seconds(15.0) - 0.08) < 1e-9, "unit at 15 WPM is 80 ms");

    int16_t *pcm = NULL; size_t n = 0;
    c.lead_s = 0; c.tail_s = 0;
    CHECK(mw_encode_text("E", &c, &pcm, &n, NULL) == MW_OK && n == 3528, "E is one dot = 1 unit = 3528 samples (got %zu)", n);
    free(pcm);
    CHECK(mw_encode_text("T", &c, &pcm, &n, NULL) == MW_OK && n == 3 * 3528, "T is one dash = 3 units");
    free(pcm);
    CHECK(mw_encode_text("###", &c, &pcm, &n, NULL) == MW_ERR_EMPTY, "nothing to send");

    mw_enc_cfg_default(&c);
    mw_enc_report_t rep;
    CHECK(mw_encode_text("SOS", &c, &pcm, &n, &rep) == MW_OK && rep.beeps == 9 && !strcmp(rep.notation, "... --- ..."), "report");
    free(rep.notation);

    CHECK(mw_wav_write("starter_test.wav", pcm, n, c.rate) == MW_OK, "write a WAV");
    int16_t *back = NULL; size_t m = 0; uint32_t rate = 0;
    CHECK(mw_wav_read("starter_test.wav", &back, &m, &rate) == MW_OK && m == n && rate == c.rate && !memcmp(pcm, back, n * 2), "read it back, identical");
    remove("starter_test.wav");
    free(pcm); free(back);
    CHECK(mw_wav_read("does_not_exist.wav", &back, &m, &rate) == MW_ERR_IO, "missing file");
    TEST_END();
}
