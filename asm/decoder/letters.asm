; =============================================================================
; letters.asm  --  from measured beep lengths to dots and dashes
; =============================================================================
;
; SYLLABUS TOPICS:  arrays, strings, arithmetic flags
;
; mw_beeps_to_pattern(frames, n, dash_at, out)
;     for i in 0..n-1:  out[i] = frames[i] >= dash_at ? '-' : '.'
;     out[n] = 0;  return n
;
; NO-BRANCH TRICK: '.' (0x2E) is exactly '-' (0x2D) + 1, and CMP leaves
;     CF = (frames[i] < dash_at).  So
;         mov al, '-'
;         cmp ecx, edx        ; frame length < dash threshold sets CF
;         adc al, 0           ; '-' + CF  ->  '.' for short beeps
; =============================================================================

%include "mw_abi.inc"

section .text

; size_t mw_beeps_to_pattern(const uint32_t *frames, size_t n, uint32_t dash_at, char *out)
;   After MW_ENTER: [ebp+8] = frames, [ebp+12] = n, [ebp+16] = dash_at, [ebp+20] = out.
MW_FUNCTION mw_beeps_to_pattern
    MW_ENTER
    push    ebx
    push    esi
    push    edi

    mov     esi, [ebp + 8]                     ; esi -> frames[0]
    mov     ecx, [ebp + 12]                    ; ecx = beeps left
    mov     edx, [ebp + 16]                    ; edx = dash_at
    mov     edi, [ebp + 20]                    ; edi -> out
    test    ecx, ecx
    jz      .terminate

.beep:
    mov     ebx, [esi]                         ; length of this beep
    mov     al, '-'
    cmp     ebx, edx                           ; CF = (length < dash_at)
    adc     al, 0                              ; '-' + CF -> '.' for short beeps
    mov     [edi], al
    add     esi, 4
    inc     edi
    dec     ecx
    jnz     .beep

.terminate:
    mov     byte [edi], 0
    mov     eax, [ebp + 12]                    ; return n
    pop     edi
    pop     esi
    pop     ebx
    MW_LEAVE

MW_NOEXEC_STACK
