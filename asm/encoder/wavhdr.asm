; =============================================================================
; wavhdr.asm  --  the WAV header, and little/big endian helpers 
; =============================================================================
;
; SYLLABUS TOPICS:  big and little endian, numbers (LEA arithmetic), arrays
;
; A WAV file starts with a 44-byte header; every number is stored LEAST
; significant byte first (little endian) - exactly how a 32-bit x86 stores a dword,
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
;   [ebp + 8]  = out
;   [ebp + 12] = nsamples
;   [ebp + 16] = rate
MW_FUNCTION mw_wav_header
    MW_ENTER

    mov     ecx, [ebp + 8]              ; ecx = out pointer
    mov     eax, [ebp + 12]             ; eax = nsamples
    shl     eax, 1                      ; eax = data bytes (nsamples * 2)
    lea     edx, [eax + 36]             ; edx = 36 + data bytes (ChunkSize)

    mov     dword [ecx + 0], 'RIFF'     ; ChunkID
    mov     dword [ecx + 4], edx        ; ChunkSize
    mov     dword [ecx + 8], 'WAVE'     ; Format
    mov     dword [ecx + 12], 'fmt '    ; Subchunk1ID (trailing space)
    mov     dword [ecx + 16], 16        ; Subchunk1Size (PCM)
    mov     word  [ecx + 20], 1         ; AudioFormat (1 = PCM)
    mov     word  [ecx + 22], 1         ; NumChannels (1 = mono)

    mov     edx, [ebp + 16]             ; edx = sample rate
    mov     dword [ecx + 24], edx       ; SampleRate
    shl     edx, 1                      ; edx = rate * 2 (ByteRate)
    mov     dword [ecx + 28], edx       ; ByteRate

    mov     word  [ecx + 32], 2         ; BlockAlign (2 bytes/frame)
    mov     word  [ecx + 34], 16        ; BitsPerSample (16-bit)
    mov     dword [ecx + 36], 'data'    ; Subchunk2ID
    mov     dword [ecx + 40], eax       ; Subchunk2Size (data bytes)

    mov     eax, 44                     ; return 44 bytes written
    MW_LEAVE

; uint32_t mw_load_le16(const uint8_t *p)
MW_FUNCTION mw_load_le16
    MW_ENTER
    mov     ecx, [ebp + 8]              ; ecx = p
    movzx   eax, word [ecx]             ; 16-bit little-endian value w/ zero extend
    MW_LEAVE

; uint32_t mw_load_le32(const uint8_t *p)
MW_FUNCTION mw_load_le32
    MW_ENTER
    mov     ecx, [ebp + 8]              ; ecx = p
    mov     eax, [ecx]                  ; load 32-bit little-endian value
    MW_LEAVE

; uint32_t mw_load_be32(const uint8_t *p)
MW_FUNCTION mw_load_be32
    MW_ENTER
    mov     ecx, [ebp + 8]              ; ecx = p
    mov     eax, [ecx]                  ; load 4 bytes
    bswap   eax                         ; reverse byte order (BE -> LE)
    MW_LEAVE

; void mw_store_be32(uint8_t *p, uint32_t v)
MW_FUNCTION mw_store_be32
    MW_ENTER
    mov     ecx, [ebp + 8]              ; ecx = p
    mov     eax, [ebp + 12]             ; eax = v
    bswap   eax                         ; reverse byte order (LE -> BE)
    mov     [ecx], eax                  ; store at p
    MW_LEAVE

; uint32_t mw_bswap32(uint32_t v)
MW_FUNCTION mw_bswap32
    MW_ENTER
    mov     eax, [ebp + 8]              ; eax = v
    bswap   eax                         ; reverse byte order
    MW_LEAVE

; uint32_t mw_endian_probe(void)
MW_FUNCTION mw_endian_probe
    sub     esp, 4                      ; allocate 4 bytes on stack
    mov     dword [esp], 0x01020304     ; stored in memory as: 04 03 02 01
    movzx   eax, byte [esp]             ; read lowest-address byte -> 4
    add     esp, 4                      ; clean up stack
    ret

MW_NOEXEC_STACK