/* test_decoder.c -- audio -> text.  [STARTER]
 * Needs the whole encoder AND the decoder.  Add harder cases as you go: other speeds,
 * volumes, sample rates, background noise (see docs/MORSE.md). */
#include "test_util.h"
#include "encoder.h"
#include "decoder.h"

static char *roundtrip(const char *text, double wpm, double hz, uint32_t rate)
{
    mw_enc_cfg_t c; mw_enc_cfg_default(&c);
    c.wpm = wpm; c.tone_hz = hz; c.rate = rate;
    int16_t *pcm = NULL; size_t n = 0;
    if (mw_encode_text(text, &c, &pcm, &n, NULL) != MW_OK) return NULL;
    mw_dec_cfg_t d; mw_dec_cfg_default(&d);
    d.rate = rate; d.tone_hz = hz; d.initial_wpm = wpm;
    char *out = NULL;
    mw_decode_samples(pcm, n, &d, &out, NULL);
    free(pcm);
    return out;
}

int main(void)
{
    TEST_BEGIN("decoder");
    mw_morse_init();
    static const struct { const char *text; double wpm; double hz; uint32_t rate; } cases[] = {
        {"SOS", 15, 800, 44100},
        {"HELLO WORLD", 15, 800, 44100},
        {"THE QUICK BROWN FOX 0123456789", 20, 800, 44100},
        {"CQ CQ (TEST) @ $5?", 12, 1000, 44100},
        {"HELLO", 8, 600, 48000},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        char *got = roundtrip(cases[i].text, cases[i].wpm, cases[i].hz, cases[i].rate);
        CHECK(got && !strcmp(got, cases[i].text), "\"%s\" at %.0f WPM -> \"%s\"", cases[i].text, cases[i].wpm, got ? got : "(null)");
        free(got);
    }

    /* the decoder gives the same answer however the audio is cut into blocks */
    mw_enc_cfg_t c; mw_enc_cfg_default(&c);
    int16_t *pcm = NULL; size_t n = 0;
    mw_encode_text("BLOCKS", &c, &pcm, &n, NULL);
    mw_dec_cfg_t d; mw_dec_cfg_default(&d);
    mw_decoder_t *dec = mw_decoder_new(&d);
    CHECK(dec != NULL, "decoder created");
    if (dec) {
        for (size_t i = 0; i < n;) { size_t k = 1 + (i * 7919) % 1000; if (i + k > n) k = n - i; mw_decoder_feed(dec, pcm + i, k); i += k; }
        mw_decoder_finish(dec);
        CHECK(!strcmp(dec->text, "BLOCKS"), "odd block sizes: \"%s\"", dec->text);
        mw_decoder_free(dec);
    }
    CHECK(fabs(mw_detect_tone_hz(pcm, n, 44100) - 800.0) < 15.0, "pitch detection");
    free(pcm);
    TEST_END();
}
