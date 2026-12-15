; =============================================================================
; synth.asm  --  turning numbers into the sound of a beep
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
;                     sample = (lut[index] * amplitude) >> 15   (signed)
;                     phase += phase_inc
;                 The final phase is written back to the struct; returns n.
;
; mw_apply_fade   linear fade-in over the first `ramp` samples and fade-out over
;                 the last `ramp` samples.  If 2*ramp > n, ramp = n/2.
; =============================================================================

%include "mw_abi.inc"

section .text

; size_t mw_synth_tone(int16_t *out, size_t n, mw_osc_t *o)
;   After MW_ENTER: [ebp+8] = out, [ebp+12] = n, [ebp+16] = o. Returns n.
;   Registers: EDI = out, ECX = samples left, EBX = o, ESI = lut,
;              EDX = phase, EAX = scratch.
MW_FUNCTION mw_synth_tone
    MW_ENTER
    push    ebx                         ; save the callee-saved registers we use
    push    esi
    push    edi

    mov     edi, [ebp + 8]              ; EDI = out
    mov     ecx, [ebp + 12]             ; ECX = n
    mov     ebx, [ebp + 16]             ; EBX = o
    mov     edx, [ebx + OSC_PHASE]      ; EDX = phase
    mov     esi, [ebx + OSC_LUT]        ; ESI = lut
    test    ecx, ecx
    jz      .store                      ; n == 0: nothing to write

.sample:
    mov     eax, edx
    shr     eax, OSC_LUT_SHIFT          ; index = top 12 bits of phase (0..4095)
    movsx   eax, word [esi + eax*2]     ; lut[index], sign extended
    imul    eax, [ebx + OSC_AMPLITUDE]  ; Q15 * Q15 = Q30, fits in 32 bits
    sar     eax, 15                     ; back to Q15, keeping the sign
    mov     [edi], ax                   ; store the int16 sample
    add     edx, [ebx + OSC_PHASE_INC]  ; advance; wraps past 2^32 by itself
    add     edi, 2
    dec     ecx
    jnz     .sample

.store:
    mov     [ebx + OSC_PHASE], edx      ; the next call continues from here
    mov     eax, [ebp + 12]             ; return n
    pop     edi                         ; restore in reverse order
    pop     esi
    pop     ebx
    MW_LEAVE

; void mw_apply_fade(int16_t *buf, size_t n, size_t ramp)
;   After MW_ENTER: [ebp+8] = buf, [ebp+12] = n, [ebp+16] = ramp.
;   Registers: EDI = buf, ESI = n, ECX = j, EBX = gain, [ebp-16] = inv.
;   The 32-bit IMUL is enough: gain = j*inv < 65536, and |sample * gain| is at
;   most 32768 * 65535 < 2^31, so the product fits in a signed 32-bit register.
MW_FUNCTION mw_apply_fade
    MW_ENTER
    mov     eax, [ebp + 12]             ; if (2*ramp > n) ramp = n/2
    shr     eax, 1                      ; EAX = n / 2
    cmp     [ebp + 16], eax
    jbe     .ramp_ok
    mov     [ebp + 16], eax             ; ramp = n/2 (the argument slot is ours to change)
.ramp_ok:
    cmp     dword [ebp + 16], 0         ; ramp == 0 (also n < 2): nothing to fade
    je      .done

    push    ebx                         ; save the callee-saved registers we use
    push    esi
    push    edi
    sub     esp, 4                      ; local [ebp-16] = inv

    mov     edi, [ebp + 8]              ; EDI = buf
    mov     esi, [ebp + 12]             ; ESI = n
    mov     eax, 65536                  ; inv = 65536 / ramp  (unsigned 64/32 division)
    xor     edx, edx                    ; EDX:EAX = 65536
    div     dword [ebp + 16]
    mov     [ebp - 16], eax             ; inv
    xor     ecx, ecx                    ; j = 0

.fade:                                  ; for (j = 0; j < ramp; j++)
    mov     ebx, ecx
    imul    ebx, [ebp - 16]             ; EBX = gain = j * inv  (Q16)

    movsx   eax, word [edi + ecx*2]     ; fade-in:  buf[j] = (buf[j] * gain) >> 16
    imul    eax, ebx
    sar     eax, 16
    mov     [edi + ecx*2], ax

    lea     edx, [esi - 1]              ; fade-out: the mirrored sample, index n-1-j
    sub     edx, ecx
    movsx   eax, word [edi + edx*2]     ; buf[n-1-j] = (buf[n-1-j] * gain) >> 16
    imul    eax, ebx
    sar     eax, 16
    mov     [edi + edx*2], ax

    inc     ecx                         ; j++
    cmp     ecx, [ebp + 16]
    jb      .fade

    lea     esp, [ebp - 12]             ; drop the local
    pop     edi                         ; restore in reverse order
    pop     esi
    pop     ebx
.done:
    MW_LEAVE

MW_NOEXEC_STACK