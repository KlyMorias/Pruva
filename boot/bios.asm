; Pruva BIOS path. Entered from the GPT MBR or El Torito no-emulation.
; BIOS services are used only in the loader, never in the kernel.
%ifdef CD
    org 0x7c00
    %define SECS 16
%else
    org 0x8000
    %define SECS 64
%endif
bits 16
%define BASE 0x1000000
%define PAY  (BASE+0x600000)
%define BI   (BASE+0x500000)
%define VESA 0x9000
%define MI   0x9400
%define MAP  0x9800
    jmp short init
    times 8-($-$$) db 0
    dd 0
cd_lba: dd 0
    times 32-($-$$) db 0
disk_id: times 16 db 0
    times 60-($-$$) db 0
installed: dd 0
    times 64-($-$$) db 0
init:
    cli
    xor ax,ax
    mov ds,ax
    mov es,ax
    mov ss,ax
    mov esp,0x7b00
    cld
    sti
    mov [drive],dl
    mov si,greeting
    call print
    mov eax,0x80000000
    cpuid
    cmp eax,0x80000001
    jb failcpu
    mov eax,0x80000001
    cpuid
    bt edx,29
    jnc failcpu
    xor ebx,ebx
.mem:
    mov di,MAP
    mov eax,0xe820
    mov edx,0x534d4150
    mov ecx,24
    mov dword [di+20],1
    int 0x15
    jc .endmem
    cmp eax,0x534d4150
    jne .endmem
    cmp ecx,20
    jb .skip
    cmp ecx,24
    jb .check_type
    test byte [di+20],1
    jz .skip
.check_type:
    cmp dword [di+16],1
    jne .skip
    mov eax,[di+8]
    mov edx,[di+12]
    add [info+40],eax
    adc [info+44],edx
    cmp dword [di+4],0
    jne .skip
    cmp dword [di],BASE
    ja .skip
    test edx,edx
    jnz .largest
    add eax,[di]
    jc .largest
    cmp eax,BASE+(128<<20)
    jb .skip
    sub eax,BASE
    shr eax,20
    and eax,-16
    cmp eax,512
    jbe .usable
.largest:
    mov eax,512
.usable:
    mov [info+72],eax
.skip:
    test ebx,ebx
    jnz .mem
.endmem:
    cmp dword [info+72],128
    jb failram
    mov ax,0x2401
    int 0x15
    in al,0x92
    or al,2
    and al,0xfe
    out 0x92,al
%ifdef CD
    mov eax,[cd_lba]
    add eax,2
%else
    mov eax,4131
%endif
    mov [lba],eax
    mov dword [dest],PAY
    mov dword [length],0
    mov byte [crc_error],0
.read:
    mov word [count],SECS
    mov si,dap
    mov dl,[drive]
    mov ah,0x42
    int 0x13
    jc faildisk
    add dword [lba],SECS
    cli
    lgdt [gdtr]
    mov eax,cr0
    or al,1
    mov cr0,eax
    jmp dword 0x08:copy32
bits 32
copy32:
    mov ax,0x10
    mov es,ax
    mov ds,ax
    cld
    mov edi,[dest]
    mov esi,0x10000
    mov ecx,8192
    rep movsd
    mov [dest],edi
    mov eax,edi
    sub eax,PAY
    cmp dword [length],0
    je .return
    cmp eax,[length]
    jb .return
    ; Check corruption before executing a single byte of the loaded kernel.
    ; 1000h is scratch here and becomes the PML4 only after validation.
    mov byte [crc_error],1
%ifndef CD
    cmp dword [installed],0x32524150
    jne .media
    mov eax,[PAY+40]
    dec eax
    cmp eax,1
    ja .return
    mov esi,PAY+48
    mov edi,disk_id
    mov ecx,4
    repe cmpsd
    jne .return
