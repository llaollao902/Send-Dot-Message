/* ui_chart.c -- the "Morse chart" screen.
 *
 * Up to 14 rows per column, with one or two columns depending on terminal size:
 *       character  pattern  binary code (9 bits)  hex code (3 digits)  decimal
 * The C wrapper reads the table entry. Assembly handles every conversion:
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
    CHART_HEX_DIGITS = 3,
    CHART_POLL_MS = 30,
    CHART_ESCAPE = 27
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

static void chart_draw(int rows, int columns, int page, int pages)
{
    char heading[CHART_ENTRY_WIDTH + 1];
    snprintf(heading, sizeof heading, "%-4s  %-8s  %-9s  %-3s  %3s",
             "Char", "Pattern", "Binary", "Hex", "Dec");

    ui_header("Morse chart");
    ui_line(6, "Page %d of %d", page + 1, pages);
    if (columns == 2)
        ui_line(CHART_HEADING_ROW, "%s   %s", heading, heading);
    else
        ui_line(CHART_HEADING_ROW, "%s", heading);

    int first = page * rows * columns;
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
}

static int chart_sequence_byte(void)
{
    int key = term_poll_key();
    if (key >= 0) return key;
    term_wait_ms(CHART_POLL_MS);
    return term_poll_key();
}

static int chart_poll_key(void)
{
    int key = term_poll_key();
#ifdef _WIN32
    /* _getch uses either prefix for native function and navigation keys. */
    if (key == 0 || key == 224) {
        chart_sequence_byte();
        return -1;
    }
#endif
    if (key != CHART_ESCAPE) return key;

    int prefix = chart_sequence_byte();
    if (prefix < 0) return CHART_ESCAPE;
    if (prefix != '[' && prefix != 'O') return -1;

    key = chart_sequence_byte();
    /* Linux console function keys can start with ESC [ [. */
    if (prefix == '[' && key == '[') key = chart_sequence_byte();
    while (key >= 0x20 && key <= 0x3f) key = chart_sequence_byte();
    return -1;
}

void ui_chart(void)
{
    int size = mw_morse_table_size();
    int first_entry = 0;
    int previous_width = -1, previous_height = -1;
    int redraw = 1;

    for (;;) {
        int width, height;
        term_get_size(&width, &height);
        int rows = height - CHART_HEADING_ROW - 1;
        if (rows > CHART_ROWS_PER_COLUMN) rows = CHART_ROWS_PER_COLUMN;
        int columns = width >= 2 * CHART_ENTRY_WIDTH + CHART_COLUMN_GAP ? 2 : 1;
        int fits = rows > 0 && width >= CHART_ENTRY_WIDTH;
        int page_size = fits ? rows * columns : 1;
        int page = first_entry / page_size;
        int pages = (size + page_size - 1) / page_size;

        if (redraw || width != previous_width || height != previous_height) {
            ui_clear();
            if (fits) {
                chart_draw(rows, columns, page, pages);
            } else if (width > 0 && height > 0) {
                ui_line(1, "%.*s", width, "Resize terminal or press Esc");
            }
            term_flush();
            previous_width = width;
            previous_height = height;
            redraw = 0;
        }

        int key = chart_poll_key();
        if (key == CHART_ESCAPE) return;
        if (!fits || key < 0) {
            term_wait_ms(CHART_POLL_MS);
            continue;
        }

        int next_page = page;
        if ((key == 'n' || key == 'N') && page + 1 < pages) ++next_page;
        if ((key == 'p' || key == 'P') && page > 0) --next_page;
        if (next_page != page) {
            first_entry = next_page * page_size;
            redraw = 1;
        }
    }
}
