/* terminal.c -- ANSI screen control and keyboard polling.   [STARTER]
 *
 * Everything the screens need from the terminal (see include/terminal.h):
 *   * alternate screen on/off:   "\x1b[?1049h" / "\x1b[?1049l", hide cursor "\x1b[?25l"
 *   * move cursor / clear:       "\x1b[%d;1H", "\x1b[2K"
 *   * non-blocking single keys:
 *       Linux:   termios (turn off ICANON and ECHO, VMIN = 0, VTIME = 0), read()
 *       Windows: enable ANSI with SetConsoleMode(ENABLE_VIRTUAL_TERMINAL_PROCESSING),
 *                _kbhit() / _getch()   (from <conio.h>)
 *   * a cache of the text of each screen line so only changed lines are rewritten
 *     (the screen does not flicker)
 *
 * You can start with plain printf/getchar and improve later; the screens only use
 * the functions declared in terminal.h.
 */
#include "terminal.h"
#include <string.h>

void term_init(void) { /* TODO */ }
void term_shutdown(void) { /* TODO: undo everything term_init did */ }
int  term_is_interactive(void) { 
    // is input and output a terminal? 
    return MW_ISATTY(0) && MW_ISATTY(1);
 }          
void term_get_size(int *cols, int *rows) { *cols = 80; *rows = 24; }   /* TODO */
int  term_poll_key(void) { return -1; }               /* TODO: -1 if no key is waiting */
void term_wait_ms(unsigned ms) { MW_UNUSED(ms); }     /* TODO: wait for a key or the time */

void term_put_line(int row, const char *text) { MW_UNUSED(row); MW_UNUSED(text); }   /* TODO */
void term_clear_below(int first_row) { MW_UNUSED(first_row); }                       /* TODO */
void term_invalidate(void) { /* TODO */ }
void term_flush(void) { fflush(stdout); }

int term_read_line(int row, const char *prompt, char *buf, size_t cap)
{
    MW_UNUSED(row); MW_UNUSED(prompt);
    if (cap) buf[0] = '\0';
    return 0;                                         /* TODO: 1 if a line was read */
}

void term_progress_bar(char *dst, size_t cap, double fraction, int width)
{
    MW_UNUSED(fraction); MW_UNUSED(width);
    if (cap) dst[0] = '\0';                           /* TODO: "[#####-----]" */
}
