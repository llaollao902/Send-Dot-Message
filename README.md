# Send Dot Message 
[![CI-workflow-check](https://github.com/llaollao902/Send-Dot-Message/actions/workflows/ci.yml/badge.svg)](https://github.com/llaollao902/Send-Dot-Message/actions/workflows/ci.yml)

Morse code over sound between two laptops, no network. **C + 32-bit x86 assembly (NASM).**
See the [technical rehearsal guide](docs/TECH_RUN.md) for a step-by-step test on one or two laptops.

The **starter version** includes the project structure, headers, and build setup.
The **stubs** include comments that explain what to implement.

    ./run           builds if needed and starts the program (same as: make, then ./morsewave)
    make            builds ./morsewave   (works now; the stubs do nothing yet)
    make check      builds and runs a startup smoke test
    make clean

- **Linux (Debian/Ubuntu on x86-64)** — Install the 32-bit GCC libraries with
  `sudo apt install build-essential gcc-multilib nasm pkg-config`. Run `make` to build `morsewave`.
- **Windows** — In the MSYS2 **MINGW32** shell, install the tools with
  `pacman -S --needed mingw-w64-i686-gcc nasm make`. Run `make` to build `morsewave.exe`.
- **Cross-build Windows from Linux** — With the i686 MinGW compiler installed, run
  `make CC=i686-w64-mingw32-gcc`. The Linux and Windows executables can coexist in the checkout.

PortAudio is optional. Microphone and speaker support requires the 32-bit PortAudio development
library and its pkg-config metadata. In MSYS2 MINGW32, install
`mingw-w64-i686-portaudio` and `mingw-w64-i686-pkgconf`. On Linux, set `PKG_CONFIG_LIBDIR`
to the 32-bit pkg-config directories if necessary. Run `make clean` before rebuilding after
changing the audio dependencies.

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
    docs/       MORSE.md (signal + decoder algorithm)  ASSEMBLY.md (syllabus topic -> routine)
    samples/    message.txt

Open any stub file: its top comment explains the job, the algorithm and hints; each `TODO` marks what to write.
`docs/ASSEMBLY.md` maps each routine to the syllabus topic it practises.

## Suggested order

| Step | Write | Syllabus topic |
|---|---|---|
| 1 | `morse_table.asm`: the table, `mw_pack_pattern`, `mw_unpack_pattern`, `mw_format_binary/hex` | number systems, arrays, bit operations |
| 2 | `mw_morse_init`, `mw_morse_pattern`, `mw_morse_char`, `mw_pack_pattern_rec` | indirect addressing, stack, recursion |
| 3 | `bits.asm`, `letters.asm` | shifts, boolean operations, flags |
| 4 | `wavhdr.asm` | big/little endian |
| 5 | `text.asm`, `timeline.asm` (+ `morse.c`) | control structures, strings, multi-module, calling C |
| 6 | `synth.asm`, `detect.asm` | fixed point, SSE2 floating point |
| 7 | `wav.c`, `encoder.c`, the `encode` command in `main.c` | interfacing asm with C |
| 8 | `decoder.c` (read `docs/MORSE.md`), the `decode` command | everything together |
| 9 | `terminal.c`, `settings.c`, `ui*.c`, the menu | user interface |
| 10 | `audio_output.c`, `audio_input.c` with PortAudio | real microphone and speaker |

Steps 1 to 8 need no audio hardware. After implementing the encoder and decoder, try
`./morsewave encode --text "SOS" -o sos.wav` followed by `./morsewave decode sos.wav`.
Run `./morsewave` to try the menu and use two laptops to try the microphone and speaker together.

## Rules of the assembly

* Read `asm/common/mw_abi.inc` first. Both Linux and MinGW Windows use 32-bit `cdecl`.
  Use `MW_FUNCTION` for exported routines. With `MW_ENTER`, the first argument is at `[ebp+8]`.
  Pair the frame setup with `MW_LEAVE`.
* A routine may clobber `EAX ECX EDX` and must preserve `EBX EBP ESI EDI`. Return 64-bit
  results in `EDX:EAX`.
* Cross-module assembly calls use the same stack convention. Use `MW_SYMBOL(name)` for
  references to exported routines.
* `include/asm_interface.h` is the C view of every routine: change a routine there and in the `.asm` together.

## Subsystems

| Member | Subsystem | Features | Files they own |
|---|---|---|---|
| **[Member 1]** | Morse Core | Morse code table, iterative and recursive pattern numbers, binary/hexadecimal output, Morse chart screen | `asm/common/morse_table.asm`, `c/common/morse.c`, `c/ui/ui_chart.c` |
| **[Member 2]** | Encoder | Text-to-Morse conversion, beep and silence generation, audio sample synthesis | `asm/encoder/text.asm`, `asm/encoder/timeline.asm`, `asm/encoder/synth.asm`, `c/encoder/encoder.c` |
| **[Member 3]** | Decoder | Audio beep detection, timing analysis, Morse letter decoding | `asm/decoder/detect.asm`, `c/decoder/decoder.c` |
| **[Member 4]** | Files and Audio | WAV file handling, endianness, microphone and speaker integration (PortAudio), `encode` and `decode` commands | `asm/encoder/wavhdr.asm`, `c/common/wav.c`, `c/audio/audio_output.c`, `c/audio/audio_input.c`, `c/ui/main.c` |
| **[Member 5]** | UI and Bit Operations | Menus, settings, terminal interface, 64-frame history bits, dot and dash operations, letter handling | `asm/decoder/bits.asm`, `asm/decoder/letters.asm`, `c/ui/terminal.c`, `c/ui/settings.c`, `c/ui/ui.c`, `c/ui/ui_encoder.c`, `c/ui/ui_decoder.c` |

## Third-party code

**PortAudio** only (microphone and speaker). Nothing else is bundled.

License: MIT (see `LICENSE`).
