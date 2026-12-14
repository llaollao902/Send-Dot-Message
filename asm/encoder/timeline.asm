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
;
; REGISTER / STACK PLAN (32-bit cdecl)
;   ESI = s (moves forward)   EDI = runs   EBX = k   EDX = gap
;   EAX = c   ECX = units of the current beep
;   [ebp-16] = have_beep      [ebp-20] = beeps
; =============================================================================

%include "mw_abi.inc"

section .text

; size_t mw_notation_to_runs(const char *notation, mw_run_t *runs, size_t *beeps)
;   After MW_ENTER: notation at [ebp+8], runs at [ebp+12], beeps (may be NULL) at [ebp+16].
;   Returns the number of records written; *beeps (may be NULL) = number of beeps.
;   `runs` has room for 2 * strlen(notation) records.
MW_FUNCTION mw_notation_to_runs
    MW_ENTER
    push    ebx                         ; save the callee-saved registers we use
    push    esi
    push    edi
    sub     esp, 8                      ; locals at [ebp-16] and [ebp-20]

    mov     esi, [ebp + 8]              ; ESI = notation
    mov     edi, [ebp + 12]             ; EDI = runs
    xor     ebx, ebx                    ; k = 0
    mov     edx, 1                      ; gap = 1
    mov     dword [ebp - 16], 0         ; have_beep = 0
    mov     dword [ebp - 20], 0         ; beeps = 0

.loop:                                  ; for (; *s; s++)
    movzx   eax, byte [esi]             ; c = *s
    test    eax, eax
    jz      .end                        ; NUL: end of the notation
    inc     esi                         ; s++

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
    cmp     dword [ebp - 16], 0         ; if (have_beep) write the silence before this beep
    je      .write_beep
    mov     dword [edi + ebx*8], 0      ; runs[k].tone  = 0 (silence)
    mov     [edi + ebx*8 + 4], edx      ; runs[k].units = gap
    inc     ebx                         ; k++
.write_beep:
    mov     dword [edi + ebx*8], 1      ; runs[k].tone  = 1 (beep)
    mov     [edi + ebx*8 + 4], ecx      ; runs[k].units = 1 or 3
    inc     ebx                         ; k++
    mov     dword [ebp - 16], 1         ; have_beep = 1
    inc     dword [ebp - 20]            ; beeps++
    mov     edx, 1                      ; gap = 1 (back to the gap inside a letter)
    jmp     .loop

.letter_gap:                            ; ' ': if (gap < 3) gap = 3  (never shrinks a 7)
    cmp     edx, 3
    jae     .loop
    mov     edx, 3
    jmp     .loop

.word_gap:                              ; '/': gap = 7
    mov     edx, 7
    jmp     .loop

.end:
    mov     ecx, [ebp + 16]             ; *beeps is optional
    test    ecx, ecx
    jz      .return
    mov     edx, [ebp - 20]
    mov     [ecx], edx                  ; *beeps = beeps
.return:
    mov     eax, ebx                    ; return k, the number of records written
    lea     esp, [ebp - 12]             ; drop the locals
    pop     edi                         ; restore in reverse order
    pop     esi
    pop     ebx
    MW_LEAVE

; size_t mw_runs_total_units(const mw_run_t *runs, size_t n)
;   After MW_ENTER: runs at [ebp+8], n at [ebp+12].
;   Sum of the `units` fields of n records.  Address of runs[i].units:
;   [edx + ecx*8 + 4]  (base + scaled index + displacement: indirect addressing)
MW_FUNCTION mw_runs_total_units
    MW_ENTER
    mov     edx, [ebp + 8]              ; EDX = runs
    xor     eax, eax                    ; total = 0
    xor     ecx, ecx                    ; i = 0
.sum:
    cmp     ecx, [ebp + 12]             ; while (i < n)
    jae     .sum_done
    add     eax, [edx + ecx*8 + 4]      ; total += runs[i].units
    inc     ecx                         ; i++
    jmp     .sum
.sum_done:
    MW_LEAVE                            ; return total in EAX

MW_NOEXEC_STACK