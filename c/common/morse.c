/* morse.c -- thin C layer over the assembly Morse module.   [STARTER]
 *
 * The table and the lookups (mw_morse_pattern, mw_morse_char) are assembly
 * (asm/common/morse_table.asm); the text -> notation conversion is assembly too
 * (asm/encoder/text.asm).  C only adds convenience on top. */
#include "morse.h"
#include <string.h>

/* TODO: return 1 for ' ', '\n', '\r', '\t' and for any character that
 * mw_morse_pattern() knows, else 0. */
int mw_morse_supported(int ch)
{
    MW_UNUSED(ch);
    return 0;
}

/* TODO: call mw_morse_encode_asm() for the notation.  Then, if `bad` is not NULL,
 * collect up to 12 DIFFERENT printable characters (33..126) of `text` that have
 * no pattern into `bad` (NUL-terminated, at most badcap-1 characters).
 * Return what mw_morse_encode_asm returned. */
size_t mw_morse_encode(const char *text, char *out, size_t cap,
                       size_t *skipped, char *bad, size_t badcap)
{
    MW_UNUSED(text); MW_UNUSED(out); MW_UNUSED(cap);
    MW_UNUSED(skipped); MW_UNUSED(bad); MW_UNUSED(badcap);
    return 0;
}

/* TODO: wrapper over mw_morse_count() */
int mw_morse_table_size(void) { return 0; }

/* TODO: wrapper over mw_morse_record(): record[0] is the character,
 * record+1 is the pattern string. */
void mw_morse_table_entry(int index, int *ch, const char **pattern)
{
    MW_UNUSED(index);
    *ch = 0;
    *pattern = "";
}
