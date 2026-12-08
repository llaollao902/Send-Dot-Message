; =============================================================================
; morse_table.asm  --  the Morse table and everything built on it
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
MAX_ELEMENTS equ 8
MAX_CODE equ (1 << (MAX_ELEMENTS + 1)) - 1

%macro ENTRY 2
    db %1
%%pattern:
    db %2
    times REC_SIZE - 1 - ($ - %%pattern) db 0
%endmacro

MW_RODATA
morse_table:
    ENTRY 'A', ".-"
    ENTRY 'B', "-..."
    ENTRY 'C', "-.-."
    ENTRY 'D', "-.."
    ENTRY 'E', "."
    ENTRY 'F', "..-."
    ENTRY 'G', "--."
    ENTRY 'H', "...."
    ENTRY 'I', ".."
    ENTRY 'J', ".---"
    ENTRY 'K', "-.-"
    ENTRY 'L', ".-.."
    ENTRY 'M', "--"
    ENTRY 'N', "-."
    ENTRY 'O', "---"
    ENTRY 'P', ".--."
    ENTRY 'Q', "--.-"
    ENTRY 'R', ".-."
    ENTRY 'S', "..."
    ENTRY 'T', "-"
    ENTRY 'U', "..-"
    ENTRY 'V', "...-"
    ENTRY 'W', ".--"
    ENTRY 'X', "-..-"
    ENTRY 'Y', "-.--"
    ENTRY 'Z', "--.."
    ENTRY '0', "-----"
    ENTRY '1', ".----"
    ENTRY '2', "..---"
    ENTRY '3', "...--"
    ENTRY '4', "....-"
    ENTRY '5', "....."
    ENTRY '6', "-...."
    ENTRY '7', "--..."
    ENTRY '8', "---.."
    ENTRY '9', "----."
    ENTRY '.', ".-.-.-"
    ENTRY ',', "--..--"
    ENTRY '?', "..--.."
    ENTRY "'", ".----."
    ENTRY '!', "-.-.--"
    ENTRY '/', "-..-."
    ENTRY '(', "-.--."
    ENTRY ')', "-.--.-"
    ENTRY '&', ".-..."
    ENTRY ':', "---..."
    ENTRY ';', "-.-.-."
    ENTRY '=', "-...-"
    ENTRY '+', ".-.-."
    ENTRY '-', "-....-"
    ENTRY '_', "..--.-"
    ENTRY '"', ".-..-."
    ENTRY '$', "...-..-"
    ENTRY '@', ".--.-."
MORSE_COUNT equ ($ - morse_table) / REC_SIZE

hex_digits: db "0123456789ABCDEF"

section .bss
by_char: resq 256          ; char -> address of its pattern string (0 = none)
by_code: resb MAX_CODE + 1 ; packed pattern -> character (0 = none)
ready:   resb 1            ; 1 once the two arrays above are built

section .text

MW_GLOBAL mw_morse_init
MW_GLOBAL mw_morse_count
MW_GLOBAL mw_morse_record
MW_GLOBAL mw_morse_pattern
MW_GLOBAL mw_morse_pattern_i
MW_GLOBAL mw_morse_char
MW_GLOBAL mw_pack_pattern
MW_GLOBAL mw_pack_pattern_rec
MW_GLOBAL mw_unpack_pattern
MW_GLOBAL mw_format_binary
MW_GLOBAL mw_format_hex

; Enter an internal routine with the usual 16-byte call-site stack alignment.
%macro CALL_INTERNAL 1
    MW_ENTER
    sub     rsp, 8
    call    %1
    add     rsp, 8
    MW_LEAVE
%endmacro

; int mw_morse_init(void)
;   Build by_char and by_code from the table (once; check `ready`).
;   For every record: by_char[c] = address of its pattern (letters: lower case too);
;   by_code[pack(pattern)] = c.   Returns the number of entries.
mw_morse_init:
    CALL_INTERNAL mw_morse_init_i

mw_morse_init_i:
    cmp     byte [ready], 0
    jne     .done

    push    rbx
    push    r12
    push    r13
    lea     rbx, [morse_table]
    mov     r12d, MORSE_COUNT
.record:
    movzx   r13d, byte [rbx]
    lea     rdi, [rbx + 1]
    lea     rdx, [by_char]
    mov     [rdx + r13*8], rdi
    cmp     r13d, 'A'
    jb      .length
    cmp     r13d, 'Z'
    ja      .length
    lea     eax, [r13 + 'a' - 'A']
    mov     [rdx + rax*8], rdi

.length:
    xor     esi, esi
.length_loop:
    cmp     byte [rdi + rsi], 0
    je      .store_code
    inc     esi
    jmp     .length_loop
.store_code:
    call    mw_pack_pattern_i
    lea     rdx, [by_code]
    mov     [rdx + rax], r13b
    add     rbx, REC_SIZE
    dec     r12d
    jnz     .record

    mov     byte [ready], 1
    pop     r13
    pop     r12
    pop     rbx
.done:
    mov     eax, MORSE_COUNT
    ret

; int mw_morse_count(void)           number of table entries
mw_morse_count:
    mov     eax, MORSE_COUNT
    ret

; const char *mw_morse_record(size_t index)
;   Address of record `index` = morse_table + index * REC_SIZE, or 0 if index >= count.
;   (byte 0 = the character, bytes 1.. = the pattern)
mw_morse_record:
    MW_ENTER
    xor     eax, eax
    cmp     rdi, MORSE_COUNT
    jae     .done
    imul    rdi, REC_SIZE
    lea     rax, [morse_table]
    add     rax, rdi
.done:
    MW_LEAVE

