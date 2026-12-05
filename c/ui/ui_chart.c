/* ui_chart.c -- the "Morse chart" screen.   [STARTER]
 *
 * One row per table entry, in two columns, 14 rows each, paged (N / P keys):
 *       character  pattern  binary code (9 bits)  hex code (3 digits)  decimal
 * Every conversion comes from the assembly routines:
 *   mw_morse_record(i)      the table record (char + pattern)
 *   mw_pack_pattern         pattern -> number
 *   mw_unpack_pattern       number -> pattern (show THIS, as a round-trip check)
 *   mw_format_binary / mw_format_hex
 */
#include "ui.h"
#include "asm_interface.h"

void ui_chart(void)
{
    /* TODO */
}
