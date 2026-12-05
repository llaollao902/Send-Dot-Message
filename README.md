# MorseWave -- starter

Morse code over sound between two laptops, no network. **C + x86-64 assembly (NASM).**
This is the **starter version**: the structure, the headers, the build and the tests are done;
every function is a **stub with comments** that say what to write. It builds from the first minute
and `make check` shows what is still missing.

    ./run           builds if needed and starts the program (same as: make, then ./morsewave)
    make            builds ./morsewave   (works now; the stubs do nothing yet)
    make check      runs the tests       (they FAIL until you implement things)
    make clean

You need `gcc`, `make`, `nasm`; PortAudio is optional until the audio step.
Windows: MSYS2 **MINGW64** shell, `pacman -S --needed mingw-w64-x86_64-gcc mingw-w64-x86_64-nasm make mingw-w64-x86_64-portaudio mingw-w64-x86_64-pkgconf winpty`
(project path without spaces). Linux: `sudo apt install build-essential nasm portaudio19-dev pkg-config`.

## What the finished program does

* **Encoder**: a text file or typed text becomes Morse beeps: a `.wav` file, the speaker, or both.
* **Decoder**: listens through the microphone, or decodes a `.wav` file without playing any sound.
* Letters, digits, punctuation, symbols and parentheses. A main menu chooses Encoder or Decoder.
* Timing: unit = 1.2 / WPM seconds; dot 1 unit, dash 3; gaps 1 / 3 / 7 units (in a letter / between letters / between words).

## Where things go

    Makefile  run  README.md  LICENSE
    asm/        assembly (NASM)        <- the main work of the course
      common/   mw_abi.inc (DONE)  morse_table.asm
      encoder/  synth.asm  text.asm  timeline.asm  wavhdr.asm
      decoder/  detect.asm  letters.asm  bits.asm
    c/          C
      common/   common.c (DONE)  morse.c  wav.c
      encoder/  encoder.c
      decoder/  decoder.c
      audio/    audio_output.c  audio_input.c
      ui/       main.c  ui.c  ui_encoder.c  ui_decoder.c  ui_chart.c  settings.c  terminal.c
    include/    headers = the contract between the parts (DONE, read them first)
    tests/      test_morse.c  test_asm.c  test_encoder.c  test_decoder.c  test_util.h
    docs/       MORSE.md (signal + decoder algorithm)  ASSEMBLY.md (syllabus topic -> routine)
    samples/    message.txt

Open any stub file: its top comment explains the job, the algorithm and hints; each `TODO` marks what to write.
`docs/ASSEMBLY.md` maps each routine to the syllabus topic it practises.

## Suggested order (each step has a test that turns green)

| Step | Write | Syllabus topic | Check with |
|---|---|---|---|
| 1 | `morse_table.asm`: the table, `mw_pack_pattern`, `mw_unpack_pattern`, `mw_format_binary/hex` | number systems, arrays, bit operations | `make check` (test_asm) |
| 2 | `mw_morse_init`, `mw_morse_pattern`, `mw_morse_char`, `mw_pack_pattern_rec` | indirect addressing, stack, recursion | test_asm, test_morse |
| 3 | `bits.asm`, `letters.asm` | shifts, boolean operations, flags | test_asm |
| 4 | `wavhdr.asm` | big/little endian | test_asm |
| 5 | `text.asm`, `timeline.asm` (+ `morse.c`) | control structures, strings, multi-module, calling C | test_asm, test_morse |
| 6 | `synth.asm`, `detect.asm` | fixed point, SSE2 floating point | test_asm |
| 7 | `wav.c`, `encoder.c`, the `encode` command in `main.c` | interfacing asm with C | test_encoder; `./morsewave encode --text "SOS" -o sos.wav` |
| 8 | `decoder.c` (read `docs/MORSE.md`), the `decode` command | everything together | test_decoder; `./morsewave decode sos.wav` |
| 9 | `terminal.c`, `settings.c`, `ui*.c`, the menu | user interface | run `./morsewave` |
| 10 | `audio_output.c`, `audio_input.c` with PortAudio | real microphone and speaker | two laptops |

Steps 1 to 8 need no audio hardware. Add your own tests as you go (noise, other speeds, odd block sizes);
the tests here are the minimum.

## Rules of the assembly

* Read `asm/common/mw_abi.inc` first. One source supports Linux (System V) and Windows (Microsoft x64):
  start every exported routine with `MW_ENTER` and end it with `MW_LEAVE`; the arguments are then in
  `RDI, RSI, RDX, RCX` on both.
* A routine may clobber `RAX RCX RDX RSI RDI R8-R11 XMM0-XMM5`; it must preserve `RBX RBP R12-R15 XMM6-XMM15`.
* Routines that call each other inside assembly use internal entry points named `*_i`.
* `include/asm_interface.h` is the C view of every routine: change a routine there and in the `.asm` together.

## Third-party code

**PortAudio** only (microphone and speaker). Nothing else is bundled.

License: MIT (see `LICENSE`).
