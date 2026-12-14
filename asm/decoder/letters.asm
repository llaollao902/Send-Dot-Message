; =============================================================================
; letters.asm  --  from measured beep lengths to dots and dashes        [STARTER]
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

    mov     esi, [ebp + 8]                      ; frames
    mov     ecx, [ebp + 12]                     ; n
    mov     edx, [ebp + 16]                     ; dash_at
    mov     edi, [ebp + 20]                     ; out

    xor     eax, eax                            ; i = 0

.next:
    cmp     eax, ecx
    jae     .done
    mov     ebx, [esi + eax*4]                  ; frames[i]
    mov     dl, '-'                             ; temporary character
    cmp     ebx, [ebp + 16]
    adc     dl, 0                               ; '.' if frame < dash_at
    mov     [edi + eax], dl
    inc     eax
    jmp     .next

.done:
    mov     [edi + eax], byte 0
    mov     eax, ecx                            ; return n
    pop     edi
    pop     esi
    pop     ebx
    MW_LEAVE

MW_NOEXEC_STACK
