/* Decoder assembly regression tests for the two halves of the frame history. */
#include "asm_interface.h"
#include "test_util.h"

int main(void)
{
    TEST_BEGIN("frame history and Morse letters");
    CHECK(mw_bits_push(UINT64_C(0x80000000), 3) == UINT64_C(0x100000001),
          "bit 31 carries into the high half and only bit 0 is appended");
    CHECK(mw_bits_push(UINT64_C(1) << 63, 2) == 0, "oldest frame is dropped");
    CHECK(mw_bits_run_length(0) == 64 && mw_bits_run_length(UINT64_MAX) == 64,
          "constant history spans both halves");
    for (unsigned i = 1; i < 64; ++i) {
        uint64_t bit = UINT64_C(1) << i;
        CHECK(mw_bits_run_length(bit) == i && mw_bits_run_length(~bit) == i,
              "first differing frame at bit %u", i);
    }
    CHECK(mw_bits_popcount(0) == 0 && mw_bits_popcount(UINT64_MAX) == 64,
          "empty and full histories");
    CHECK(mw_bits_popcount(UINT64_C(0x8000000180000001)) == 4,
          "count both ends of each half");

    const uint32_t frames[] = { 9, 10, 11, UINT32_MAX };
    char out[6] = "xxxxx";
    CHECK(mw_beeps_to_pattern(frames, 4, 10, out) == 4 && !strcmp(out, ".---"),
          "the threshold and larger unsigned values are dashes");
    CHECK(mw_beeps_to_pattern(frames, 0, 10, out) == 0 && out[0] == 0,
          "empty input still writes a terminator");
    TEST_END();
}
