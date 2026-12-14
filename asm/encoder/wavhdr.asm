; =============================================================================
; wavhdr.asm  --  the WAV header, and little/big endian helpers          [STARTER]
; =============================================================================
;
; SYLLABUS TOPICS:  big and little endian, numbers (LEA arithmetic), arrays
;
; A WAV file starts with a 44-byte header; every number is stored LEAST
; significant byte first (little endian) - exactly how an x86 stores a dword,
; so a plain MOV writes it correctly.
;
;   offset size field
;      0    4   "RIFF"
;      4    4   36 + data bytes
;      8    4   "WAVE"
;     12    4   "fmt "
;     16    4   16
;     20    2   1   (PCM)
;     22    2   1   (mono)
;     24    4   sample rate
;     28    4   bytes per second = rate * 2
;     32    2   2   (bytes per sample frame)
;     34    2   16  (bits per sample)
;     36    4   "data"
;     40    4   data bytes = nsamples * 2
;
; Hint: a NASM character constant such as  mov dword [edi], 'RIFF'  puts the first
; letter in the lowest byte - the same order as the file.
; =============================================================================

%include "mw_abi.inc"

section .text

; size_t mw_wav_header(uint8_t *out, uint32_t nsamples, uint32_t rate)
;   Write the 44 bytes above to out.  Returns 44.
MW_FUNCTION mw_wav_header
    MW_ENTER

    mov     eax, esi                    ; eax = nsamples
    shl     eax, 1                      ; multiply it by 2 = data bytes
    lea     ecx, [eax + 36]             ; ecx = 36 + data bytes

    mov     dword[rdi + 0], 'RIFF'
    mov     dword[rdi + 4], ecx         ; 36 + data bytes
    mov     dword[rdi + 8], 'WAVE'
    mov     dword[rdi + 12], 'fmt '
    mov     dword[rdi + 16], 16
    mov     word[rdi + 20], 1
    mov     word[rdi + 22], 1
    mov     dword[rdi + 24], edx        ; SampleRate = rate
    shl     edx, 1                      ; multiply it by 2 = ByteRate
    mov     dword[rdi + 28], edx
    mov     word[rdi + 32], 2
    mov     word[rdi + 34], 16
    mov     dword[rdi + 36], 'data'
    mov     dword[rdi + 40], eax        ; Subchunk

    mov     eax, 44
    
    MW_LEAVE

; uint32_t mw_load_le16(const uint8_t *p)   p[0] is the LOW byte, p[1] the high byte
MW_FUNCTION mw_load_le16
    MW_ENTER

    movzx   eax, word[rdi]              ; 16-bit little endian

    MW_LEAVE

; uint32_t mw_load_le32(const uint8_t *p)   p[0] lowest ... p[3] highest
MW_FUNCTION mw_load_le32
    MW_ENTER

    mov     eax, [rdi]                  ; 32-bit little endian

    MW_LEAVE

; uint32_t mw_load_be32(const uint8_t *p)   p[0] HIGHEST ... p[3] lowest   (BSWAP)
MW_FUNCTION mw_load_be32
    MW_ENTER

    mov     eax, [rdi]                  ; load 4 bytes
    bswap   eax                         ; convert big endian

    MW_LEAVE

; void mw_store_be32(uint8_t *p, uint32_t v)   write the highest byte first (BSWAP)
MW_FUNCTION mw_store_be32
    MW_ENTER

    mov     eax, esi                    ; v
    bswap   eax                         ; reverse byte order
    mov     [rdi], eax                  ; v to p

    MW_LEAVE

; uint32_t mw_bswap32(uint32_t v)   0x11223344 -> 0x44332211
MW_FUNCTION mw_bswap32
    MW_ENTER

    mov     eax, edi                    ; v
    bswap   eax                         ; reverse byte order

    MW_LEAVE

; uint32_t mw_endian_probe(void)
;   Store the dword 0x01020304 in memory (e.g. on the stack), read back its FIRST
;   byte, return it.  Little endian gives 4, big endian would give 1.
;   (No arguments: no MW_ENTER needed.)
mw_endian_probe:
    
    sub     rsp, 8                      ; scratch space on stack
    mov     dword[rsp], 0x01020304      ; 04 03 02 01
    movzx   eax, byte[rsp]              ; read lowest byte (4)
    add     rsp, 8                      ; clean up stack

MW_NOEXEC_STACK
