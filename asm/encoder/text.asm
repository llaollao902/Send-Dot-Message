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
; =============================================================================

%include "mw_abi.inc"

section .text

; size_t mw_morse_encode_asm(const char *text, char *out, size_t cap, size_t *skipped)
;   After MW_ENTER: text at [ebp+8], out at [ebp+12], cap at [ebp+16],
;   and skipped (may be NULL) at [ebp+20].
MW_FUNCTION mw_morse_encode_asm
    MW_ENTER
    xor     eax, eax                    ; TODO
    MW_LEAVE

MW_NOEXEC_STACK
