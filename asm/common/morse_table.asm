; =============================================================================
; morse_table.asm  --  the Morse table and everything built on it      [STARTER]
; =============================================================================
;
; SYLLABUS TOPICS:  number systems, arrays, strings, indirect addressing,
;                   bit operations (BSR, BT), the stack, recursion
;
; WHAT THIS FILE DOES (when finished)
;   * holds the Morse table as DATA: an array of fixed-size records
;   * builds two lookup arrays from it:   by_char[256]  char    -> pattern address
;                                         by_code[512]  number  -> char
;   * converts a pattern like ".-.." to a number and back (iterative AND recursive)
;   * formats numbers as binary / hex text (used by the Morse chart screen)
;
; THE NUMBER FOR A PATTERN
;   dot = 0, dash = 1, with a leading 1 as a marker so ".", "..", "..." differ:
;       "."  -> 0b10   = 2         ".-" -> 0b101  = 5         "-.-." -> 0b11010 = 26
;   Patterns have at most 8 symbols, so every code is in 2..511.
;
; TABLE RECORD (10 bytes):  1 byte character, then the pattern, NUL-padded to 9 bytes
;       'A', ".-", 0,0,0,0,0,0,0
;
; HOW TO WORK
;   1. Complete the table (54 entries: A-Z, 0-9, and  . , ? ' ! / ( ) & : ; = + - _ " $ @).
;      A NASM macro keeps it readable:   ENTRY 'A', ".-"
;   2. mw_pack_pattern (a loop), then mw_unpack_pattern, then the formatters.
;   3. mw_morse_init fills by_char / by_code; the lookups call it on first use.
;   4. mw_pack_pattern_rec: same result as mw_pack_pattern, but RECURSIVE
;      (hint: handle the last symbol AFTER the recursive call on the rest returns).
;
; Calling convention: see mw_abi.inc.  Suggested design: write the real work in
; internal routines named *_i (arguments already in RDI, RSI, RDX, RCX) and make
; each exported routine a thin shell:  MW_ENTER / call x_i / MW_LEAVE.
; =============================================================================

%include "mw_abi.inc"

REC_SIZE equ 10

MW_RODATA
morse_table:
    ; TODO: complete the table (only a few entries are here so the file assembles)
    db 'A', ".-",    0,0,0,0,0,0,0
    db 'B', "-...",  0,0,0,0,0
    db 'E', ".",     0,0,0,0,0,0,0,0
    db 'O', "---",   0,0,0,0,0,0
    db 'S', "...",   0,0,0,0,0,0
    db 'T', "-",     0,0,0,0,0,0,0,0
MORSE_COUNT equ 6          ; TODO: becomes 54

section .bss
by_char: resq 256          ; char -> address of its pattern string (0 = none)
by_code: resb 512          ; packed pattern -> character (0 = none)
ready:   resb 1            ; 1 once the two arrays above are built

section .text

MW_GLOBAL mw_morse_init
MW_GLOBAL mw_morse_count
MW_GLOBAL mw_morse_record
MW_GLOBAL mw_morse_pattern
MW_GLOBAL mw_morse_char
MW_GLOBAL mw_pack_pattern
MW_GLOBAL mw_pack_pattern_rec
MW_GLOBAL mw_unpack_pattern
MW_GLOBAL mw_format_binary
MW_GLOBAL mw_format_hex

; added wrapper
MW_GLOBAL mw_morse_pattern_i

; int mw_morse_init(void)
;   Build by_char and by_code from the table (once; check `ready`).
;   For every record: by_char[c] = address of its pattern (letters: lower case too);
;   by_code[pack(pattern)] = c.   Returns the number of entries.
mw_morse_init:
    MW_ENTER
    xor     eax, eax                    ; TODO
    MW_LEAVE

; int mw_morse_count(void)           number of table entries
mw_morse_count:
    mov     eax, MORSE_COUNT
    ret

; const char *mw_morse_record(size_t index)
;   Address of record `index` = morse_table + index * REC_SIZE, or 0 if index >= count.
;   (byte 0 = the character, bytes 1.. = the pattern)
mw_morse_record:
    MW_ENTER
    xor     eax, eax                    ; TODO
    MW_LEAVE

; const char *mw_morse_pattern(int ch)
;   Pattern string for a character (".-" for 'A' or 'a'), or 0 if it has none.
;   Reject ch > 255 (an unsigned compare also catches negatives), make sure the
;   table is initialised, then return by_char[ch].
mw_morse_pattern:
    MW_ENTER
    xor     eax, eax                    ; TODO
    MW_LEAVE

; int mw_morse_char(const char *pattern, size_t len)
;   The character for a pattern (".-" -> 'A'), or 0.  len must be 1..8.
;   Pack the pattern (use the RECURSIVE packer), then return by_code[code].
mw_morse_char:
    MW_ENTER
    xor     eax, eax                    ; TODO
    MW_LEAVE

; uint32_t mw_pack_pattern(const char *s, size_t len)          ITERATIVE
;   code = 1; for each symbol: code = code*2 + (symbol == '-').
;   Any other symbol, len == 0 or len > 8: return 0.
mw_pack_pattern:
    MW_ENTER
    xor     eax, eax                    ; TODO
    MW_LEAVE

; uint32_t mw_pack_pattern_rec(const char *s, size_t len)      RECURSIVE
;   pack(s, 0) = 1;  pack(s, n) = pack(s, n-1) * 2 + (s[n-1] == '-').
;   Push what you need to keep (callee-saved RBX is handy), call yourself with
;   len-1, then use the result.  Same answers as mw_pack_pattern, including 0.
mw_pack_pattern_rec:
    MW_ENTER
    xor     eax, eax                    ; TODO
    MW_LEAVE

; size_t mw_unpack_pattern(uint32_t code, char *out)
;   Inverse of the packer: write the pattern text and a NUL to out (9 bytes), return
;   its length.  Code outside 2..511: write "" and return 0.
;   Hint: BSR finds the marker bit; BT tests each lower bit in turn.
mw_unpack_pattern:
    MW_ENTER
    xor     eax, eax                    ; TODO
    MW_LEAVE

; size_t mw_format_binary(uint32_t value, size_t nbits, char *out)
;   The lowest `nbits` bits of value as '0'/'1' characters, most significant first,
;   then a NUL.  Returns nbits.  Hint: BT sets the carry flag to the tested bit;
;   ADC adds it:  mov al,'0' / bt edi,ecx / adc al,0
mw_format_binary:
    MW_ENTER
    xor     eax, eax                    ; TODO
    MW_LEAVE

; size_t mw_format_hex(uint32_t value, size_t ndigits, char *out)
;   The lowest `ndigits` hex digits (upper case, e.g. "01AF") then a NUL.
;   Returns ndigits.  Hint: shift right 4 bits at a time, AND 15, index the
;   string "0123456789ABCDEF".
mw_format_hex:
    MW_ENTER
    xor     eax, eax                    ; TODO
    MW_LEAVE


; internal: ch in EDI, returns pattern address (or 0) in RAX
mw_morse_pattern_i:
    xor     eax, eax            ; TODO: real logic goes here
    ret


MW_NOEXEC_STACK
