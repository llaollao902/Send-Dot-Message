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

; size_t mw_synth_tone(int16_t *out, size_t n, mw_osc_t *o)
;   After MW_ENTER: [ebp+8] = out, [ebp+12] = n, [ebp+16] = o. Returns n.
MW_FUNCTION mw_synth_tone
    MW_ENTER
    mov     eax, [ebp + 12]                    ; TODO (this line already returns n)
    MW_LEAVE

; void mw_apply_fade(int16_t *buf, size_t n, size_t ramp)
;   After MW_ENTER: [ebp+8] = buf, [ebp+12] = n, [ebp+16] = ramp.
MW_FUNCTION mw_apply_fade
    MW_ENTER
    MW_LEAVE                            ; TODO

MW_NOEXEC_STACK
