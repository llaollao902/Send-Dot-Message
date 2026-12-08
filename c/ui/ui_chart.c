/* ui_chart.c -- the "Morse chart" screen.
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
#include "morse.h"
#include <inttypes.h>
#include <string.h>

enum {
    CHART_HEADING_ROW = 7,
    CHART_ROWS_PER_COLUMN = 14,
    CHART_ENTRY_WIDTH = 35,
    CHART_COLUMN_GAP = 3,
    CHART_BINARY_DIGITS = 9,
    CHART_HEX_DIGITS = 3
};

static void chart_entry(int index, char row[CHART_ENTRY_WIDTH + 1])
{
    int ch;
    const char *pattern;
    mw_morse_table_entry(index, &ch, &pattern);
    if (!ch) {
        row[0] = '\0';
        return;
    }

    char unpacked[MW_MORSE_MAX_ELEMENTS + 1];
    char binary[CHART_BINARY_DIGITS + 1];
    char hex[CHART_HEX_DIGITS + 1];
    uint32_t code = mw_pack_pattern(pattern, strlen(pattern));
    mw_unpack_pattern(code, unpacked);
    mw_format_binary(code, CHART_BINARY_DIGITS, binary);
    mw_format_hex(code, CHART_HEX_DIGITS, hex);
    snprintf(row, CHART_ENTRY_WIDTH + 1, "%-4c  %-8s  %s  %s  %3" PRIu32,
             ch, unpacked, binary, hex, code);
}

void ui_chart(void)
{
    int width, height;
    term_get_size(&width, &height);
    int rows = height - CHART_HEADING_ROW - 1;
    if (rows < 1) {
        ui_message("Morse chart", "Make the terminal taller to display the chart.");
        return;
    }
    if (rows > CHART_ROWS_PER_COLUMN) rows = CHART_ROWS_PER_COLUMN;
    int columns = width >= 2 * CHART_ENTRY_WIDTH + CHART_COLUMN_GAP ? 2 : 1;
    int entries_per_page = rows * columns;
    int pages = (mw_morse_table_size() + entries_per_page - 1) / entries_per_page;
    int page = 0;
    char heading[CHART_ENTRY_WIDTH + 1];
    snprintf(heading, sizeof heading, "%-4s  %-8s  %-9s  %-3s  %3s",
             "Char", "Pattern", "Binary", "Hex", "Dec");

    for (;;) {
        ui_clear();
        ui_header("Morse chart");
        ui_line(6, "Page %d of %d", page + 1, pages);
        if (columns == 2)
            ui_line(CHART_HEADING_ROW, "%s   %s", heading, heading);
        else
            ui_line(CHART_HEADING_ROW, "%s", heading);

        int first = page * entries_per_page;
        for (int i = 0; i < rows; ++i) {
            char left[CHART_ENTRY_WIDTH + 1], right[CHART_ENTRY_WIDTH + 1];
            chart_entry(first + i, left);
            if (columns == 2) {
                chart_entry(first + rows + i, right);
                ui_line(CHART_HEADING_ROW + 1 + i, "%-*s%*s%s",
                        CHART_ENTRY_WIDTH, left, CHART_COLUMN_GAP, "", right);
            } else {
                ui_line(CHART_HEADING_ROW + 1 + i, "%s", left);
            }
        }
        ui_footer("N Next   P Previous   Esc Back");
        term_flush();

        int key;
        do {
            key = ui_wait_key();
            if (key < 0 || key == 27) return;
            if ((key == 'n' || key == 'N') && page + 1 < pages) {
                ++page;
                break;
            }
            if ((key == 'p' || key == 'P') && page > 0) {
                --page;
                break;
            }
        } while (1);
    }
}
