; Auva 286 BIOS extension -- Copyright (c) 2026 Yoghoo -- MIT License (see LICENSE)
; video.inc -- text output: teletype (OUT_ATTR = 0) or direct to video memory

; ES = text video segment (B000h for mode 7, else B800h)
vid_seg:
        push    ax
        push    ds
        xor     ax, ax
        mov     ds, ax
        mov     ax, 0xB800
        cmp     byte [0x449], 7
        jne     .c
        mov     ah, 0xB0
.c:     mov     es, ax
        pop     ds
        pop     ax
        ret

; AL = attribute -> AL = attribute for this adapter (monochrome: normal,
; bright or reverse only)
map_attr:
        push    ds
        push    bx
        xor     bx, bx
        mov     ds, bx
        cmp     byte [0x449], 7
        pop     bx
        pop     ds
        jne     .r
        test    al, 0x70
        jz      .fg
        mov     al, 0x70
        ret
.fg:    and     al, 0x08
        or      al, 0x07
.r:     ret

; pchar: AL = character. OUT_ATTR = 0: teletype; else written at VCUR with
; that attribute and VCUR moves on. Keeps every register.
pchar:
        pusha
        push    ds
        push    es
        xor     bx, bx
        mov     ds, bx
        mov     bl, [OUT_ATTR]
        or      bl, bl
        jnz     .attr
        mov     ah, 0x0E
        xor     bh, bh
        int     0x10
        jmp     short .x
.attr:  mov     ah, al
        mov     al, bl
        call    map_attr
        xchg    al, ah
        call    vid_seg
        mov     di, [VCUR]
        mov     [es:di], ax
        add     word [VCUR], 2
.x:     pop     es
        pop     ds
        popa
        ret

set_attr:                               ; AL = 0 (teletype) or attribute
        push    ds
        push    bx
        xor     bx, bx
        mov     ds, bx
        mov     [OUT_ATTR], al
        pop     bx
        pop     ds
        ret

; gotoxy: DH = row, DL = column (VCUR only; the BIOS cursor does not move)
gotoxy:
        push    ax
        push    ds
        xor     ax, ax
        mov     ds, ax
        mov     al, 80
        mul     dh
        add     al, dl
        adc     ah, 0
        shl     ax, 1
        mov     [VCUR], ax
        pop     ds
        pop     ax
        ret

; at: DH, DL, AL = attribute, CS:SI string
atxy:   call    gotoxy
        call    set_attr
        jmp     pstr

; CX times the character AL
prep:   push    cx
        jcxz    .e
.l:     call    pchar
        loop    .l
.e:     pop     cx
        ret

; the BIOS cursor: DH, DL
setcur: pusha
        mov     ah, 0x02
        xor     bh, bh
        int     0x10
        popa
        ret

; cursor off / on
curoff: pusha
        mov     ah, 0x01
        mov     cx, 0x2000
        int     0x10
        popa
        ret
curon:  pusha
        push    ds
        xor     ax, ax
        mov     ds, ax
        mov     cx, 0x0607
        cmp     byte [0x449], 7
        jne     .c
        mov     cx, 0x0B0C
.c:     pop     ds
        mov     ah, 0x01
        int     0x10
        popa
        ret

; clear the screen to attribute AL (direct)
cls:    pusha
        push    es
        call    map_attr
        mov     ah, al
        mov     al, ' '
        call    vid_seg
        xor     di, di
        mov     cx, 80 * 25
        cld
        rep     stosw
        pop     es
        popa
        ret

; pstr: CS:SI zero-terminated
pstr:
        push    ax
        push    si
.l:     cs lodsb
        or      al, al
        jz      .e
        call    pchar
        jmp     .l
.e:     pop     si
        pop     ax
        ret

; pdec: DX:AX unsigned, decimal
pdec:
        pusha
        xor     di, di
.d:     mov     cx, 10
        call    div32                   ; DX:AX /= 10, BX = remainder
        push    bx
        inc     di
        mov     cx, ax
        or      cx, dx
        jnz     .d
.p:     pop     ax
        add     al, '0'
        call    pchar
        dec     di
        jnz     .p
        popa
        ret

pdec16: push    dx
        xor     dx, dx
        call    pdec
        pop     dx
        ret

; AL as two decimal digits
pdec2:  push    ax
        aam
        xchg    al, ah
        add     al, '0'
        call    pchar
        mov     al, ah
        add     al, '0'
        call    pchar
        pop     ax
        ret

; AX as four hex digits
phex4:  push    ax
        push    cx
        mov     cx, 4
        call    phexn
        pop     cx
        pop     ax
        ret
; the top CX hex digits of AX
phexn:  push    ax
.l:     rol     ax, 4
        push    ax
        and     al, 0x0F
        add     al, '0'
        cmp     al, '9'
        jbe     .d
        add     al, 7
.d:     call    pchar
        pop     ax
        loop    .l
        pop     ax
        ret

; DX:AX / CX -> DX:AX, remainder BX
div32:
        push    ax
        mov     ax, dx
        xor     dx, dx
        div     cx
        mov     bx, ax
        pop     ax
        div     cx
        xchg    bx, dx
        ret

; box: DH,DL top left, CH height, CL width (outer), AL attribute. Double lines.
box:    pusha
        call    set_attr
        mov     bx, cx
        call    gotoxy
        mov     al, 0xC9
        call    pchar
        mov     al, 0xCD
        xor     ch, ch
        mov     cl, bl
        sub     cl, 2
        call    prep
        mov     al, 0xBB
        call    pchar
        mov     cl, bh
        sub     cl, 2
.v:     inc     dh
        call    gotoxy
        mov     al, 0xBA
        call    pchar
        push    dx
        add     dl, bl
        dec     dl
        call    gotoxy
        call    pchar
        pop     dx
        loop    .v
        inc     dh
        call    gotoxy
        mov     al, 0xC8
        call    pchar
        mov     al, 0xCD
        mov     cl, bl
        sub     cl, 2
        call    prep
        mov     al, 0xBC
        call    pchar
        popa
        ret
