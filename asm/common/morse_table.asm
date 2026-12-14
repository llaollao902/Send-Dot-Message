; =============================================================================
; morse_table.asm  --  the Morse table and everything built on it
; =============================================================================
;
; SYLLABUS TOPICS:  number systems, arrays, strings, indirect addressing,
;                   bit operations (BSR, BT), the stack, recursion
;
; WHAT THIS FILE DOES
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
; The table contains 54 entries: A-Z, 0-9, and 18 punctuation marks.
; Lookups initialize the indexes on first use. Reverse lookup uses the
; recursive packer, which appends each final symbol as the calls return.
; See mw_abi.inc for the C entry points and internal calling convention.
; =============================================================================

%include "mw_abi.inc"

REC_SIZE equ 10
%define MAX_ELEMENTS 8
MAX_CODE equ (1 << (MAX_ELEMENTS + 1)) - 1

%macro ENTRY 2
    %strlen %%length %2
    %if %%length < 1 || %%length > MAX_ELEMENTS
        %error "Morse ENTRY pattern must contain 1 to 8 symbols"
    %else
        db %1, %2
        times REC_SIZE - 1 - %%length db 0
    %endif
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
by_char: resd 256          ; char -> address of its pattern string (0 = none)
by_code: resb MAX_CODE + 1 ; packed pattern -> character (0 = none)
ready:   resb 1            ; 1 once the two arrays above are built

section .text

; Load a data address relative to the current instruction, keeping ELF PIE
; and Windows relocation support with the same source.
%macro MORSE_ADDRESS 1
    call    morse_get_pc
%%base:
    lea     eax, [eax + %1 - %%base]
%endmacro

morse_get_pc:
    mov     eax, [esp]
    ret

; added wrapper
MW_GLOBAL mw_morse_pattern_i

; int mw_morse_init(void)
;   Build by_char and by_code once. Each record contributes a character
;   (including a lowercase alias for letters) and a packed pattern.
MW_FUNCTION mw_morse_init
morse_init:
    MORSE_ADDRESS by_char
    cmp     byte [eax + ready - by_char], 0
    jne     .done

    push    ebx
    push    esi
    push    edi
    mov     edi, eax
    MORSE_ADDRESS morse_table
    mov     ebx, eax
    add     eax, MORSE_COUNT * REC_SIZE
    push    eax                         ; address just past the final record
.record:
    movzx   esi, byte [ebx]
    lea     ecx, [ebx + 1]
    mov     [edi + esi*4], ecx
    cmp     esi, 'A'
    jb      .length
    cmp     esi, 'Z'
    ja      .length
    mov     [edi + esi*4 + ('a' - 'A')*4], ecx

.length:
    xor     edx, edx
.length_loop:
    cmp     byte [ecx + edx], 0
    je      .store_code
    inc     edx
    jmp     .length_loop
.store_code:
    call    pack_pattern
    mov     edx, esi
    mov     [edi + eax + by_code - by_char], dl
    add     ebx, REC_SIZE
    cmp     ebx, [esp]
    jne     .record

    mov     byte [edi + ready - by_char], 1
    add     esp, 4
    pop     edi
    pop     esi
    pop     ebx
.done:
    mov     eax, MORSE_COUNT
    ret

; int mw_morse_count(void)           number of table entries
MW_FUNCTION mw_morse_count
    mov     eax, MORSE_COUNT
    ret

; const char *mw_morse_record(size_t index)
;   Address of the record, or NULL if index >= count.
;   Byte 0 is the character, followed by its NUL-terminated pattern.
MW_FUNCTION mw_morse_record
    mov     ecx, [esp + 4]
    xor     eax, eax
    cmp     ecx, MORSE_COUNT
    jae     .done
    imul    ecx, REC_SIZE
    MORSE_ADDRESS morse_table
    add     eax, ecx
.done:
    ret

; const char *mw_morse_pattern(int ch)
;   Reject ch outside 0..255, then look up its pattern in the initialized table.
;   The encoder's internal entry point uses the same stack argument.
MW_FUNCTION mw_morse_pattern
MW_FUNCTION mw_morse_pattern_i
    mov     ecx, [esp + 4]
    xor     eax, eax
    cmp     ecx, 255
    ja      .done
    push    ebx
    mov     ebx, ecx
    call    morse_init
    MORSE_ADDRESS by_char
    mov     eax, [eax + ebx*4]
    pop     ebx
.done:
    ret

; int mw_morse_char(const char *pattern, size_t len)
;   Pack with the recursive packer, then return by_code[code] or 0.
MW_FUNCTION mw_morse_char
    mov     ecx, [esp + 4]
    mov     edx, [esp + 8]
    call    pack_pattern_rec
    test    eax, eax
    jz      .done
    push    ebx
    mov     ebx, eax
    call    morse_init
    MORSE_ADDRESS by_code
    movzx   eax, byte [eax + ebx]
    pop     ebx
.done:
    ret

