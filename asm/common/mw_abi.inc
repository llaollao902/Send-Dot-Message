; Shared 32-bit x86 C ABI for Linux (ELF) and MinGW Windows (COFF).
;
; Both use cdecl. Arguments are pushed right to left and the caller removes
; them. At entry, the first argument is at [esp+4], after the return address.
; After MW_ENTER, argument slots 1-4 are [ebp+8], [ebp+12], [ebp+16], [ebp+20].
; A 64-bit argument occupies two slots, low dword first.
;
; EAX, ECX, EDX and flags are caller-saved. Preserve EBX, ESI, EDI and EBP
; when used. Return integers and pointers in EAX, or uint64_t in EDX:EAX.
; Leave the direction flag clear. Align ESP to 16 bytes before C ABI calls
; on Linux. Private helpers within a module can use register arguments.

%ifidn __OUTPUT_FORMAT__, win32
    %define MW_SYMBOL(name) _ %+ name
%elifidn __OUTPUT_FORMAT__, elf32
    %define MW_SYMBOL(name) name
%else
    %error "MorseWave assembly requires elf32 or win32"
%endif

; Define and export a C ABI entry point.
%macro MW_FUNCTION 1
    %ifidn __OUTPUT_FORMAT__, elf32
        global MW_SYMBOL(%1):function
    %else
        global MW_SYMBOL(%1)
    %endif
    MW_SYMBOL(%1):
%endmacro

%macro MW_ENTER 0
    push    ebp
    mov     ebp, esp
%endmacro

%macro MW_LEAVE 0
    leave
    ret
%endmacro

%macro MW_NOEXEC_STACK 0
    %ifidn __OUTPUT_FORMAT__, elf32
        section .note.GNU-stack noalloc noexec nowrite progbits
    %endif
%endmacro

%macro MW_RODATA 0
    %ifidn __OUTPUT_FORMAT__, win32
        section .rdata align=16
    %else
        section .rodata align=16
    %endif
%endmacro

; Offsets inside the structures shared with C (see include/asm_interface.h)
%define OSC_PHASE        0
%define OSC_PHASE_INC    4
%define OSC_AMPLITUDE    8
%define OSC_LUT          16
%define OSC_LUT_SHIFT    20       ; 32-bit phase -> 12-bit table index
