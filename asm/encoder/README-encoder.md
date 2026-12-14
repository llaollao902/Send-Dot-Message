# Encoder Pipeline: How the Member 2 Files Work Together

This document explains how `text.asm`, `timeline.asm`, `synth.asm` and `encoder.c`
turn a text message into Morse audio samples.

| File | Role | Language |
|---|---|---|
| `asm/encoder/text.asm` | text → Morse **notation** (`"... --- ..."`) | NASM |
| `asm/encoder/timeline.asm` | notation → list of **runs** (beep or silence, length in units) | NASM |
| `asm/encoder/synth.asm` | runs → **sound**: sine generation and fade in/out | NASM |
| `c/encoder/encoder.c` | the **conductor**: validates, allocates, calls the three routines in order | C |

---

## 1. The big picture

```mermaid
flowchart LR
    T["Text<br/>'ET'"] -->|"mw_morse_encode_asm<br/>text.asm"| N["Notation<br/>'. -'"]
    N -->|"mw_notation_to_runs<br/>timeline.asm"| R["Runs<br/>beep 1, silence 3, beep 3"]
    R -->|"mw_synth_tone + mw_apply_fade<br/>synth.asm"| S["int16 samples<br/>PCM audio"]
    C["encoder.c"] -.->|"calls each step,<br/>owns all buffers"| T
```

Each stage only knows about the data format on its left and right.
`encoder.c` is the only place that knows the whole chain.

---

## 2. Who calls whom

```mermaid
sequenceDiagram
    participant UI as Caller (main.c / ui_encoder.c)
    participant ENC as encoder.c
    participant MC as morse.c
    participant TXT as text.asm
    participant TBL as morse_table.asm
    participant TL as timeline.asm
    participant SYN as synth.asm

    UI->>ENC: mw_encode_text(text, cfg, &samples, &n, &report)
    ENC->>MC: mw_morse_encode(text, notation, cap, &skipped, bad, badcap)
    MC->>TXT: mw_morse_encode_asm(text, out, cap, &skipped)
    loop every character
        TXT->>TBL: mw_morse_pattern_i(char)
        TBL-->>TXT: pattern string or 0
    end
    TXT-->>MC: notation length
    MC-->>ENC: notation
    ENC->>ENC: mw_render_notation(notation, cfg, ...)
    ENC->>TL: mw_notation_to_runs(notation, runs, &beeps)
    TL-->>ENC: number of runs
    ENC->>TL: mw_runs_total_units(runs, nruns)
    TL-->>ENC: total units
    loop every beep run
        ENC->>SYN: mw_synth_tone(pcm + pos, count, &osc)
        ENC->>SYN: mw_apply_fade(pcm + pos, count, ramp)
    end
    ENC-->>UI: samples, n, report
```

`mw_render_notation` can also be called directly with a notation string,
which skips the `text.asm` step. This is handy for testing the timing and the
synthesis without needing the Morse table.

---

## 3. Stage by stage

### 3.1 `text.asm`: text to notation

`mw_morse_encode_asm(text, out, cap, &skipped)`

Walks the text one character at a time and writes the pattern of each letter
into `out`.

* **Separators:** one space between letters, `" / "` between words.
* **White space** (space, tab, LF, CR) never produces output by itself. It only
  sets a "word gap pending" flag, and only after a letter has been written.
  Leading and trailing white space therefore produce nothing.
* **Unknown characters** are counted in `*skipped` and left out.
* **Capacity:** the output never exceeds `cap - 1` characters plus the NUL.
  When the next piece would not fit, the loop stops (`break`).

Two boolean flags share one register (`R15D`):

```mermaid
flowchart LR
    subgraph R15D["R15D flags"]
        direction LR
        B1["bit 1<br/>FLAG_GAP<br/>white space seen since last letter"]
        B0["bit 0<br/>FLAG_LETTER<br/>a letter was already written"]
    end
```

The separator length is picked from these two bits:

| FLAG_LETTER | FLAG_GAP | separator |
|---|---|---|
| 0 | any | none (first letter) |
| 1 | 0 | `" "` (1 char) |
| 1 | 1 | `" / "` (3 chars) |

Writing a letter does `mov r15d, FLAG_LETTER`, which sets `LETTER` and clears
`GAP` in one instruction.

Because the loop calls `mw_morse_pattern_i`, all its variables live in
callee-saved registers (`RBX RBP R12 to R15`) and the `skipped` pointer is kept
on the stack.

### 3.2 `timeline.asm`: notation to runs

`mw_notation_to_runs(notation, runs, &beeps)`

Reads the notation symbol by symbol and writes 8-byte records:

```
struct mw_run { uint32 tone;    // 1 = beep, 0 = silence
                uint32 units; } // length in Morse units
```

| Symbol | Action |
|---|---|
| `.` | beep of 1 unit |
| `-` | beep of 3 units |
| `' '` | the **next** silence becomes 3 units (never shrinks a 7) |
| `'/'` | the **next** silence becomes 7 units |

A silence record is written only **when another beep follows**, so there is no
leading or trailing silence. After every beep the pending gap goes back to 1 unit.

```mermaid
stateDiagram-v2
    [*] --> InLetter: gap = 1
    InLetter --> InLetter: "." or "-" writes silence if a beep exists, then the beep
    InLetter --> LetterGap: " "
    LetterGap --> InLetter: "." or "-" silence is 3 units
    LetterGap --> WordGap: "/"
    InLetter --> WordGap: "/"
    WordGap --> InLetter: "." or "-" silence is 7 units
    WordGap --> WordGap: " " does not shrink the gap
```

`mw_runs_total_units(runs, n)` sums the `units` fields, using
`[rdi + rcx*8 + 4]` (base + scaled index + displacement).

### 3.3 `synth.asm`: runs to sound

**`mw_synth_tone(out, n, osc)`** is a direct digital synthesizer:

```
index  = phase >> 20                       ; top 12 bits of the 32-bit phase
sample = (lut[index] * amplitude) >> 15    ; Q15 fixed point, signed
phase += phase_inc                         ; wraps by itself = one sine cycle
```

```mermaid
flowchart LR
    P["phase accumulator<br/>32 bits"] -->|"shr 20"| I["index 0..4095"]
    I --> L["sine table<br/>4096 x Q15"]
    L -->|"imul amplitude, sar 15"| O["int16 sample"]
    P -->|"add phase_inc each sample"| P
```

`phase_inc = round(tone_hz * 2^32 / rate)` is computed in `encoder.c`.
The final phase is stored back into the struct, so a call can continue where
the last one stopped.

**`mw_apply_fade(buf, n, ramp)`** removes the click at the start and end of a
beep. The gain is Q16 fixed point: `gain(j) = j * (65536 / ramp)`.
The same gain is applied to `buf[j]` (fade-in) and `buf[n-1-j]` (fade-out).
The first and last samples become exactly 0, and if `2*ramp > n` the ramp is
cut to `n/2`.

### 3.4 `encoder.c`: the conductor

`mw_render_notation` does the work in six steps:

```mermaid
flowchart TD
    A["1. validate arguments and cfg"] --> B["2. malloc runs<br/>2*strlen+2 records<br/>mw_notation_to_runs"]
    B -->|"no beeps"| E1["return MW_ERR_EMPTY"]
    B --> C["3. unit = round of 1.2/wpm * rate<br/>total = lead + units*unit + tail"]
    C -->|"over 1200 s"| E2["return MW_ERR_TOO_LARGE"]
    C --> D["4. calloc pcm all zeros<br/>set up mw_osc_t"]
    D --> F["5. walk the runs"]
    F --> G["6. return samples and n"]
```

The walk in step 5:

```mermaid
flowchart TD
    S["pos = lead samples"] --> L{"next run?"}
    L -->|"no"| Done["done"]
    L -->|"yes"| K{"tone == 1?"}
    K -->|"beep"| Y["osc.phase = 0<br/>mw_synth_tone<br/>mw_apply_fade"]
    K -->|"silence"| Z["nothing to write,<br/>pcm is already zero"]
    Y --> P["pos += units * unit"]
    Z --> P
    P --> L
```

