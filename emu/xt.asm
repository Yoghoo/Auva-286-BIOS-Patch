; Auva 286 BIOS extension -- Copyright (c) 2026 Yoghoo -- MIT License (see LICENSE)
; XT.COM -- test of INT 13h extensions and translation (emulator only)
        cpu     286
        bits    16
        org     0x100
start:  cld
        ; AH=08
        mov     ah, 0x08
        mov     dl, 0x80
        int     0x13
        mov     [g_cx], cx
        mov     [g_dx], dx
        mov     dx, s_08
        call    puts
        mov     ax, [g_cx]
        call    hex4
        mov     al, ' '
        call    putc
        mov     ax, [g_dx]
        call    hex4
        call    crlf
        ; AH=41
        mov     ah, 0x41
        mov     bx, 0x55AA
        mov     dl, 0x80
        int     0x13
        pushf
        push    ax
        mov     dx, s_41
        call    puts
        pop     ax
        call    hex4
        mov     al, ' '
        call    putc
        mov     ax, bx
        call    hex4
        mov     al, ' '
        call    putc
        mov     ax, cx
        call    hex4
        popf
        mov     al, '0'
        adc     al, 0
        call    putc
        call    crlf
        ; AH=48
        mov     word [prm], 0x1A
        mov     ah, 0x48
        mov     dl, 0x80
        mov     si, prm
        int     0x13
        mov     dx, s_48
        call    puts
        mov     ax, [prm + 4]
        call    hex4
        mov     al, ' '
        call    putc
        mov     ax, [prm + 8]
        call    hex4
        mov     al, ' '
        call    putc
        mov     ax, [prm + 12]
        call    hex4
        mov     al, ' '
        call    putc
        mov     ax, [prm + 18]
        call    hex4
        mov     ax, [prm + 16]
        call    hex4
        call    crlf
        ; fill buffer A with a pattern, write 3 sectors at LBA 1000
        mov     di, bufa
        mov     cx, 1536
        xor     ax, ax
.f:     stosb
        add     al, 7
        loop    .f
        mov     word [dap + 2], 3
        mov     word [dap + 4], bufa
        mov     [dap + 6], ds
        mov     word [dap + 8], 1000
        mov     ah, 0x43
        mov     dl, 0x80
        mov     si, dap
        mov     bx, 0x1234
        int     0x13
        mov     dx, s_43
        call    puts
        call    hex4
        mov     al, ' '
        call    putc
        mov     ax, bx
        call    hex4
        mov     al, ' '
        call    putc
        mov     ax, [dap + 2]
        call    hex4
        call    crlf
        ; read back with 42h into buffer B
        mov     word [dap + 2], 3
        mov     word [dap + 4], bufb
        mov     ah, 0x42
        mov     dl, 0x80
        mov     si, dap
        int     0x13
        mov     dx, s_42
        call    puts
        call    hex4
        mov     si, bufa
        mov     di, bufb
        mov     cx, 1536
        repe    cmpsb
        mov     dx, s_same
        je      .s
        mov     dx, s_diff
.s:     call    puts
        ; and with CHS (02h) at the same LBA, geometry from 08h
        ; LBA 1000: C = 1000 / (H*S), r = 1000 % (H*S), H = r / S, S = r % S + 1
        mov     al, [g_dx + 1]
        inc     al                      ; heads
        mov     bl, [g_cx]
        and     bl, 0x3F                ; spt
        mul     bl                      ; AX = H*S
        mov     cx, ax
        mov     ax, 1000
        xor     dx, dx
        div     cx                      ; AX = C, DX = r
        push    ax
        mov     ax, dx
        div     bl                      ; AL = H, AH = S-1
        mov     dh, al
        mov     cl, ah
        inc     cl
        pop     ax
        mov     ch, al
        shl     ah, 6
        or      cl, ah
        mov     dl, 0x80
        mov     bx, bufc
        mov     ax, 0x0203
        int     0x13
        mov     dx, s_02
        call    puts
        call    hex4
        mov     si, bufa
        mov     di, bufc
        mov     cx, 1536
        repe    cmpsb
        mov     dx, s_same
        je      .s2
        mov     dx, s_diff
.s2:    call    puts
        mov     ax, 0x4C00
        int     0x21

puts:   mov     ah, 0x09
        int     0x21
        ret
putc:   push    ax
        push    dx
        mov     dl, al
        mov     ah, 0x02
        int     0x21
        pop     dx
        pop     ax
        ret
crlf:   mov     dx, s_crlf
        jmp     puts
hex4:   push    ax
        push    cx
        mov     cx, 4
.l:     rol     ax, 4
        push    ax
        and     al, 0x0F
        add     al, '0'
        cmp     al, '9'
        jbe     .d
        add     al, 7
.d:     call    putc
        pop     ax
        loop    .l
        pop     cx
        pop     ax
        ret

s_08:   db '08h CX DX: $'
s_41:   db '41h AX BX CX CF: $'
s_48:   db '48h cyl heads spt total: $'
s_43:   db '43h AX BX count: $'
s_42:   db '42h AX: $'
s_02:   db '02h AX: $'
s_same: db ' data same', 13, 10, '$'
s_diff: db ' data DIFFERENT', 13, 10, '$'
s_crlf: db 13, 10, '$'
g_cx:   dw 0
g_dx:   dw 0
dap:    db 0x10, 0
        dw 0, 0, 0
        dd 0, 0
prm:    times 0x1A db 0
align 16
bufa:   times 1536 db 0
bufb:   times 1536 db 0
bufc:   times 1536 db 0