; uint32_t mw_pack_pattern(const char *s, size_t len)          ITERATIVE
;   code = 1; for each symbol: code = code*2 + (symbol == '-').
;   Any other symbol, len == 0 or len > 8: return 0.
MW_FUNCTION mw_pack_pattern
    mov     ecx, [esp + 4]
    mov     edx, [esp + 8]
pack_pattern:                           ; ECX = s, EDX = len
    test    ecx, ecx
    jz      .invalid
    test    edx, edx
    jz      .invalid
    cmp     edx, MAX_ELEMENTS
    ja      .invalid

    mov     eax, 1
.next:
    shl     eax, 1
    cmp     byte [ecx], '.'
    je      .advance
    cmp     byte [ecx], '-'
    jne     .invalid
    or      eax, 1
.advance:
    inc     ecx
    dec     edx
    jnz     .next
    ret
.invalid:
    xor     eax, eax
    ret

; uint32_t mw_pack_pattern_rec(const char *s, size_t len)      RECURSIVE
;   pack(s, 0) = 1;  pack(s, n) = pack(s, n-1) * 2 + (s[n-1] == '-').
;   Save the final symbol across the recursive call and append it on return.
MW_FUNCTION mw_pack_pattern_rec
    mov     ecx, [esp + 4]
    mov     edx, [esp + 8]
pack_pattern_rec:                       ; ECX = s, EDX = len
    xor     eax, eax
    test    ecx, ecx
    jz      .done
    test    edx, edx
    jz      .done
    cmp     edx, MAX_ELEMENTS
    ja      .done
    jmp     pack_prefix
.done:
    ret

; The empty prefix contributes the marker. The public packer rejects empty input.
pack_prefix:
    test    edx, edx
    jz      .marker
    push    ebx
    dec     edx
    mov     bl, [ecx + edx]
    call    pack_prefix
    shl     eax, 1
    jz      .done                       ; an invalid prefix must stay invalid
    cmp     bl, '.'
    je      .done
    cmp     bl, '-'
    jne     .invalid
    or      eax, 1
.done:
    pop     ebx
    ret
.invalid:
    xor     eax, eax
    jmp     .done
.marker:
    mov     eax, 1
    ret

; size_t mw_unpack_pattern(uint32_t code, char *out)
;   Inverse of the packer: write the pattern text and a NUL to out (9 bytes), return
;   its length. Code outside 2..511: write "" and return 0.
;   BSR finds the marker bit; BT tests each lower bit in turn.
MW_FUNCTION mw_unpack_pattern
    mov     edx, [esp + 4]
    mov     ecx, [esp + 8]
    push    esi
    push    edi
    mov     esi, edx
    mov     edi, ecx
    xor     eax, eax
    cmp     esi, 2
    jb      .terminate
    cmp     esi, MAX_CODE
    ja      .terminate

    bsr     ecx, esi
.next:
    dec     ecx
    mov     dl, '.'
    bt      esi, ecx
    jnc     .store
    mov     dl, '-'
.store:
    mov     [edi + eax], dl
    inc     eax
    test    ecx, ecx
    jnz     .next
.terminate:
    mov     byte [edi + eax], 0
    pop     edi
    pop     esi
    ret

; size_t mw_format_binary(uint32_t value, size_t nbits, char *out)
;   Fill from right to left, zero-padding as needed. Return nbits.
MW_FUNCTION mw_format_binary
    MW_ENTER
    push    ebx
    mov     ebx, [ebp + 8]
    mov     eax, [ebp + 12]
    mov     edx, [ebp + 16]
    mov     byte [edx + eax], 0
    test    eax, eax
    jz      .done
.next:
    dec     eax
    mov     cl, '0'
    shr     ebx, 1
    adc     cl, 0
    mov     [edx + eax], cl
    test    eax, eax
    jnz     .next
.done:
    mov     eax, [ebp + 12]
    pop     ebx
    MW_LEAVE

; size_t mw_format_hex(uint32_t value, size_t ndigits, char *out)
;   Fill from right to left using uppercase digits. Return ndigits.
MW_FUNCTION mw_format_hex
    MW_ENTER
    push    ebx
    push    esi
    mov     ebx, [ebp + 8]
    mov     esi, [ebp + 12]
    mov     edx, [ebp + 16]
    mov     byte [edx + esi], 0
    test    esi, esi
    jz      .done
    MORSE_ADDRESS hex_digits
.next:
    dec     esi
    mov     ecx, ebx
    and     ecx, 15
    mov     cl, [eax + ecx]
    mov     [edx + esi], cl
    shr     ebx, 4
    test    esi, esi
    jnz     .next
.done:
    mov     eax, [ebp + 12]
    pop     esi
    pop     ebx
    MW_LEAVE


; internal: ch in EDI, returns pattern address (or 0) in RAX
mw_morse_pattern_i:
    xor     eax, eax            ; TODO: real logic goes here
    ret


MW_NOEXEC_STACK
