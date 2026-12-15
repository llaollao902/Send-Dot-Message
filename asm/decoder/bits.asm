; =============================================================================
; bits.asm  --  a 64-frame history kept in two 32-bit halves
; =============================================================================
;
; The decoder remembers one bit per 5 ms frame ("was a beep heard?") for the last
; 64 frames.  Bit 0 is the newest frame.
;
; SYLLABUS TOPICS:  shift operations, boolean bitwise operations, bit manipulation
;
; WHERE THIS FITS (decoder stage 2, "beep or not" -> debounce):
;     After deciding on/off for a frame, decoder.c does
;         hist = mw_bits_push(hist, on);
;         run  = mw_bits_run_length(hist);
;     and only accepts a change of state (silence -> beep or beep -> silence)
;     when run >= 2, i.e. the 2 newest frames (10 ms) agree.  One noisy frame
;     can therefore never split a beep in two or create a fake beep.
;     `run` also tells WHEN the change started: frame_no + 1 - run, so the
;     measured beep lengths are not shifted by the confirmation delay.
;
; WHY 64 BITS IN TWO HALVES:  this is 32-bit x86, so a uint64_t does not fit in
;     one register.  In cdecl it arrives as TWO stack slots (low dword first) and
;     a uint64_t result is returned in EDX:EAX (EDX = high, EAX = low).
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
;     Worked example (low byte only), newest 3 frames are beep:
;         history = ...1000_0111     newest bit = 1  -> mask = ...1111_1111
;         x       = ...0111_1000     lowest 1 bit is bit 3  -> run length = 3
;     Same idea when the newest bit is 0: mask = 0, x = history, and BSF counts
;     the trailing zeros (the silent frames).  The result is never 0, because
;     bit 0 always equals itself (it is always cleared by the XOR).
;
; mw_bits_popcount(v)
;     Use parallel counting on each 32-bit half, then add their counts:
;         h = h - ((h >> 1) & 0x55555555)
;         h = (h & 0x33333333) + ((h >> 2) & 0x33333333)
;         h = (h + (h >> 4)) & 0x0F0F0F0F
;         count = (uint32_t)(h * 0x01010101) >> 24
;     ("SWAR": SIMD Within A Register -- many small counters packed in one
;     register are added at once.)  The masks in binary:
;         0x55555555 = 0101...  -> pairs of bits      (16 counters of 2 bits)
;         0x33333333 = 0011...  -> groups of 4 bits   ( 8 counters of 4 bits)
;         0x0F0F0F0F = 00001111 -> bytes              ( 4 counters of 8 bits)
;     Multiplying by 0x01010101 adds the 4 bytes into the top byte; >> 24 takes it.
;     We do not use the POPCNT instruction: it needs a newer CPU (SSE4.2) and
;     the point of the exercise is the boolean operations.
;     The decoder itself does not call popcount; it is part of the bit-operation
;     toolkit and is checked by tests/test_asm.c.
; =============================================================================

%include "mw_abi.inc"

section .text

; uint64_t mw_bits_push(uint64_t history, uint32_t bit)
;   After MW_ENTER: [ebp+8] = history low, [ebp+12] = high, [ebp+16] = bit.
;   Returns the new history in EDX:EAX.  Uses only caller-saved registers
;   (eax, ecx, edx), so nothing needs to be pushed.
MW_FUNCTION mw_bits_push
    MW_ENTER
    mov     eax, [ebp + 8]              ; low half
    mov     edx, [ebp + 12]             ; high half
    mov     ecx, [ebp + 16]             ; bit
    shld    edx, eax, 1                 ; high gets the top bit of low
                                        ; (SHLD shifts edx left and fills its bit 0
                                        ;  from bit 31 of eax; bit 63 -- the oldest
                                        ;  frame -- falls off the end.)
                                        ; ORDER MATTERS: do this before SHL eax,
                                        ; or bit 31 of eax would already be lost.
    shl     eax, 1
    and     ecx, 1                      ; keep only 0 or 1, whatever the caller passed
    or      eax, ecx                    ; newest frame in bit 0
    MW_LEAVE

; uint32_t mw_bits_run_length(uint64_t history)
;   After MW_ENTER: [ebp+8] = history low, [ebp+12] = high.
;   Returns 1..64 in EAX.
MW_FUNCTION mw_bits_run_length
    MW_ENTER
    mov     eax, [ebp + 8]
    mov     edx, [ebp + 12]
    mov     ecx, eax
    and     ecx, 1                      ; ecx = newest bit (0 or 1)
    neg     ecx                         ; mask: all ones if the newest bit is 1
                                        ; (-1 = 0xFFFFFFFF, -0 = 0)
    xor     eax, ecx                    ; bits equal to the newest become 0
    xor     edx, ecx                    ; (same mask on both halves)
    bsf     eax, eax                    ; first differing bit in the low half
                                        ; BSF = Bit Scan Forward: index of the lowest
                                        ; 1 bit.  It sets ZF=1 if the source is 0
                                        ; (no 1 bit found), so we can branch on it.
    jnz     .done
    bsf     eax, edx                    ; else in the high half
    jz      .all_equal                  ; high half is 0 too: all 64 frames equal
    add     eax, 32                     ; index in the high half -> index in 64 bits
    jmp     .done
.all_equal:
    mov     eax, 64
.done:
    MW_LEAVE

; uint32_t mw_bits_popcount(uint64_t v)
;   After MW_ENTER: [ebp+8] = v low, [ebp+12] = high.
;   Count each half with the helper and add the two counts.
MW_FUNCTION mw_bits_popcount
    MW_ENTER
    mov     eax, [ebp + 8]
    call    popcount32                  ; eax = 1 bits in the low half
    mov     edx, eax                    ; keep it in edx (the helper does not touch edx)
    mov     eax, [ebp + 12]
    call    popcount32                  ; eax = 1 bits in the high half
    add     eax, edx                    ; total, 0..64
    MW_LEAVE

; Private helper, register arguments: EAX = h in, EAX = count out; clobbers ECX.
;   Not exported (no MW_FUNCTION), so it does not have to follow cdecl: the ABI
;   allows private helpers inside one module to pass arguments in registers.
popcount32:
    mov     ecx, eax
    shr     ecx, 1
    and     ecx, 0x55555555
    sub     eax, ecx                    ; 2-bit counts
                                        ; (each pair "ab" becomes a+b: 2a+b - a = a+b)
    mov     ecx, eax
    shr     ecx, 2
    and     ecx, 0x33333333
    and     eax, 0x33333333
    add     eax, ecx                    ; 4-bit counts (add neighbouring pairs)
    mov     ecx, eax
    shr     ecx, 4
    add     eax, ecx
    and     eax, 0x0F0F0F0F             ; 8-bit counts (add neighbouring nibbles)
    imul    eax, eax, 0x01010101        ; sum of the bytes in the top byte
    shr     eax, 24                     ; bring the top byte down: the count
    ret

MW_NOEXEC_STACK                         ; Linux: mark the stack non-executable
