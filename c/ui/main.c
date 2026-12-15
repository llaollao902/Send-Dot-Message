/* main.c -- MorseWave entry point.   [STARTER]
 *
 *   morsewave                           interactive menu
 *   morsewave encode (--text "MSG" | --file FILE.txt) -o OUT.wav [--wpm N] [--tone HZ] [--volume V]
 *   morsewave decode IN.wav [--tone HZ] [--sensitivity 1-9] [-o OUT.txt]
 *   morsewave devices                   list audio devices
 *   morsewave --help | --version
 *
 * The non-interactive commands are the easiest way to test the encoder and decoder
 * long before the menus exist.  Start with `encode`, then `decode`.
 */
#include "ui.h"
#include "settings.h"
#include "audio.h"
#include "encoder.h"
#include "decoder.h"
#include "morse.h"
#include <stdlib.h>
#include <string.h>

static void usage(FILE *out)
{
    fprintf(out,
        "MorseWave %s - Morse code over sound (C + 32-bit x86 assembly)\n\n"
        "  morsewave                        start the interactive menu\n"
        "  morsewave encode (--text \"MSG\" | --file FILE.txt) -o OUT.wav [--wpm N] [--tone HZ] [--volume V]\n"
        "  morsewave decode IN.wav [--tone HZ] [--sensitivity 1-9] [-o OUT.txt]\n"
        "  morsewave devices                list audio devices\n"
        "  morsewave --help | --version\n", MW_VERSION_STRING);
}

/* TODO: parse the options (settings_init first), get the text (--text or
 * mw_load_text_file), mw_encode_text, mw_wav_write, and print a summary:
 * the Morse notation, number of beeps, duration. Return 0 on success, 1 on error. */
static int cmd_encode(int argc, char **argv)
{
    MW_UNUSED(argc); MW_UNUSED(argv);
    fprintf(stderr, "encode: not implemented yet (c/ui/main.c)\n");
    return 1;
}

/* TODO: mw_wav_read, pitch = --tone or mw_detect_tone_hz, mw_decode_samples, print
 * the text (and a summary line to stderr); with -o also write it to a file. */
static int cmd_decode(int argc, char **argv)
{
    MW_UNUSED(argc); MW_UNUSED(argv);
    fprintf(stderr, "decode: not implemented yet (c/ui/main.c)\n");
    return 1;
}

int main(int argc, char **argv)
{
    mw_morse_init();           /* build the lookup arrays before anything else uses them */
    if (argc >= 2) {
        if (!strcmp(argv[1], "--help") || !strcmp(argv[1], "-h")) { usage(stdout); return 0; }
        if (!strcmp(argv[1], "--version")) { printf("MorseWave %s\n", MW_VERSION_STRING); return 0; }
        if (!strcmp(argv[1], "encode")) return cmd_encode(argc, argv);
        if (!strcmp(argv[1], "decode")) return cmd_decode(argc, argv);
        if (!strcmp(argv[1], "devices")) { mw_audio_list_devices(stdout); return 0; }
        fprintf(stderr, "Unknown command '%s'.\n\n", argv[1]);
        usage(stderr);
        return 2;
    }
    if (!term_is_interactive()) {
        fprintf(stderr, "Interactive mode requires a terminal. Use --help for commands.\n");
        return 2;
    }
    settings_init();
    term_init();
    ui_main();
    term_shutdown();
    return 0;
}
