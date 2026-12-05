; =============================================================================
; bits.asm  --  a 64-frame history kept in one 64-bit register          [STARTER]
; =============================================================================
;
; The decoder remembers one bit per 5 ms frame ("was a beep heard?") for the last
; 64 frames.  Bit 0 is the newest frame.
;
; SYLLABUS TOPICS:  shift operations, boolean bitwise operations, bit manipulation
;
; mw_bits_push(history, bit)
;     return (history << 1) | (bit & 1)                       SHL, AND, OR
;
; mw_bits_run_length(history)
;     how many of the newest frames are equal (1..64):
;         mask = -(history & 1)        all ones if the newest bit is 1, else 0   NEG
;         x    = history ^ mask        bits equal to the newest bit become 0     XOR
;         x == 0 -> 64, else the index of the lowest 1 bit of x                  BSF
;
; mw_bits_popcount(v)
;     number of 1 bits without a loop (parallel counting):
;         v = v - ((v >> 1) & 0x5555555555555555)
;         v = (v & 0x3333333333333333) + ((v >> 2) & 0x3333333333333333)
;         v = (v + (v >> 4)) & 0x0F0F0F0F0F0F0F0F
;         return (v * 0x0101010101010101) >> 56
;     (64-bit constants must be loaded into a register with MOV first.)
; =============================================================================

%include "mw_abi.inc"

section .text

MW_GLOBAL mw_bits_push
MW_GLOBAL mw_bits_run_length
MW_GLOBAL mw_bits_popcount

; uint64_t mw_bits_push(uint64_t history, uint32_t bit)     RDI = history, ESI = bit
mw_bits_push:
    MW_ENTER
    mov     rax, rdi                    ; TODO
    MW_LEAVE

; uint32_t mw_bits_run_length(uint64_t history)             RDI = history
mw_bits_run_length:
    MW_ENTER
    xor     eax, eax                    ; TODO
    MW_LEAVE

; uint32_t mw_bits_popcount(uint64_t v)                     RDI = v
mw_bits_popcount:
    MW_ENTER
    xor     eax, eax                    ; TODO
    MW_LEAVE

MW_NOEXEC_STACK
