; =============================================================================
; timeline.asm  --  Morse notation -> list of beeps and silences        [STARTER]
; =============================================================================
;
; SYLLABUS TOPICS:  arrays (records), strings, control structures (a switch as a
;                   compare chain), numbers
;
; Record (8 bytes, see mw_run_t in include/asm_interface.h):
;       uint32 tone   1 = beep, 0 = silence
;       uint32 units  length in Morse units
;
; mw_notation_to_runs(".- / -", runs, &beeps)
;     dot = beep 1 unit, dash = beep 3 units
;     silence between the beeps of one letter  : 1 unit
;     a ' ' (between letters) makes the NEXT silence 3 units
;     a '/' (between words)   makes the NEXT silence 7 units
;     a silence is written only when a beep follows it (nothing leading/trailing)
;
; C EQUIVALENT
;       gap = 1;
;       for (; *s; s++) switch (*s) {
;           case '.': case '-':
;               if (have_beep) runs[k++] = (run){0, gap};
;               runs[k++] = (run){1, *s == '.' ? 1 : 3};
;               have_beep = 1; beeps++; gap = 1;      break;
;           case ' ': if (gap < 3) gap = 3;           break;
;           case '/': gap = 7;                        break;
;           default:                                  break;
;       }
; =============================================================================

%include "mw_abi.inc"

section .text

MW_GLOBAL mw_notation_to_runs
MW_GLOBAL mw_runs_total_units

; size_t mw_notation_to_runs(const char *notation, mw_run_t *runs, size_t *beeps)
;   Returns the number of records written; *beeps (may be NULL) = number of beeps.
;   `runs` has room for 2 * strlen(notation) records.
mw_notation_to_runs:
    MW_ENTER
    xor     eax, eax                    ; TODO
    MW_LEAVE

; size_t mw_runs_total_units(const mw_run_t *runs, size_t n)
;   Sum of the `units` fields of n records.  Address of runs[i].units:
;   [rdi + rcx*8 + 4]  (base + scaled index + displacement: indirect addressing)
mw_runs_total_units:
    MW_ENTER
    xor     eax, eax                    ; TODO
    MW_LEAVE

MW_NOEXEC_STACK
