; =============================================================================
; detect.asm  --  is there a beep in this 5 ms of audio?
; =============================================================================
;
; SYLLABUS TOPICS:  numbers (floating point with SSE2), arrays, control structures
;
; WHERE THIS FITS (decoder stage 1, "frames"):
;     decoder.c cuts the audio into 5 ms frames (220 samples at 44.1 kHz) and
;     calls BOTH routines below on every frame:
;         mw_goertzel_power -> how much energy is at the beep pitch (800 Hz)
;         mw_signal_stats   -> how much energy is in the frame in total
;     The ratio of the two ("dominance") is what tells a beep apart from a clap or
;     a voice: a clap is loud but spread over all frequencies, a beep is loud at
;     ONE frequency.  Loudness alone cannot tell them apart.
;     mw_detect_tone_hz (decoder.c) also reuses mw_goertzel_power to scan
;     300..2500 Hz and find the pitch of a recording.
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
;     DEFENSE NOTES -- what Goertzel is and why we use it:
;     * It computes ONE bin of the Discrete Fourier Transform: |X(f)|^2, the
;       energy of the signal at frequency f.  It is a tiny resonator: s1 and s2
;       "ring" when the input contains f, and stay small otherwise.
;     * Why not an FFT?  An FFT computes ALL frequencies (n log n work).  We only
;       care about one pitch, so Goertzel is cheaper: n multiply-adds per frame,
;       no complex numbers, no table of sines, and only 3 numbers of state.
;     * The C caller precomputes c = 2*cos(2*pi*f/fs) once (it never changes),
;       so the loop has no cos() in it -- just one multiply, one add, one subtract.
;     * For a pure sine of amplitude A exactly at f, power ~= (A*n/2)^2.
;       decoder.c inverts that: tone amplitude = 2*sqrt(power)/n.
;     * Frequency resolution ~= fs/n = 1/(5 ms) = 200 Hz, so a sender a few
;       tens of Hz off the expected pitch is still heard.
;
;     DEFENSE NOTES -- why double precision (SSE2) and not integers or float:
;     * s1 and s2 grow with every sample: for a loud 800 Hz beep over 220
;       samples they reach ~2e7, their squares ~4e14, and power ~5e12.  That is
;       far beyond 32-bit integers, and c = 2*cos(...) is not an integer anyway.
;     * The power formula SUBTRACTS large, nearly equal numbers
;       (s1*s1 + s2*s2 - c*s1*s2: ~4e14 terms giving a ~5e12 result).
;       A 32-bit float keeps only ~7 significant digits, so the difference would
;       lose its precision; a double keeps ~16.
;     * SSE2 "sd" instructions = Scalar Double: they work on the low 64 bits of
;       an XMM register.  movsd loads/stores a double from memory, movapd copies
;       a whole register, xorpd x,x is the usual way to set a register to 0.0.
;     * All XMM registers are caller-saved in 32-bit cdecl, so we may use them
;       freely without saving them.
;
; mw_signal_stats(x, n, out2)
;     out2[0] = sum of x[i]*x[i]  (64-bit, no overflow for 5 ms blocks)
;     out2[1] = peak |x[i]|
;     Returns n.
;
;     DEFENSE NOTES:
;     * sum of squares = the frame's total energy.  decoder.c uses it for
;       - dominance = (energy at the pitch) / (total energy)   ~1 pure tone, ~0.01 noise
;       - the input level meter: RMS = sqrt(sum / n)
;     * Each x*x <= 32768^2 = 2^30 fits in 32 bits, but 220 of them can reach
;       ~2.4e11 > 2^32, so the SUM needs 64 bits: ADD the low dword, then ADC
;       (add with carry) propagates the carry into the high dword.
;     * peak |x| is produced for completeness; the decoder currently uses only
;       out2[0].
; =============================================================================

%include "mw_abi.inc"

section .text

; size_t mw_goertzel_power(const int16_t *x, uint32_t n, const double *coeff, double *power)
;   After MW_ENTER: [ebp+8] = x, [ebp+12] = n, [ebp+16] = coeff, [ebp+20] = power.
;   (MW_ENTER = push ebp / mov ebp, esp: [ebp+0] = old ebp, [ebp+4] = return
;    address, so the first argument is at [ebp+8].)
;   coeff and power are passed by POINTER: a double is 8 bytes, and through a
;   pointer it is loaded/stored with a single movsd.
;
; Register map:   esi -> current sample        ecx = samples left
;                 xmm0 = s1   xmm1 = s2   xmm2 = c   xmm3..xmm5 = scratch
MW_FUNCTION mw_goertzel_power
    MW_ENTER
    push    esi                                ; esi is callee-saved: keep the caller's value

    mov     esi, [ebp + 8]                     ; esi -> x[0]
    mov     ecx, [ebp + 12]                    ; ecx = samples left
    mov     eax, [ebp + 16]                    ; eax -> coeff
    movsd   xmm2, [eax]                        ; xmm2 = c
    xorpd   xmm0, xmm0                         ; xmm0 = s1 = 0
    xorpd   xmm1, xmm1                         ; xmm1 = s2 = 0
    test    ecx, ecx                           ; n == 0?  Without this check, DEC would
    jz      .power                             ; wrap 0 -> 0xFFFFFFFF and loop 4 billion times