; const char *mw_morse_pattern(int ch)
;   Pattern string for a character (".-" for 'A' or 'a'), or 0 if it has none.
;   Reject ch > 255 (an unsigned compare also catches negatives), make sure the
;   table is initialised, then return by_char[ch].
mw_morse_pattern:
    CALL_INTERNAL mw_morse_pattern_i

mw_morse_pattern_i:
    xor     eax, eax
    cmp     edi, 255
    ja      .done
    push    rbx
    mov     ebx, edi
    call    mw_morse_init_i
    lea     rdx, [by_char]
    mov     rax, [rdx + rbx*8]
    pop     rbx
.done:
    ret

; int mw_morse_char(const char *pattern, size_t len)
;   The character for a pattern (".-" -> 'A'), or 0.  len must be 1..8.
;   Pack the pattern (use the RECURSIVE packer), then return by_code[code].
mw_morse_char:
    CALL_INTERNAL mw_morse_char_i

mw_morse_char_i:
    push    rbx
    call    mw_pack_pattern_rec_i
    test    eax, eax
    jz      .done
    mov     ebx, eax
    call    mw_morse_init_i
    lea     rdx, [by_code]
    movzx   eax, byte [rdx + rbx]
.done:
    pop     rbx
    ret

; uint32_t mw_pack_pattern(const char *s, size_t len)          ITERATIVE
;   code = 1; for each symbol: code = code*2 + (symbol == '-').
;   Any other symbol, len == 0 or len > 8: return 0.
mw_pack_pattern:
    CALL_INTERNAL mw_pack_pattern_i

mw_pack_pattern_i:
    test    rdi, rdi
    jz      .invalid
    test    rsi, rsi
    jz      .invalid
    cmp     rsi, MAX_ELEMENTS
    ja      .invalid

    mov     eax, 1
.next:
    shl     eax, 1
    mov     dl, [rdi]
    cmp     dl, '.'
    je      .advance
    cmp     dl, '-'
    jne     .invalid
    or      eax, 1
.advance:
    inc     rdi
    dec     rsi
    jnz     .next
    ret
.invalid:
    xor     eax, eax
    ret

; uint32_t mw_pack_pattern_rec(const char *s, size_t len)      RECURSIVE
;   pack(s, 0) = 1;  pack(s, n) = pack(s, n-1) * 2 + (s[n-1] == '-').
;   Push what you need to keep (callee-saved RBX is handy), call yourself with
;   len-1, then use the result.  Same answers as mw_pack_pattern, including 0.
mw_pack_pattern_rec:
    CALL_INTERNAL mw_pack_pattern_rec_i

mw_pack_pattern_rec_i:
    xor     eax, eax
    test    rdi, rdi
    jz      .done
    test    rsi, rsi
    jz      .done
    cmp     rsi, MAX_ELEMENTS
    ja      .done
    jmp     pack_prefix
.done:
    ret

; The empty prefix contributes the marker. The public packer rejects empty input.
pack_prefix:
    test    rsi, rsi
    jz      .marker
    push    rbx
    dec     rsi
    mov     bl, [rdi + rsi]
    call    pack_prefix
    shl     eax, 1
    jz      .done                       ; an invalid prefix must stay invalid
    cmp     bl, '.'
    je      .done
    cmp     bl, '-'
    jne     .invalid
    or      eax, 1
.done:
    pop     rbx
    ret
.invalid:
    xor     eax, eax
    jmp     .done
.marker:
    mov     eax, 1
    ret

; size_t mw_unpack_pattern(uint32_t code, char *out)
;   Inverse of the packer: write the pattern text and a NUL to out (9 bytes), return
;   its length.  Code outside 2..511: write "" and return 0.
;   Hint: BSR finds the marker bit; BT tests each lower bit in turn.
mw_unpack_pattern:
    MW_ENTER
    xor     eax, eax
    cmp     edi, 2
    jb      .terminate
    cmp     edi, MAX_CODE
    ja      .terminate

    bsr     ecx, edi
.next:
    dec     ecx
    mov     dl, '.'
    bt      edi, ecx
    jnc     .store
    mov     dl, '-'
.store:
    mov     [rsi + rax], dl
    inc     eax
    test    ecx, ecx
    jnz     .next
.terminate:
    mov     byte [rsi + rax], 0
    MW_LEAVE

; size_t mw_format_binary(uint32_t value, size_t nbits, char *out)
;   The lowest `nbits` bits of value as '0'/'1' characters, most significant first,
;   then a NUL.  Returns nbits. Fill from right to left, zero-padding as needed.
mw_format_binary:
    MW_ENTER
    mov     rax, rsi
    mov     byte [rdx + rsi], 0
    test    rsi, rsi
    jz      .done
.next:
    dec     rsi
    mov     cl, '0'
    shr     edi, 1
    adc     cl, 0
    mov     [rdx + rsi], cl
    test    rsi, rsi
    jnz     .next
.done:
    MW_LEAVE

; size_t mw_format_hex(uint32_t value, size_t ndigits, char *out)
;   The lowest `ndigits` hex digits (upper case, e.g. "01AF") then a NUL.
;   Returns ndigits.  Hint: shift right 4 bits at a time, AND 15, index the
;   string "0123456789ABCDEF".
mw_format_hex:
    MW_ENTER
    mov     rax, rsi
    mov     byte [rdx + rsi], 0
    test    rsi, rsi
    jz      .done
    lea     r8, [hex_digits]
.next:
    dec     rsi
    mov     ecx, edi
    and     ecx, 15
    mov     cl, [r8 + rcx]
    mov     [rdx + rsi], cl
    shr     edi, 4
    test    rsi, rsi
    jnz     .next
.done:
    MW_LEAVE

MW_NOEXEC_STACK
