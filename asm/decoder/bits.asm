; =============================================================================
; bits.asm  --  a 64-frame history kept in two 32-bit halves
; =============================================================================
;
; The decoder remembers one bit per 5 ms frame ("was a beep heard?") for the last
; 64 frames.  Bit 0 is the newest frame.
;
; SYLLABUS TOPICS:  shift operations, boolean bitwise operations, bit manipulation
;
; mw_bits_push(history, bit)
;     return (history << 1) | (bit & 1)                       SHLD, SHL, AND, OR
;     Shift the high half using SHLD before shifting the low half with SHL.
;
; mw_bits_run_length(history)
;     how many of the newest frames are equal (1..64):
;         mask = -(history & 1)        all ones if the newest bit is 1, else 0   NEG
;         x    = history ^ mask        bits equal to the newest bit become 0     XOR
;         x == 0 -> 64, else the index of the lowest 1 bit of x                  BSF
;     Test the low half first. If only the high half has a 1, add 32 to its index.
;
; mw_bits_popcount(v)
;     Use parallel counting on each 32-bit half, then add their counts:
;         h = h - ((h >> 1) & 0x55555555)
;         h = (h & 0x33333333) + ((h >> 2) & 0x33333333)
;         h = (h + (h >> 4)) & 0x0F0F0F0F
;         count = (uint32_t)(h * 0x01010101) >> 24
; =============================================================================

%include "mw_abi.inc"

section .text

; uint64_t mw_bits_push(uint64_t history, uint32_t bit)
;   After MW_ENTER: [ebp+8] = history low, [ebp+12] = high, [ebp+16] = bit.
MW_FUNCTION mw_bits_push
    MW_ENTER
    mov     eax, [ebp + 8]              ; low half
    mov     edx, [ebp + 12]             ; high half
    mov     ecx, [ebp + 16]             ; bit
    shld    edx, eax, 1                 ; high gets the top bit of low
    shl     eax, 1
    and     ecx, 1
    or      eax, ecx                    ; newest frame in bit 0
    MW_LEAVE

; uint32_t mw_bits_run_length(uint64_t history)
;   After MW_ENTER: [ebp+8] = history low, [ebp+12] = high.
MW_FUNCTION mw_bits_run_length
    MW_ENTER
    mov     eax, [ebp + 8]
    mov     edx, [ebp + 12]
    mov     ecx, eax
    and     ecx, 1
    neg     ecx                         ; mask: all ones if the newest bit is 1
    xor     eax, ecx                    ; bits equal to the newest become 0
    xor     edx, ecx
    bsf     eax, eax                    ; first differing bit in the low half
    jnz     .done
    bsf     eax, edx                    ; else in the high half
    jz      .all_equal
    add     eax, 32
    jmp     .done
.all_equal:
    mov     eax, 64
.done:
    MW_LEAVE

; uint32_t mw_bits_popcount(uint64_t v)
;   After MW_ENTER: [ebp+8] = v low, [ebp+12] = high.
MW_FUNCTION mw_bits_popcount
    MW_ENTER
    mov     eax, [ebp + 8]
    call    popcount32
    mov     edx, eax
    mov     eax, [ebp + 12]
    call    popcount32
    add     eax, edx
    MW_LEAVE

; Private helper, register arguments: EAX = h in, EAX = count out; clobbers ECX.
popcount32:
    mov     ecx, eax
    shr     ecx, 1
    and     ecx, 0x55555555
    sub     eax, ecx                    ; 2-bit counts
    mov     ecx, eax
    shr     ecx, 2
    and     ecx, 0x33333333
    and     eax, 0x33333333
    add     eax, ecx                    ; 4-bit counts
    mov     ecx, eax
    shr     ecx, 4
    add     eax, ecx
    and     eax, 0x0F0F0F0F             ; 8-bit counts
    imul    eax, eax, 0x01010101        ; sum of the bytes in the top byte
    shr     eax, 24
    ret

MW_NOEXEC_STACK
