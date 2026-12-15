; =============================================================================
; letters.asm  --  from measured beep lengths to dots and dashes
; =============================================================================
;
; SYLLABUS TOPICS:  arrays, strings, arithmetic flags
;
; WHERE THIS FITS (decoder stage 5, "letters"):
;     While a letter is being received, decoder.c stores the length of each beep
;     (in 5 ms frames) in an array.  When the silence after it is long enough,
;     it calls this routine to turn the lengths into a pattern such as ".-",
;     then mw_morse_char(".-") (Morse Core) looks up the character 'A'.
;     It is also called after every beep to show the letter in progress live.
;
;     dash_at is computed in C as ceil(2 * unit): a beep is a dash when it lasts
;     2 units or more.  2 is halfway between a dot (1 unit) and a dash (3 units),
;     so the sender can be ~1 unit off either way and still be read correctly.
;     Example at 15 WPM: 1 unit = 80 ms = 16 frames, dash_at = 32 frames.
;         frames = {16, 48}  ->  16 < 32 '.',  48 >= 32 '-'  ->  ".-"  ->  'A'
;
; mw_beeps_to_pattern(frames, n, dash_at, out)
;     for i in 0..n-1:  out[i] = frames[i] >= dash_at ? '-' : '.'
;     out[n] = 0;  return n
;     out must have room for n + 1 bytes (the decoder passes 17 for 16 beeps).
;
; NO-BRANCH TRICK: '.' (0x2E) is exactly '-' (0x2D) + 1, and CMP leaves
;     CF = (frames[i] < dash_at).  So
;         mov al, '-'
;         cmp ecx, edx        ; frame length < dash threshold sets CF
;         adc al, 0           ; '-' + CF  ->  '.' for short beeps
;
;     DEFENSE NOTES:
;     * CMP a, b computes a - b and throws the result away, keeping only the
;       flags.  For UNSIGNED numbers, CF (carry = borrow) is 1 exactly when
;       a < b.  The lengths are uint32_t, so the unsigned flag is the right one.
;     * ADC al, 0 = al + 0 + CF: it turns the comparison result directly into
;       the character, with no jump.  No jump means no branch misprediction, and
;       it shows how the arithmetic flags can carry data, not only control flow.
;     * Equivalent C:  out[i] = '-' + (frames[i] < dash_at);
; =============================================================================

%include "mw_abi.inc"

section .text

; size_t mw_beeps_to_pattern(const uint32_t *frames, size_t n, uint32_t dash_at, char *out)
;   After MW_ENTER: [ebp+8] = frames, [ebp+12] = n, [ebp+16] = dash_at, [ebp+20] = out.
;
; Register map:   esi -> frames[i]   edi -> out[i]   ecx = beeps left
;                 edx = dash_at      ebx = frames[i] al = the character
;   ebx, esi, edi are callee-saved in cdecl: push them now, pop in reverse order.
MW_FUNCTION mw_beeps_to_pattern
    MW_ENTER
    push    ebx
    push    esi
    push    edi

    mov     esi, [ebp + 8]                     ; esi -> frames[0]
    mov     ecx, [ebp + 12]                    ; ecx = beeps left
    mov     edx, [ebp + 16]                    ; edx = dash_at
    mov     edi, [ebp + 20]                    ; edi -> out
    test    ecx, ecx                           ; no beeps: just write the empty string ""
    jz      .terminate

.beep:
    mov     ebx, [esi]                         ; length of this beep
    mov     al, '-'                            ; assume a dash ...
    cmp     ebx, edx                           ; CF = (length < dash_at)
    adc     al, 0                              ; '-' + CF -> '.' for short beeps
    mov     [edi], al                          ; out[i] = '.' or '-'
    add     esi, 4                             ; next uint32_t length (4 bytes)
    inc     edi                                ; next char (1 byte)
    dec     ecx                                ; ZF = 1 when no beeps are left
    jnz     .beep

.terminate:
    mov     byte [edi], 0                      ; NUL-terminate: a C string
    mov     eax, [ebp + 12]                    ; return n
    pop     edi
    pop     esi
    pop     ebx
    MW_LEAVE

MW_NOEXEC_STACK                                ; Linux: mark the stack non-executable