.media:
%endif
    cmp dword [PAY+44],2
    jne .return
    cmp dword [PAY+8],512
    jne .return
    mov eax,[PAY+12]
    test eax,eax
    jz .return
    cmp eax,0x400000
    ja .return
    add eax,512
    cmp eax,[length]
    ja .return
    xor edi,edi
.table:
    mov eax,edi
    mov ecx,8
.bit:
    shr eax,1
    jnc .next
    xor eax,0xedb88320
.next:
    loop .bit
    mov [0x1000+edi*4],eax
    inc edi
    cmp edi,256
    jb .table
    mov esi,PAY
    mov ecx,76
    call .crc
    cmp eax,[PAY+76]
    jne .return
    mov esi,PAY+512
    mov ecx,[length]
    sub ecx,512
    call .crc
    cmp eax,[PAY+72]
    jne .return
    mov byte [crc_error],0
.return:
    jmp word 0x18:go16
.crc:
    mov eax,0xffffffff
.byte:
    movzx edx,byte [esi]
    inc esi
    xor dl,al
    shr eax,8
    xor eax,[0x1000+edx*4]
    dec ecx
    jnz .byte
    not eax
    ret
bits 16
go16:
    mov ax,0x28
    mov ds,ax
    mov es,ax
    mov eax,cr0
    and al,0xfe
    mov cr0,eax
    jmp 0:resume
resume:
    xor ax,ax
    mov ds,ax
    mov es,ax
    mov ss,ax
    sti
    cmp byte [crc_error],0
    jne failcrc
    cmp dword [length],0
    jne .more
    push ds
    mov ax,0x1000
    mov ds,ax
    mov eax,[4]
    mov edx,[0]
    pop ds
    cmp edx,0x32565250
    jne faildisk
    ; The complete system always exceeds the 32 KiB BIOS bounce buffer.
    cmp eax,32768
    jbe faildisk
    test eax,511
    jnz faildisk
    cmp eax,24<<20
    ja faildisk
    mov [length],eax
.more:
    mov eax,[dest]
    sub eax,PAY
    cmp eax,[length]
    jb init.read
    mov dword [VESA],'VBE2'
    mov ax,0x4f00
    mov di,VESA
    int 0x10
    cmp ax,0x004f
    jne failvbe
    mov si,[VESA+14]
    mov ax,[VESA+16]
    mov fs,ax
    mov bp,512
.mode:
    dec bp
    jz .chosen
    mov cx,[fs:si]
    add si,2
    cmp cx,0xffff
    je .chosen
    pusha
    push fs
    mov di,MI
    mov ax,0x4f01
    int 0x10
    pop fs
    cmp ax,0x004f
    popa
    jne .mode
    mov ax,[MI]
    and ax,0x91
    cmp ax,0x91
    jne .mode
    cmp byte [MI+25],32
    jne .mode
    cmp byte [MI+27],6
    jne .mode
    cmp dword [MI+40],0
    je .mode
    cmp byte [MI+32],16
    jne .mode
    cmp byte [MI+34],8
    jne .mode
    cmp byte [MI+36],0
    jne .mode
    movzx eax,word [MI+18]
    movzx edx,word [MI+20]
    cmp eax,800
    jb .mode
    cmp eax,1920
    ja .mode
    cmp edx,600
    jb .mode
    cmp edx,1200
    ja .mode
    movzx ebx,word [MI+16]
    test ebx,3
    jnz .mode
    shr ebx,2
    cmp ebx,eax
    jb .mode
    imul eax,edx
    cmp dword [MI+18],(900<<16)+1440
    jne .try2
    mov eax,6000000
.try2:
    cmp dword [MI+18],(800<<16)+1280
    jne .try3
    mov eax,5000000
.try3:
    cmp dword [MI+18],(720<<16)+1280
    jne .score
    mov eax,4000000
.score:
    cmp eax,[bestscore]
    jbe .mode
    mov [bestscore],eax
    mov [bestmode],cx
    mov eax,[MI+40]
    mov [info+8],eax
    mov ax,[MI+18]
    mov [info+16],ax
    mov ax,[MI+20]
    mov [info+20],ax
    mov ax,[MI+16]
    shr ax,2
    mov [info+24],ax
    jmp .mode
