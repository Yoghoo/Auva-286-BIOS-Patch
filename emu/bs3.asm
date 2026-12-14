; Auva 286 BIOS extension -- Copyright (c) 2026 Yoghoo -- MIT License (see LICENSE)
; bs3.asm -- emulator test boot sector: writes 3 different sectors with one
; INT 13h call, reads 40 sectors back, and checks floppy AH=08h (A:, B:).
        cpu 286
        bits 16
        org 0x7C00
        xor ax,ax
        mov ds,ax
        mov es,ax
        ; 3 different sectors at 0:9000: bytes 11h, 22h, 33h
        mov di,0x9000
        mov al,0x11
        mov cx,512
        rep stosb
        mov al,0x22
        mov cx,512
        rep stosb
        mov al,0x33
        mov cx,512
        rep stosb
        mov ax,0x0303
        mov cx,0x0005
        mov dx,0x0080
        mov bx,0x9000
        int 0x13
        pushf
        pop word [0x500]
        mov [0x502],ax
        ; read 40 sectors from C0 H0 S1 to 1000:FFF0
        mov ax,0x1000
        mov es,ax
        mov bx,0xFFF0
        mov ax,0x0228
        mov cx,0x0001
        mov dx,0x0080
        int 0x13
        pushf
        pop word [0x504]
        mov [0x506],ax
        ; floppy parameters of A: and B: (swap test)
        xor ax,ax
        mov es,ax
        mov ah,8
        mov dl,0
        int 0x13
        mov [0x508],bx
        mov ah,8
        mov dl,1
        int 0x13
        mov [0x50A],bx
        mov word [0x5FE],0xBEEF
        cli
        hlt
        times 510-($-$$) db 0
        dw 0xAA55
