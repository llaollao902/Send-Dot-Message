/* test_asm.c -- the assembly routines against known answers.  [STARTER]
 * Work through them in the order of the README roadmap; each CHECK that passes is
 * one routine done.  (Add random tests against a C reference when you are ready.) */
#include "test_util.h"
#include "asm_interface.h"

static void test_numbers(void)
{
    CHECK(mw_pack_pattern(".", 1) == 2 && mw_pack_pattern("-", 1) == 3, "pack . and -");
    CHECK(mw_pack_pattern("-.-.", 4) == 26, "pack -.-. = 26");
    CHECK(mw_pack_pattern("--------", 8) == 511, "pack 8 dashes = 511");
    CHECK(mw_pack_pattern("", 0) == 0 && mw_pack_pattern(".x", 2) == 0 && mw_pack_pattern(".........", 9) == 0, "pack rejects bad input");
    CHECK(mw_pack_pattern_rec("-.-.", 4) == 26 && mw_pack_pattern_rec(".x", 2) == 0, "recursive packer agrees");
    char o[16];
    CHECK(mw_unpack_pattern(26, o) == 4 && !strcmp(o, "-.-."), "unpack 26 -> -.-.");
    CHECK(mw_unpack_pattern(1, o) == 0 && mw_unpack_pattern(512, o) == 0, "unpack rejects 1 and 512");
    char b[40], h[16];
    CHECK(mw_format_binary(5, 9, b) == 9 && !strcmp(b, "000000101"), "binary of 5 in 9 digits");
    CHECK(mw_format_hex(0x1AF, 3, h) == 3 && !strcmp(h, "1AF"), "hex 1AF");
    CHECK(mw_format_hex(0xBEEF, 8, h) == 8 && !strcmp(h, "0000BEEF"), "hex is padded");
}

static void test_strings(void)
{
    char a[200]; size_t sk = 99;
    CHECK(mw_morse_encode_asm("SOS HI", a, sizeof a, &sk) == 21 && !strcmp(a, "... --- ... / .... ..") && sk == 0, "text -> notation");
    mw_morse_encode_asm("A#B", a, sizeof a, &sk);
    CHECK(!strcmp(a, ".- -...") && sk == 1, "unknown characters are counted");
    CHECK(mw_morse_encode_asm("SOS", a, 0, NULL) == 0, "cap 0 writes nothing");

    mw_run_t runs[64]; size_t beeps = 99;
    size_t n = mw_notation_to_runs(".- / -", runs, &beeps);
    CHECK(n == 5 && beeps == 3, "runs: 5 records, 3 beeps (got %zu, %zu)", n, beeps);
    CHECK(n == 5 && runs[0].tone == 1 && runs[0].units == 1 && runs[1].tone == 0 && runs[1].units == 1 && runs[3].units == 7, "dot, 1-unit gap, ..., 7-unit word gap");
    CHECK(mw_runs_total_units(runs, n) == 1 + 1 + 3 + 7 + 3, "total units");
    CHECK(mw_notation_to_runs("  / ", runs, &beeps) == 0 && beeps == 0, "only separators: nothing");

    uint32_t f[] = {1, 2, 3, 4};
    char p[8];
    CHECK(mw_beeps_to_pattern(f, 4, 3, p) == 4 && !strcmp(p, "..--"), "beeps -> dots and dashes");
}

static void test_endian(void)
{
    uint8_t h[44];
    CHECK(mw_wav_header(h, 1000, 44100) == 44, "header is 44 bytes");
    CHECK(!memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVEfmt ", 8) && !memcmp(h + 36, "data", 4), "header text fields");
    CHECK(mw_load_le32(h + 4) == 2036 && mw_load_le32(h + 24) == 44100 && mw_load_le32(h + 28) == 88200 && mw_load_le32(h + 40) == 2000, "header numbers");
    const uint8_t b[4] = {0x11, 0x22, 0x33, 0x44};
    CHECK(mw_load_le16(b) == 0x2211 && mw_load_le32(b) == 0x44332211u, "little endian loads");
    CHECK(mw_load_be32(b) == 0x11223344u && mw_bswap32(0x11223344u) == 0x44332211u, "big endian load, bswap");
    uint8_t o[4]; mw_store_be32(o, 0xA1B2C3D4u);
    CHECK(o[0] == 0xA1 && o[3] == 0xD4, "store_be32");
    CHECK(mw_endian_probe() == 4, "x86 is little endian");
}

static void test_bits(void)
{
    CHECK(mw_bits_push(1, 0) == 2 && mw_bits_push(3, 1) == 7 && mw_bits_push(0x8000000000000000ull, 1) == 1, "push");
    CHECK(mw_bits_run_length(0) == 64 && mw_bits_run_length(~0ull) == 64, "all equal -> 64");
    CHECK(mw_bits_run_length(6) == 1 && mw_bits_run_length(7) == 3 && mw_bits_run_length(8) == 3 && mw_bits_run_length(24) == 3, "run lengths");
    CHECK(mw_bits_popcount(0) == 0 && mw_bits_popcount(~0ull) == 64 && mw_bits_popcount(0xF0F0) == 8, "popcount");
}

static void test_audio_math(void)
{
    static int16_t lut[MW_SINE_LUT_SIZE];
    for (int i = 0; i < MW_SINE_LUT_SIZE; i++) lut[i] = (int16_t)lrint(32767.0 * sin(2 * M_PI * i / MW_SINE_LUT_SIZE));
    mw_osc_t o = { 0, (uint32_t)llround(800.0 * 4294967296.0 / 44100.0), 20000, 0, lut };
    int16_t out[4410];
    CHECK(mw_synth_tone(out, 4410, &o) == 4410, "synth returns n");
    double c = 2 * cos(2 * M_PI * 800 / 44100.0), p = 0;
    mw_goertzel_power(out, 4410, &c, &p);
    CHECK(fabs(2 * sqrt(p) / 4410 - 20000) < 200, "the tone has the requested amplitude at 800 Hz");
    int16_t s[100];
    for (int i = 0; i < 100; i++) s[i] = 10000;
    mw_apply_fade(s, 100, 20);
    CHECK(s[0] == 0 && s[10] > 4000 && s[10] < 6000 && s[50] == 10000 && s[99] < 1000, "fade in and out");
    uint64_t st[2];
    int16_t x[4] = {3, -4, 0, 2};
    CHECK(mw_signal_stats(x, 4, st) == 4 && st[0] == 29 && st[1] == 4, "sum of squares and peak");
}

int main(void)
{
    TEST_BEGIN("assembly routines");
    mw_morse_init();
    test_numbers();
    test_strings();
    test_endian();
    test_bits();
    test_audio_math();
    TEST_END();
}