; ---- the filter loop: one iteration per sample --------------------------------
.sample:                                       ; s0 = x + c*s1 - s2
    movsx   eax, word [esi]                    ; int16 -> int32, sign kept
    cvtsi2sd xmm3, eax                         ; xmm3 = x
    movapd  xmm4, xmm2                         ; copy c (mulsd overwrites its destination)
    mulsd   xmm4, xmm0                         ; c*s1
    addsd   xmm3, xmm4                         ; x + c*s1
    subsd   xmm3, xmm1                         ; s0 = x + c*s1 - s2
    movapd  xmm1, xmm0                         ; s2 = s1      (shift the two delays:
    movapd  xmm0, xmm3                         ; s1 = s0       oldest value drops out)
    add     esi, 2                             ; next sample: int16 = 2 bytes
    dec     ecx                                ; DEC sets ZF when ecx reaches 0 ...
    jnz     .sample                            ; ... so no separate CMP is needed

; ---- after the last sample: the energy at the frequency -----------------------
.power:                                        ; s1*s1 + s2*s2 - c*s1*s2
    movapd  xmm3, xmm0
    mulsd   xmm3, xmm0                         ; s1*s1
    movapd  xmm4, xmm1
    mulsd   xmm4, xmm1                         ; s2*s2
    addsd   xmm3, xmm4                         ; s1*s1 + s2*s2
    movapd  xmm5, xmm2
    mulsd   xmm5, xmm0
    mulsd   xmm5, xmm1                         ; c*s1*s2
    subsd   xmm3, xmm5                         ; xmm3 = power
    mov     eax, [ebp + 20]                    ; eax -> power (the output double)
    movsd   [eax], xmm3                        ; *power

    mov     eax, [ebp + 12]                    ; return n
    pop     esi                                ; restore the caller's esi
    MW_LEAVE                                   ; leave (mov esp, ebp / pop ebp) + ret

; size_t mw_signal_stats(const int16_t *x, size_t n, uint64_t *out2)
;   After MW_ENTER: [ebp+8] = x, [ebp+12] = n, [ebp+16] = out2.
; Registers: esi -> sample, ecx = count, ebx:edi = 64-bit sum, edx = peak.
;   Each |x| <= 32768, so x*x <= 2^30 fits in 32 bits; the sum carries into ebx.
;   ebx, esi and edi are callee-saved in cdecl, so all three are pushed first
;   and popped in REVERSE order at the end (the stack is last-in, first-out).
MW_FUNCTION mw_signal_stats
    MW_ENTER
    push    ebx
    push    esi
    push    edi

    mov     esi, [ebp + 8]                     ; esi -> x[0]
    mov     ecx, [ebp + 12]                    ; ecx = samples left
    xor     edi, edi                           ; sum low
    xor     ebx, ebx                           ; sum high
    xor     edx, edx                           ; peak
    test    ecx, ecx                           ; n == 0: store zeros and return
    jz      .store

.sample:
    movsx   eax, word [esi]                    ; sign-extend to 32 bits FIRST: in 16 bits,
    test    eax, eax                           ; -(-32768) would overflow; in 32 bits it
    jns     .positive                          ; is simply 32768
    neg     eax                                ; |x|
.positive:
    cmp     eax, edx
    cmova   edx, eax                           ; peak = max(peak, |x|)  (branch-free:
                                               ; conditional move if unsigned Above)
    imul    eax, eax                           ; x*x  (<= 2^30, fits in eax)
    add     edi, eax                           ; low dword of the sum; sets CF on overflow
    adc     ebx, 0                             ; carry into the high dword
    add     esi, 2                             ; next int16 sample
    dec     ecx
    jnz     .sample

; out2 is uint64_t[2]; x86 is little endian, so each 64-bit value is stored
; low dword first, then high dword.
.store:
    mov     eax, [ebp + 16]                    ; eax -> out2
    mov     [eax], edi                         ; out2[0] = sum of squares
    mov     [eax + 4], ebx                     ;           (high dword)
    mov     [eax + 8], edx                     ; out2[1] = peak |x|
    mov     dword [eax + 12], 0                ;           (high dword is always 0)

    mov     eax, [ebp + 12]                    ; return n
    pop     edi
    pop     esi
    pop     ebx
    MW_LEAVE

MW_NOEXEC_STACK                                ; Linux: mark the stack non-executable
