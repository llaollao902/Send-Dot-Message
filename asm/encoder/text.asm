; =============================================================================
; text.asm  --  text -> Morse notation                                  [STARTER]
; =============================================================================
;
; SYLLABUS TOPICS:  control structures (while / if-else / break), strings,
;                   boolean operations (flag bits), multi-module programs
;
; mw_morse_encode_asm("SOS HI", out, cap, &skipped)  ->  "... --- ... / .... .."
;
; RULES
;   * letters of a word are separated by ONE space, words by " / "
;   * white space (space, tab, LF, CR) only marks a word gap, and only after a letter
;     (leading white space produces nothing; trailing white space too)
;   * a character without Morse code is counted in *skipped and left out
;   * the output is NUL-terminated and never longer than cap-1 characters:
;     stop (break) when the next piece would not fit.  cap == 0: write nothing, return 0
;
; C EQUIVALENT
;       while (*text) {
;           c = *text++;
;           if (c is ' ' '\t' '\n' '\r') { if (have_letter) word_gap = 1; continue; }
;           p = mw_morse_pattern(c);                  // from morse_table.asm
;           if (!p) { skipped++; continue; }
;           sep = !have_letter ? 0 : word_gap ? 3 : 1;
;           if (out + strlen(p) + sep + 1 > end) break;
;           write " / " or " " if needed, then copy p        // REP MOVSB
;           have_letter = 1; word_gap = 0;
;       }
;       *out = 0;  return out - start;
;
; HINTS
;   * Keep have_letter / word_gap as two bits of ONE register (boolean operations).
;   * You call another routine here, so keep your variables in callee-saved
;     registers (EBX, ESI, EDI) or stack locals. Save and restore any of those
;     registers you use. Declare `extern MW_SYMBOL(mw_morse_pattern_i)` and
;     call it with the character on the stack, using cdecl.
;
; REGISTER / STACK PLAN (32-bit cdecl: only EBX ESI EDI are free callee-saved)
;   EBX = flags (FLAG_LETTER / FLAG_GAP)      ESI = text (moves forward)
;   EDI = out  (moves forward as we write)    EAX ECX EDX = scratch
;   [ebp-16] = start of out      [ebp-20] = end (start + cap - 1)
;   [ebp-24] = skipped counter   [ebp-28] = p (pattern of the current letter)
; =============================================================================

%include "mw_abi.inc"

extern MW_SYMBOL(mw_morse_pattern_i)    ; const char *mw_morse_pattern_i(int c), cdecl

; Bits of the flag register (EBX).  Both flags live in ONE register.
FLAG_LETTER equ 1               ; bit 0: at least one letter has been written
FLAG_GAP    equ 2               ; bit 1: white space seen since the last letter

section .text

; size_t mw_morse_encode_asm(const char *text, char *out, size_t cap, size_t *skipped)
;   After MW_ENTER: text at [ebp+8], out at [ebp+12], cap at [ebp+16],
;   and skipped (may be NULL) at [ebp+20].
MW_FUNCTION mw_morse_encode_asm
    MW_ENTER
    xor     eax, eax                    ; return value for the cap == 0 case
    cmp     dword [ebp + 16], 0
    jne     .start
    MW_LEAVE                            ; cap == 0: write nothing, return 0

.start:
    push    ebx                         ; save the callee-saved registers we use
    push    esi
    push    edi
    sub     esp, 24                     ; locals at [ebp-16] .. [ebp-28]

    mov     esi, [ebp + 8]              ; ESI = text
    mov     edi, [ebp + 12]             ; EDI = out (moves forward as we write)
    mov     [ebp - 16], edi             ; start of out
    mov     eax, edi
    add     eax, [ebp + 16]
    dec     eax                         ; start + cap - 1 (the NUL goes at most here)
    mov     [ebp - 20], eax             ; end
    mov     dword [ebp - 24], 0         ; skipped = 0
    xor     ebx, ebx                    ; have_letter = 0, word_gap = 0

.next:                                  ; while (*text)
    movzx   eax, byte [esi]             ; c = *text
    test    eax, eax
    jz      .done                       ; NUL: end of the text
    inc     esi                         ; text++

    cmp     eax, ' '                    ; is c white space?  (space, tab, LF, CR)
    je      .white
    cmp     eax, 9
    je      .white
    cmp     eax, 10
    je      .white
    cmp     eax, 13
    je      .white

    push    eax                         ; cdecl: the character is the only argument
    call    MW_SYMBOL(mw_morse_pattern_i) ; p = pattern of c, or 0 (clobbers EAX ECX EDX)
    add     esp, 4                      ; caller removes the argument
    test    eax, eax
    jz      .skip                       ; no Morse code for this character

    mov     [ebp - 28], eax             ; remember p (the copy below needs it in ESI)
    xor     ecx, ecx                    ; ECX = strlen(p)
.strlen:
    cmp     byte [eax + ecx], 0
    je      .have_len
    inc     ecx
    jmp     .strlen
.have_len:

    xor     edx, edx                    ; EDX = sep: 0 = none (first letter)
    test    ebx, FLAG_LETTER
    jz      .fit                        ; no letter yet: sep stays 0
    mov     edx, 1                      ; after a letter: a single space ...
    test    ebx, FLAG_GAP
    jz      .fit
    mov     edx, 3                      ; ... or " / " if white space came in between

.fit:                                   ; does out + len + sep fit below the end?
    lea     eax, [edi + ecx]            ; (same as out + len + sep + 1 > end in the C code)
    add     eax, edx
    cmp     eax, [ebp - 20]
    ja      .done                       ; would not fit: break

    test    edx, edx                    ; write the separator, if any
    jz      .copy
    cmp     edx, 3
    je      .wordsep
    mov     byte [edi], ' '             ; letter gap: " "
    inc     edi
    jmp     .copy
.wordsep:
    mov     byte [edi], ' '             ; word gap: " / "
    mov     byte [edi + 1], '/'
    mov     byte [edi + 2], ' '
    add     edi, 3

.copy:
    push    esi                         ; keep the text pointer while ESI is the source
    mov     esi, [ebp - 28]             ; REP MOVSB: ESI = p, EDI = out, ECX = len
    rep movsb                           ; (direction flag is always clear)
    pop     esi                         ; EDI has moved past the pattern
    mov     ebx, FLAG_LETTER            ; have_letter = 1, word_gap = 0 (one write sets both)
    jmp     .next

.skip:
    inc     dword [ebp - 24]            ; skipped++
    jmp     .next

.white:
    test    ebx, FLAG_LETTER            ; white space only counts after a letter
    jz      .next
    or      ebx, FLAG_GAP               ; word_gap = 1
    jmp     .next

.done:
    mov     byte [edi], 0               ; *out = 0
    mov     eax, edi
    sub     eax, [ebp - 16]             ; return out - start

    mov     ecx, [ebp + 20]             ; the `skipped` pointer
    test    ecx, ecx
    jz      .restore                    ; NULL: caller does not want the count
    mov     edx, [ebp - 24]
    mov     [ecx], edx                  ; *skipped = number of skipped characters
.restore:
    lea     esp, [ebp - 12]             ; drop the locals
    pop     edi                         ; restore in reverse order
    pop     esi
    pop     ebx
    MW_LEAVE

MW_NOEXEC_STACK