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
;     registers (RBX RBP R12-R15) and push/pop them.  Call the INTERNAL entry
;     point mw_morse_pattern_i (declare it `extern`; it takes the character in EDI).
; =============================================================================

%include "mw_abi.inc"

; Bits of the flag register (R15D).  Both flags live in ONE register.
FLAG_LETTER equ 1               ; bit 0: at least one letter has been written
FLAG_GAP    equ 2               ; bit 1: white space seen since the last letter

section .text

extern mw_morse_pattern_i       ; morse_table.asm: EDI = char -> RAX = pattern or 0

MW_GLOBAL mw_morse_encode_asm

; size_t mw_morse_encode_asm(const char *text, char *out, size_t cap, size_t *skipped)
;   RDI = text   RSI = out   RDX = cap   RCX = skipped (may be NULL)
;
; Register plan (all callee-saved, because mw_morse_pattern_i is called in the loop):
;   RBX = read pointer in text          RBP = write pointer in out
;   R12 = last position the output may reach (start + cap - 1; room for the NUL)
;   R13 = number of skipped characters  R14 = start of out (for the return value)
;   R15 = flags (FLAG_LETTER, FLAG_GAP)
;   [rsp] = the `skipped` pointer, kept on the stack
mw_morse_encode_asm:
    MW_ENTER
    xor     eax, eax                    ; return value for the cap == 0 case
    test    rdx, rdx
    jnz     .start
    MW_LEAVE                            ; cap == 0: write nothing, return 0

.start:
    push    rbx                         ; save the callee-saved registers we use
    push    rbp
    push    r12
    push    r13
    push    r14
    push    r15
    push    rcx                         ; keep the `skipped` pointer on the stack

    mov     rbx, rdi                    ; RBX = text
    mov     rbp, rsi                    ; RBP = out (moves forward as we write)
    mov     r14, rsi                    ; R14 = start of out
    lea     r12, [rsi + rdx - 1]        ; R12 = start + cap - 1 (the NUL goes at most here)
    xor     r13d, r13d                  ; skipped = 0
    xor     r15d, r15d                  ; have_letter = 0, word_gap = 0

.next:                                  ; while (*text)
    movzx   edi, byte [rbx]             ; c = *text
    test    edi, edi
    jz      .done                       ; NUL: end of the text
    inc     rbx                         ; text++

    cmp     edi, ' '                    ; is c white space?  (space, tab, LF, CR)
    je      .white
    cmp     edi, 9
    je      .white
    cmp     edi, 10
    je      .white
    cmp     edi, 13
    je      .white

    call    mw_morse_pattern_i          ; p = pattern of EDI, or 0 (clobbers RDI RSI RCX RDX ...)
    test    rax, rax
    jz      .skip                       ; no Morse code for this character

    mov     rsi, rax                    ; RSI = p (source of the later copy)
    xor     ecx, ecx                    ; RCX = strlen(p)
.strlen:
    cmp     byte [rsi + rcx], 0
    je      .have_len
    inc     rcx
    jmp     .strlen
.have_len:

    xor     edx, edx                    ; EDX = sep: 0 = none (first letter)
    test    r15d, FLAG_LETTER
    jz      .fit                        ; no letter yet: sep stays 0
    mov     edx, 1                      ; after a letter: a single space ...
    test    r15d, FLAG_GAP
    jz      .fit
    mov     edx, 3                      ; ... or " / " if white space came in between

.fit:                                   ; does out + len + sep fit below the end?
    lea     rax, [rbp + rcx]            ; (same as out + len + sep + 1 > end in the C code)
    add     rax, rdx
    cmp     rax, r12
    ja      .done                       ; would not fit: break

    test    edx, edx                    ; write the separator, if any
    jz      .copy
    cmp     edx, 3
    je      .wordsep
    mov     byte [rbp], ' '             ; letter gap: " "
    inc     rbp
    jmp     .copy
.wordsep:
    mov     byte [rbp], ' '             ; word gap: " / "
    mov     byte [rbp + 1], '/'
    mov     byte [rbp + 2], ' '
    add     rbp, 3

.copy:
    mov     rdi, rbp                    ; REP MOVSB: RSI = p, RDI = out, RCX = len
    rep movsb                           ; (direction flag is always clear)
    mov     rbp, rdi                    ; out has moved past the pattern
    mov     r15d, FLAG_LETTER           ; have_letter = 1, word_gap = 0 (one write sets both)
    jmp     .next

.skip:
    inc     r13                         ; skipped++
    jmp     .next

.white:
    test    r15d, FLAG_LETTER           ; white space only counts after a letter
    jz      .next
    or      r15d, FLAG_GAP              ; word_gap = 1
    jmp     .next

.done:
    mov     byte [rbp], 0               ; *out = 0
    mov     rax, rbp
    sub     rax, r14                    ; return out - start

    pop     rcx                         ; the saved `skipped` pointer
    test    rcx, rcx
    jz      .restore                    ; NULL: caller does not want the count
    mov     [rcx], r13                  ; *skipped = number of skipped characters
.restore:
    pop     r15                         ; restore in reverse order
    pop     r14
    pop     r13
    pop     r12
    pop     rbp
    pop     rbx
    MW_LEAVE

MW_NOEXEC_STACK