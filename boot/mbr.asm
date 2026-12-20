; GPT protective MBR. The second stage lives in the gap before the ESP.
bits 16
org 0x7c00
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7b00
    sti
    cld
    mov [drive], dl
    mov si, dap
    mov ah, 0x42
    int 0x13
    jc .fail
    mov dl, [drive]
    jmp 0x0000:0x8000
.fail:
    mov si, msg
.loop:
    lodsb
    test al, al
    jz $
    mov ah,0x0e
    mov bx,7
    int 0x10
    jmp .loop
align 4
dap: db 16,0
    dw 8,0x8000,0
    dq 34
drive: db 0
msg: db 'Pruva: BIOS disk error',0
times 510-($-$$) db 0
dw 0xaa55
