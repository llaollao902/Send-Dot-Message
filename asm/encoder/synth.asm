; =============================================================================
; synth.asm  --  turning numbers into the sound of a beep               [STARTER]
; =============================================================================
;
; SYLLABUS TOPICS:  shift operations, numbers (fixed point), arrays,
;                   interfacing with C (a struct passed by pointer)
;
; mw_synth_tone   a sine wave from a lookup table and a 32-bit phase accumulator
;                 (direct digital synthesis).  Struct mw_osc_t, see asm_interface.h:
;                     phase       +0    advances every sample (wraps by itself)
;                     phase_inc   +4    round(f * 2^32 / sample_rate)
;                     amplitude   +8    0..32767
;                     lut         +16   pointer to 4096 Q15 sine samples
;                 for each sample:
;                     index  = phase >> 20                    (top 12 bits)
;                     sample = (lut[index] * amplitude) >> 15   (signed!)
;                     phase += phase_inc
;                 Write the final phase back to the struct, return n.
;
; mw_apply_fade   multiply the first `ramp` samples by a gain rising 0 -> 1 and the
;                 last `ramp` samples by a gain falling 1 -> 0 (no click at the
;                 start/end of a beep).  If 2*ramp > n use ramp = n/2.
;                 Suggested: gain in fixed point,  sample = (sample * i * inv) >> k
; =============================================================================

%include "mw_abi.inc"

section .text

MW_GLOBAL mw_synth_tone
MW_GLOBAL mw_apply_fade

; size_t mw_synth_tone(int16_t *out, size_t n, mw_osc_t *o)
;   RDI = out   RSI = n   RDX = o      returns n
;
;   Registers (all caller-saved, so nothing is pushed):
;     R8D  = phase (32-bit accumulator, wraps around by itself)
;     R9D  = phase_inc            R10D = amplitude (Q15, 0..32767)
;     R11  = lut (pointer to the 4096-entry sine table)
;     RCX  = i, the index of the sample being written     EAX = scratch
mw_synth_tone:
    MW_ENTER
    test    rsi, rsi                    ; n == 0: nothing to do (and o is untouched)
    jz      .done

    mov     r8d, [rdx + OSC_PHASE]      ; load the oscillator state once, keep it in registers
    mov     r9d, [rdx + OSC_PHASE_INC]
    mov     r10d, [rdx + OSC_AMPLITUDE]
    mov     r11, [rdx + OSC_LUT]
    xor     ecx, ecx                    ; i = 0

.sample:                                ; for (i = 0; i < n; i++)
    mov     eax, r8d                    ; index = phase >> 20 (top 12 bits of the phase)
    shr     eax, OSC_LUT_SHIFT          ; (a 32-bit write clears the top half of RAX)
    movsx   eax, word [r11 + rax*2]     ; EAX = lut[index], sign-extended Q15 value
    imul    eax, r10d                   ; * amplitude: |32767 * 32767| < 2^31, no overflow
    sar     eax, 15                     ; back to a plain 16-bit sample (arithmetic shift: signed!)
    mov     [rdi + rcx*2], ax           ; out[i] = sample
    add     r8d, r9d                    ; phase += phase_inc (wraps modulo 2^32 = one full cycle)
    inc     rcx                         ; i++
    cmp     rcx, rsi
    jb      .sample

    mov     [rdx + OSC_PHASE], r8d      ; write the final phase back so a later call can continue

.done:
    mov     rax, rsi                    ; return n
    MW_LEAVE

; void mw_apply_fade(int16_t *buf, size_t n, size_t ramp)
;   RDI = buf   RSI = n   RDX = ramp
;
;   Gain is Q16 fixed point:  inv = 65536 / ramp,  gain(j) = j * inv  (0 .. just below 1.0)
;   The same gain is applied to buf[j] (fade-in) and buf[n-1-j] (fade-out), j = 0..ramp-1,
;   so the first and the last sample become exactly 0 and the beep starts/ends silently.
;
;   Registers:  RCX = j   R8 = ramp   R9 = inv   R10 = n-1-j   RAX = gain   RDX = scratch
mw_apply_fade:
    MW_ENTER
    mov     rax, rsi                    ; if (2*ramp > n) ramp = n/2
    shr     rax, 1                      ; RAX = n / 2
    cmp     rdx, rax
    jbe     .ramp_ok
    mov     rdx, rax                    ; ramp = n/2
.ramp_ok:
    test    rdx, rdx                    ; ramp == 0 (also n < 2): nothing to fade
    jz      .done

    mov     r8, rdx                     ; R8 = ramp
    mov     eax, 65536                  ; inv = 65536 / ramp  (unsigned 128/64 division)
    xor     edx, edx                    ; RDX:RAX = 65536
    div     r8
    mov     r9, rax                     ; R9 = inv
    xor     ecx, ecx                    ; j = 0

.fade:                                  ; for (j = 0; j < ramp; j++)
    mov     rax, rcx
    imul    rax, r9                     ; RAX = gain = j * inv  (Q16)

    movsx   rdx, word [rdi + rcx*2]     ; fade-in:  buf[j] = (buf[j] * gain) >> 16
    imul    rdx, rax                    ; 64-bit product: 32767 * 65536 would overflow 32 bits
    sar     rdx, 16
    mov     [rdi + rcx*2], dx

    lea     r10, [rsi - 1]              ; fade-out: the mirrored sample, index n-1-j
    sub     r10, rcx
    movsx   rdx, word [rdi + r10*2]     ; buf[n-1-j] = (buf[n-1-j] * gain) >> 16
    imul    rdx, rax
    sar     rdx, 16
    mov     [rdi + r10*2], dx

    inc     rcx                         ; j++
    cmp     rcx, r8
    jb      .fade

.done:
    MW_LEAVE

MW_NOEXEC_STACK