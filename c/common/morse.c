/* morse.c -- thin C layer over the assembly Morse module.
 *
 * The table and the lookups (mw_morse_pattern, mw_morse_char) are assembly
 * (asm/common/morse_table.asm); the text -> notation conversion is assembly too
 * (asm/encoder/text.asm).  C only adds convenience on top. */
#include "morse.h"
#include <string.h>

int mw_morse_supported(int ch)
{
    return ch == ' ' || ch == '\n' || ch == '\r' || ch == '\t'
        || mw_morse_pattern(ch) != NULL;
}

size_t mw_morse_encode(const char *text, char *out, size_t cap,
                       size_t *skipped, char *bad, size_t badcap)
{
    if (!bad || badcap == 0) return mw_morse_encode_asm(text, out, cap, skipped);

    size_t skipped_count = 0;
    size_t written = mw_morse_encode_asm(text, out, cap, &skipped_count);
    if (skipped) *skipped = skipped_count;

    /* Follow the encoder's count so a full output buffer also limits this scan. */
    size_t remaining = cap ? skipped_count : 0;
    size_t count = 0;
    size_t limit = badcap - 1 < 12 ? badcap - 1 : 12;
    bad[0] = '\0';
    for (const unsigned char *p = (const unsigned char *)text; remaining && count < limit && *p; ++p) {
        if (mw_morse_supported(*p)) continue;
        --remaining;
        if (*p >= 33 && *p <= 126 && !strchr(bad, *p)) {
            bad[count++] = (char)*p;
            bad[count] = '\0';
        }
    }
    return written;
}

int mw_morse_table_size(void) { return mw_morse_count(); }

void mw_morse_table_entry(int index, int *ch, const char **pattern)
{
    const char *record = mw_morse_record((size_t)index);
    *ch = record ? (unsigned char)record[0] : 0;
    *pattern = record ? record + 1 : "";
}
