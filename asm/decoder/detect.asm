; =============================================================================
; detect.asm  --  is there a beep in this 5 ms of audio?                [STARTER]
; =============================================================================
;
; SYLLABUS TOPICS:  numbers (floating point with SSE2), arrays, control structures
;
; mw_goertzel_power(x, n, &coeff, &power)
;     Energy of ONE frequency in a block of n samples (the Goertzel filter):
;         c = coeff (= 2*cos(2*pi*f/fs), computed by the C caller, a double)
;         s1 = s2 = 0
;         for each sample x:  s0 = x + c*s1 - s2;  s2 = s1;  s1 = s0
;         power = s1*s1 + s2*s2 - c*s1*s2
;     Doubles live in XMM registers: movsd, mulsd, addsd, subsd, cvtsi2sd.
;     Samples are int16: movsx then cvtsi2sd.  Store power through the pointer, return n.
;     This routine can use XMM0-XMM5 for its intermediate values.
;
; mw_signal_stats(x, n, out2)
;     out2[0] = sum of x[i]*x[i]  (64-bit, no overflow for 5 ms blocks)
;     out2[1] = peak |x[i]|
;     Returns n.
; =============================================================================

%include "mw_abi.inc"

section .text

; size_t mw_goertzel_power(const int16_t *x, uint32_t n, const double *coeff, double *power)
;   After MW_ENTER: [ebp+8] = x, [ebp+12] = n, [ebp+16] = coeff, [ebp+20] = power.
MW_FUNCTION mw_goertzel_power
    MW_ENTER
    mov     eax, [ebp + 12]                    ; TODO (returns n)
    MW_LEAVE

; size_t mw_signal_stats(const int16_t *x, size_t n, uint64_t *out2)
;   After MW_ENTER: [ebp+8] = x, [ebp+12] = n, [ebp+16] = out2.
MW_FUNCTION mw_signal_stats
    MW_ENTER
    mov     eax, [ebp + 12]                    ; TODO (returns n)
    MW_LEAVE

MW_NOEXEC_STACK