`mw_encode_text` wraps this: it allocates the notation buffer
(`strlen*8 + 16` bytes), calls `mw_morse_encode`, then `mw_render_notation`, and fills
`mw_enc_report_t`. On success the caller owns `report->notation`; on error
everything is freed.

---

## 4. Worked example: `"ET"` at 15 WPM, 44100 Hz

| Stage | Result |
|---|---|
| text.asm | `E` → `.`, `T` → `-` → notation `". -"` |
| timeline.asm | `{beep,1}`, `{silence,3}`, `{beep,3}` → 3 records, 2 beeps, 7 units |
| unit | 1.2 / 15 = 0.08 s → **3528 samples** |
| lead / tail | 1.0 s → 44100 samples each |
| total | 44100 + 7 × 3528 + 44100 = **112896 samples** (about 2.56 s) |
| ramp | min(5 ms = 221 samples, unit/4 = 882) = **221 samples** |

```mermaid
gantt
    title Sample layout of "ET" (units of 3528 samples)
    dateFormat X
    axisFormat %s
    section Audio
    Lead silence (1 s)  :done, 0, 12
    Dot (1 unit)        :active, 12, 13
    Gap (3 units)       :done, 13, 16
    Dash (3 units)      :active, 16, 19
    Tail silence (1 s)  :done, 19, 31
```

(The gantt uses 1 s ≈ 12.5 units, rounded for readability.)

For `"E T"` (two words) the notation is `". / -"` and the gap becomes 7 units.

---

## 5. Shared conventions

* **Calling convention:** every exported routine starts with `MW_ENTER` and ends
  with `MW_LEAVE`, so arguments are in `RDI, RSI, RDX, RCX` on both Linux and
  Windows. `timeline.asm` and `synth.asm` use only caller-saved registers, so
  they push nothing. `text.asm` pushes six registers because it calls another routine.
* **Struct layouts are ABI:** `mw_run_t` (8 bytes) and `mw_osc_t` (offsets 0, 4,
  8, 16) are checked with `static_assert` in `asm_interface.h`. The `OSC_*`
  offsets in `mw_abi.inc` must match.
* **Buffer sizes:**
  * the runs buffer holds `2 * strlen(notation) + 2` records. This is enough
    because at most one silence is written per beep.
  * the notation buffer holds `strlen(text) * 8 + 16` bytes, and `text.asm`
    stops by itself when `cap` is reached.
* **Errors** (from `morsewave.h`):

| Code | Cause |
|---|---|
| `MW_ERR_PARAM` | NULL argument or invalid config (rate, tone, wpm, volume, lead/tail) |
| `MW_ERR_EMPTY` | nothing in the message can be sent as Morse |
| `MW_ERR_TOO_LARGE` | audio would be longer than 1200 s (20 minutes) |
| `MW_ERR_MEMORY` | `malloc` or `calloc` failed |

---

## 6. Dependencies and testing notes

* `text.asm` needs `mw_morse_pattern_i` from `morse_table.asm` (Member 1).
* `encoder.c` needs `mw_morse_encode` from `morse.c` (Member 1).
* To test without them, call `mw_render_notation(". -", ...)` directly. This
  exercises `timeline.asm`, `synth.asm` and the C glue.

Suggested checks:

1. `mw_notation_to_runs(".- / -")` gives `B1 S1 B3 S7 B3`, 3 beeps, 5 records.
2. `mw_runs_total_units` on that result gives 15.
3. `mw_synth_tone` at 800 Hz gives about 800 zero crossings per second, and the
   returned phase continues smoothly across two calls.
4. After `mw_apply_fade`, the first and last samples are exactly 0, and the
   middle samples are unchanged.
5. `mw_render_notation` returns `MW_ERR_EMPTY` for `""` or `"   "`.