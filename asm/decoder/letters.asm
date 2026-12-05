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
;         cmp r9d, edx        ; CF = shorter than a dash
;         adc al, 0           ; '-' + CF  ->  '.' for short beeps
; =============================================================================

%include "mw_abi.inc"

section .text

MW_GLOBAL mw_beeps_to_pattern

; size_t mw_beeps_to_pattern(const uint32_t *frames, size_t n, uint32_t dash_at, char *out)
;   RDI = frames   RSI = n   EDX = dash_at   RCX = out
mw_beeps_to_pattern:
    MW_ENTER
    mov     rax, rsi                    ; TODO (returns n)
    MW_LEAVE

MW_NOEXEC_STACK
