; =============================================================================
; detect.asm  --  is there a beep in this 5 ms of audio?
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
    push    esi

    mov     esi, [ebp + 8]                     ; esi -> x[0]
    mov     ecx, [ebp + 12]                    ; ecx = samples left
    mov     eax, [ebp + 16]
    movsd   xmm2, [eax]                        ; xmm2 = c
    xorpd   xmm0, xmm0                         ; xmm0 = s1 = 0
    xorpd   xmm1, xmm1                         ; xmm1 = s2 = 0
    test    ecx, ecx
    jz      .power

.sample:                                       ; s0 = x + c*s1 - s2
    movsx   eax, word [esi]                    ; int16 -> int32, sign kept
    cvtsi2sd xmm3, eax                         ; xmm3 = x
    movapd  xmm4, xmm2
    mulsd   xmm4, xmm0                         ; c*s1
    addsd   xmm3, xmm4                         ; x + c*s1
    subsd   xmm3, xmm1                         ; s0 = x + c*s1 - s2
    movapd  xmm1, xmm0                         ; s2 = s1
    movapd  xmm0, xmm3                         ; s1 = s0
    add     esi, 2
    dec     ecx
    jnz     .sample

.power:                                        ; s1*s1 + s2*s2 - c*s1*s2
    movapd  xmm3, xmm0
    mulsd   xmm3, xmm0                         ; s1*s1
    movapd  xmm4, xmm1
    mulsd   xmm4, xmm1                         ; s2*s2
    addsd   xmm3, xmm4
    movapd  xmm5, xmm2
    mulsd   xmm5, xmm0
    mulsd   xmm5, xmm1                         ; c*s1*s2
    subsd   xmm3, xmm5
    mov     eax, [ebp + 20]
    movsd   [eax], xmm3                        ; *power

    mov     eax, [ebp + 12]                    ; return n
    pop     esi
    MW_LEAVE

; size_t mw_signal_stats(const int16_t *x, size_t n, uint64_t *out2)
;   After MW_ENTER: [ebp+8] = x, [ebp+12] = n, [ebp+16] = out2.
; Registers: esi -> sample, ecx = count, ebx:edi = 64-bit sum, edx = peak.
;   Each |x| <= 32768, so x*x <= 2^30 fits in 32 bits; the sum carries into ebx.
MW_FUNCTION mw_signal_stats
    MW_ENTER
    push    ebx
    push    esi
    push    edi

    mov     esi, [ebp + 8]
    mov     ecx, [ebp + 12]
    xor     edi, edi                           ; sum low
    xor     ebx, ebx                           ; sum high
    xor     edx, edx                           ; peak
    test    ecx, ecx
    jz      .store

.sample:
    movsx   eax, word [esi]
    test    eax, eax
    jns     .positive
    neg     eax                                ; |x|
.positive:
    cmp     eax, edx
    cmova   edx, eax                           ; peak = max(peak, |x|)
    imul    eax, eax                           ; x*x
    add     edi, eax
    adc     ebx, 0                             ; carry into the high dword
    add     esi, 2
    dec     ecx
    jnz     .sample

.store:
    mov     eax, [ebp + 16]
    mov     [eax], edi                         ; out2[0] = sum of squares
    mov     [eax + 4], ebx
    mov     [eax + 8], edx                     ; out2[1] = peak |x|
    mov     dword [eax + 12], 0

    mov     eax, [ebp + 12]                    ; return n
    pop     edi
    pop     esi
    pop     ebx
    MW_LEAVE

MW_NOEXEC_STACK
