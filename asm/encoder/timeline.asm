; =============================================================================
; timeline.asm  --  Morse notation -> list of beeps and silences        [STARTER]
; =============================================================================
;
; SYLLABUS TOPICS:  arrays (records), strings, control structures (a switch as a
;                   compare chain), numbers
;
; Record (8 bytes, see mw_run_t in include/asm_interface.h):
;       uint32 tone   1 = beep, 0 = silence
;       uint32 units  length in Morse units
;
; mw_notation_to_runs(".- / -", runs, &beeps)
;     dot = beep 1 unit, dash = beep 3 units
;     silence between the beeps of one letter  : 1 unit
;     a ' ' (between letters) makes the NEXT silence 3 units
;     a '/' (between words)   makes the NEXT silence 7 units
;     a silence is written only when a beep follows it (nothing leading/trailing)
;
; C EQUIVALENT
;       gap = 1;
;       for (; *s; s++) switch (*s) {
;           case '.': case '-':
;               if (have_beep) runs[k++] = (run){0, gap};
;               runs[k++] = (run){1, *s == '.' ? 1 : 3};
;               have_beep = 1; beeps++; gap = 1;      break;
;           case ' ': if (gap < 3) gap = 3;           break;
;           case '/': gap = 7;                        break;
;           default:                                  break;
;       }
; =============================================================================

%include "mw_abi.inc"

section .text

MW_GLOBAL mw_notation_to_runs
MW_GLOBAL mw_runs_total_units

; size_t mw_notation_to_runs(const char *notation, mw_run_t *runs, size_t *beeps)
;   Returns the number of records written; *beeps (may be NULL) = number of beeps.
;   `runs` has room for 2 * strlen(notation) records.
;
;   Registers (only caller-saved ones, so nothing needs to be pushed):
;     RDI = notation (read pointer)   RSI = runs (base, kept for indexing)
;     RDX = beeps pointer             R8  = k, the index of the next record
;     R9D = gap (units of the next silence)   R10D = have_beep
;     R11 = number of beeps           EAX = current character   ECX = beep length
mw_notation_to_runs:
    MW_ENTER
    xor     r8d, r8d                    ; k = 0
    mov     r9d, 1                      ; gap = 1
    xor     r10d, r10d                  ; have_beep = 0
    xor     r11d, r11d                  ; beeps = 0

.loop:                                  ; for (; *s; s++)
    movzx   eax, byte [rdi]             ; c = *s
    test    eax, eax
    jz      .end                        ; NUL: end of the notation
    inc     rdi                         ; s++

    cmp     al, '.'                     ; switch (c) as a compare chain
    je      .dot
    cmp     al, '-'
    je      .dash
    cmp     al, ' '
    je      .letter_gap
    cmp     al, '/'
    je      .word_gap
    jmp     .loop                       ; default: ignore the character

.dot:
    mov     ecx, 1                      ; a dot is a beep of 1 unit
    jmp     .beep
.dash:
    mov     ecx, 3                      ; a dash is a beep of 3 units

.beep:
    test    r10d, r10d                  ; if (have_beep) write the silence before this beep
    jz      .write_beep
    mov     dword [rsi + r8*8], 0       ; runs[k].tone  = 0 (silence)
    mov     [rsi + r8*8 + 4], r9d       ; runs[k].units = gap
    inc     r8                          ; k++
.write_beep:
    mov     dword [rsi + r8*8], 1       ; runs[k].tone  = 1 (beep)
    mov     [rsi + r8*8 + 4], ecx       ; runs[k].units = 1 or 3
    inc     r8                          ; k++
    mov     r10d, 1                     ; have_beep = 1
    inc     r11                         ; beeps++
    mov     r9d, 1                      ; gap = 1 (back to the gap inside a letter)
    jmp     .loop

.letter_gap:                            ; ' ': if (gap < 3) gap = 3  (never shrinks a 7)
    cmp     r9d, 3
    jae     .loop
    mov     r9d, 3
    jmp     .loop

.word_gap:                              ; '/': gap = 7
    mov     r9d, 7
    jmp     .loop

.end:
    test    rdx, rdx                    ; *beeps is optional
    jz      .return
    mov     [rdx], r11                  ; *beeps = beeps
.return:
    mov     rax, r8                     ; return k, the number of records written
    MW_LEAVE

; size_t mw_runs_total_units(const mw_run_t *runs, size_t n)
;   Sum of the `units` fields of n records.  Address of runs[i].units:
;   [rdi + rcx*8 + 4]  (base + scaled index + displacement: indirect addressing)
mw_runs_total_units:
    MW_ENTER
    xor     eax, eax                    ; total = 0
    xor     ecx, ecx                    ; i = 0
.sum:
    cmp     rcx, rsi                    ; while (i < n)
    jae     .sum_done
    mov     edx, [rdi + rcx*8 + 4]      ; EDX = runs[i].units (a 32-bit load clears the top half)
    add     rax, rdx                    ; total += units
    inc     rcx                         ; i++
    jmp     .sum
.sum_done:
    MW_LEAVE                            ; return total in RAX

MW_NOEXEC_STACK