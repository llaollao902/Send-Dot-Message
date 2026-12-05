/* test_morse.c -- the table and text -> notation.  [STARTER]
 * Fails until morse_table.asm, text.asm and morse.c are written. */
#include "test_util.h"
#include "morse.h"

int main(void)
{
    TEST_BEGIN("morse table and text conversion");
    mw_morse_init();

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
    char tiny[8];
    size_t n = mw_morse_encode("HELLO", tiny, sizeof tiny, NULL, NULL, 0);
    CHECK(n < sizeof tiny && strlen(tiny) == n, "a small buffer is never overrun");
    TEST_END();
}