.chosen:
    mov bx,[bestmode]
    test bx,bx
    jz failvbe
    or bx,0x4000
    mov ax,0x4f02
    int 0x10
    cmp ax,0x004f
    jne failvbe
    cli
    lgdt [gdtr]
    mov eax,cr0
    or al,1
    mov cr0,eax
    jmp dword 0x08:enter32
failcpu:
    mov si,err_cpu
    jmp failed
failram:
    mov si,err_ram
    jmp failed
failvbe:
    mov si,err_vbe
    jmp failed
failcrc:
    mov si,err_crc
    jmp retry
faildisk:
    mov si,err_disk
retry:
%ifndef CD
    ; The marker is inserted by the installer only. A USB or CD failure
    ; must never cause execution from an unrelated area of the device.
    cmp dword [installed],0x32524150
    jne failed
    cmp dword [info+76],0
    jne failed
    mov dword [info+76],1
    mov dword [dest],PAY
    mov dword [length],0
    mov byte [crc_error],0
    mov dword [lba],4131+(24<<11)
    mov dl,[drive]
    xor ax,ax
    int 0x13
    jmp init.read
%endif
failed:
    call print
    cli
.stop:
    hlt
    jmp .stop
print:
    lodsb
    test al,al
    jz .done
    mov ah,0x0e
    mov bx,7
    int 0x10
    jmp print
.done: ret
bits 32
enter32:
    mov ax,0x10
    mov ds,ax
    mov es,ax
    mov ss,ax
    mov fs,ax
    mov gs,ax
    cld
    mov esi,info
    mov edi,BI
    mov ecx,20
    rep movsd
    cmp dword [PAY+8],512
    jne .halt
    mov ecx,[PAY+12]
    cmp ecx,0x400000
    ja .halt
    mov esi,PAY+512
    mov edi,BASE
    rep movsb
    xor eax,eax
    mov edi,0x1000
    mov ecx,6144
    rep stosd
    mov dword [0x1000],0x2003
    mov dword [0x2000],0x3003
    mov dword [0x2008],0x4003
    mov dword [0x2010],0x5003
    mov dword [0x2018],0x6003
    mov edi,0x3000
    mov ecx,2048
    mov eax,0x83
.page:
    stosd
    add edi,4
    add eax,0x200000
    loop .page
    mov eax,cr4
    or eax,0x20
    mov cr4,eax
    mov eax,0x1000
    mov cr3,eax
    mov ecx,0xc0000080
    rdmsr
    or eax,0x100
    wrmsr
    mov eax,cr0
    or eax,0x80000000
    mov cr0,eax
    jmp 0x20:long64
.halt:
    hlt
    jmp .halt
bits 64
long64:
    mov edi,BI
    mov eax,BASE
    jmp rax
align 8
gdt:
    dq 0,0x00cf9a000000ffff,0x00cf92000000ffff,0x00009a000000ffff
    dq 0x00af9a000000ffff,0x000092000000ffff
gdtr: dw $-gdt-1
    dd gdt
align 8
info:
    dd 0x32565250,0
    times 5 dq 0
    dq BASE,0x8000,0,0     ; loader page is reclaimable after the long-mode jump
dap: db 16,0
count: dw SECS
    dw 0,0x1000
lba: dq 0
dest: dd PAY
length: dd 0
bestscore: dd 0
bestmode: dw 0
drive: db 0
crc_error: db 0
err_crc: db "Pruva: bozuk ortam (CRC).",0
greeting: db 'Pruva  /  x86-64',13,10,0
err_cpu: db '64-bit CPU required',0
err_ram: db 'Use 256 MiB RAM or more',0
err_vbe: db 'VBE 32-bit framebuffer required',0
err_disk: db 'Cannot load PRUVA.SYS',0
times 4096-($-$$) db 0
