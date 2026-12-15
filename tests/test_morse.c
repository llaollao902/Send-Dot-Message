/* Regression tests for Morse lookup and the assembly text encoder. */
#include "test_util.h"
#include "morse.h"

int main(void)
{
    TEST_BEGIN("morse table and text conversion");
    /* Exercise the encoder's internal lookup before explicit initialization. */
    char first[16];
    size_t count = mw_morse_encode_asm("sOs", first, sizeof first, NULL);
    CHECK(count == 11 && !strcmp(first, "... --- ..."), "first-use lookup for sOs");
    CHECK(mw_morse_init() == 54, "reinitialization preserves the table");

    CHECK(mw_morse_count() == 54, "the table has 54 entries (got %d)", mw_morse_count());
    CHECK(mw_morse_pattern('S') && !strcmp(mw_morse_pattern('S'), "..."), "S is ...");
    CHECK(mw_morse_pattern('a') && !strcmp(mw_morse_pattern('a'), ".-"), "lower case works");
    CHECK(mw_morse_pattern('(') && !strcmp(mw_morse_pattern('('), "-.--."), "( is -.--.");
    CHECK(mw_morse_pattern('#') == NULL, "# has no code");
    CHECK(mw_morse_pattern(-1) == NULL && mw_morse_pattern(300) == NULL, "out of range");
    CHECK(mw_morse_char("--.-", 4) == 'Q', "--.- is Q");
    CHECK(mw_morse_char("........", 8) == 0, "8 dots is no character");
    CHECK(mw_morse_supported('A') && mw_morse_supported(' ') && !mw_morse_supported('#'), "supported");

    char buf[100]; size_t skipped = 0; char bad[16];
    mw_morse_encode("SOS HI", buf, sizeof buf, NULL, NULL, 0);
    CHECK(!strcmp(buf, "... --- ... / .... .."), "SOS HI -> \"%s\"", buf);
    mw_morse_encode("  a   b ", buf, sizeof buf, NULL, NULL, 0);
    CHECK(!strcmp(buf, ".- / -..."), "white space only separates: \"%s\"", buf);
    mw_morse_encode("A#B%C", buf, sizeof buf, &skipped, bad, sizeof bad);
    CHECK(!strcmp(buf, ".- -... -.-.") && skipped == 2 && !strcmp(bad, "#%"), "unknown characters: \"%s\" skipped %zu bad \"%s\"", buf, skipped, bad);
    char tiny[9] = { [8] = 'X' };
    size_t n = mw_morse_encode("HELLO", tiny, 8, NULL, NULL, 0);
    CHECK(n == 6 && !strcmp(tiny, ".... .") && tiny[8] == 'X',
          "small buffer stops before the next letter and preserves the guard byte");
    TEST_END();
}
