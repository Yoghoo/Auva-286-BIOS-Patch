; Auva 286 BIOS extension -- Copyright (c) 2026 Yoghoo -- MIT License (see LICENSE)
; HDSPEED.COM 1.2 -- IDE block mode, LBA of the Auva 286 BIOS extension, and the read
; speed of a hard disk through INT 13h.
;   HDSPEED      drive C: (80h)
;   HDSPEED 1    drive D: (81h)
; Reads 2 MB (4096 sectors) from the start of the disk, a whole track per
; call, and reports KB/s. Only reads.

        cpu     286
        bits    16
        org     0x100

BDA_HDSEG equ   0x04AC
BDA_HDMAG equ   0x04AE
HDMAGIC equ     0x4448
HD_DRV  equ     0x20
DRV_SIZE equ    16
D_FLAGS equ     0
D_MULT  equ     14
NSECT   equ     4096

start:  cld
        mov     dx, s_head
        call    puts
        mov     byte [drv], 0x80
        mov     si, 0x81
.cl:    lodsb
        cmp     al, 13
        je      .ce
        cmp     al, '1'
        jne     .cl
        mov     byte [drv], 0x81
.ce:
        ; ------------------------------------------- the BIOS extension
        push    es
        xor     ax, ax
        mov     es, ax
        cmp     word [es:BDA_HDMAG], HDMAGIC
        jne     .noext
        mov     ax, [es:BDA_HDSEG]
        mov     es, ax
        mov     bl, [drv]
        and     bx, 1
        shl     bx, 4
        mov     al, [es:HD_DRV + bx + D_FLAGS]
        or      al, al
        jz      .nodrv
        mov     ah, [es:HD_DRV + bx + D_FLAGS]
        mov     [flags], ah
        mov     al, [es:HD_DRV + bx + D_MULT]
        pop     es
        push    ax
        mov     dx, s_lba
        test    byte [flags], 0x02
        jnz     .ad
        mov     dx, s_chs
.ad:    call    puts
        pop     ax
        cmp     al, 2
        jb      .single
        mov     dx, s_block
        call    puts
        xor     ah, ah
        call    dec16
        mov     dx, s_block2
        call    puts
        jmp     short .speed
.single: mov    dx, s_single
        call    puts
        jmp     short .speed
.noext: pop     es
        mov     dx, s_noext
        call    puts
        jmp     short .speed
.nodrv: pop     es
        mov     dx, s_nodrv
        call    puts
        jmp     .exit
        ; ------------------------------------------- read speed
.speed: call    ident
        mov     ah, 0x08
        mov     dl, [drv]
        int     0x13
        jc      .err
        mov     al, cl
        and     al, 0x3F
        mov     [spt], al
        inc     dh
        mov     [heads], dh
        mov     al, cl                  ; cylinders = CH + bits 6-7 of CL << 2, + 1
        shr     al, 6
        mov     ah, al
        mov     al, ch
        inc     ax
        push    ax
        mov     dx, s_geo
        call    puts
        pop     ax
        call    dec16
        mov     al, '/'
        call    putc
        mov     al, [heads]
        xor     ah, ah
        call    dec16
        mov     al, '/'
        call    putc
        mov     al, [spt]
        xor     ah, ah
        call    dec16
        mov     dx, s_crlf
        call    puts
        ; INT 13h extensions?
        mov     ah, 0x41
        mov     bx, 0x55AA
        mov     dl, [drv]
        int     0x13
        jc      .noedd
        cmp     bx, 0xAA55
        jne     .noedd
        test    cl, 1
        jz      .noedd
        mov     byte [edd], 1
        mov     dx, s_edd
        call    puts
        jmp     short .ed2
.noedd: mov     dx, s_noedd
        call    puts
.ed2:
        mov     ax, cs
        add     ax, 0x1000
        mov     es, ax                  ; buffer: 64 KB after the program
        mov     word [left], NSECT
        mov     word [cyl], 0
        mov     byte [head], 0
        mov     dx, s_reading
        call    puts
        mov     dx, s_m02
        call    puts
        call    tick
        mov     [t0], ax
.rd:    mov     al, [spt]
        xor     ah, ah
        cmp     ax, [left]
        jbe     .n
        mov     ax, [left]
.n:     mov     [cnt], al
        mov     ah, 0x02
        mov     cx, [cyl]
        xchg    ch, cl
        ror     cl, 2
        and     cl, 0xC0
        or      cl, 1                   ; sector 1
        mov     dh, [head]
        mov     dl, [drv]
        xor     bx, bx
        int     0x13
        jc      .err
        mov     al, [cnt]
        xor     ah, ah
        sub     [left], ax
        jz      .done
        inc     byte [head]
        mov     al, [head]
        cmp     al, [heads]
        jb      .rd
        mov     byte [head], 0
        inc     word [cyl]
        jmp     .rd
.done:  call    tick
        sub     ax, [t0]
        jnz     .t
        inc     ax
.t:     mov     [ticks], ax
        ; KB/s = 2048 KB * 18.2 / ticks = 37274 / ticks
        mov     ax, 37274
        xor     dx, dx
        div     word [ticks]
        push    ax
        mov     dx, s_res
        call    puts
        pop     ax
        call    dec16
        mov     dx, s_kbs
        call    puts
        mov     ax, [ticks]
        call    dec16
        mov     dx, s_ticks
        call    puts
        cmp     byte [edd], 0
        je      .exit
        ; the same 2 MB with 42h, 64 sectors per call
        mov     dx, s_m42
        call    puts
        mov     word [dap + 2], 64
        mov     word [dap + 4], 0
        mov     [dap + 6], es
        mov     word [dap + 8], 0
        mov     word [dap + 10], 0
        mov     word [left], NSECT
        call    tick
        mov     [t0], ax
.x:     mov     word [dap + 2], 64
        mov     ah, 0x42
        mov     dl, [drv]
        mov     si, dap
        int     0x13
        jc      .err
        add     word [dap + 8], 64
        adc     word [dap + 10], 0
        sub     word [left], 64
        jnz     .x
        call    tick
        sub     ax, [t0]
        jnz     .t2
        inc     ax
.t2:    mov     [ticks], ax
        mov     ax, 37274
        xor     dx, dx
        div     word [ticks]
        push    ax
        mov     dx, s_res
        call    puts
        pop     ax
        call    dec16
        mov     dx, s_kbs
        call    puts
        mov     ax, [ticks]
        call    dec16
        mov     dx, s_ticks
        call    puts
.exit:  mov     ax, 0x4C00
        int     0x21
.err:   push    ax
        mov     dx, s_err
        call    puts
        pop     ax
        mov     al, ah
        xor     ah, ah
        call    dec16
        mov     dx, s_crlf
        call    puts
        mov     ax, 0x4C01
        int     0x21

; IDENTIFY straight from the drive: model, block size it can do (word 47)
; and the one set now (word 59). Only reads.
ident:  push    es
        mov     dx, 0x1F6
        mov     al, 0xA0
        test    byte [drv], 1
        jz      .m
        mov     al, 0xB0
.m:     out     dx, al
        call    .wait
        jc      .no
        mov     dx, 0x1F7
        mov     al, 0xEC
        out     dx, al
        call    .wait
        jc      .no
        test    al, 0x08                ; DRQ
        jz      .no
        push    ds
        pop     es
        mov     di, idbuf
        mov     cx, 256
        mov     dx, 0x1F0
        rep     insw
        pop     es
        mov     dx, s_model
        call    puts
        mov     si, idbuf + 54
        mov     cx, 20
.mo:    lodsw
        xchg    al, ah
        call    putc
        mov     al, ah
        call    putc
        loop    .mo
        mov     dx, s_crlf
        call    puts
        mov     dx, s_w47
        call    puts
        mov     al, [idbuf + 94]
        xor     ah, ah
        call    dec16
        mov     dx, s_w59
        call    puts
        mov     al, [idbuf + 118]
        xor     ah, ah
        test    byte [idbuf + 119], 1
        jnz     .v
        xor     al, al
.v:     call    dec16
        mov     dx, s_crlf
        call    puts
        ret
.no:    pop     es
        mov     dx, s_noid
        jmp     puts
.wait:  mov     dx, 0x1F7               ; not busy, ~2 s
        xor     cx, cx
        mov     bl, 30
.w:     in      al, dx
        test    al, 0x80
        jz      .ok
        loop    .w
        dec     bl
        jnz     .w
        stc
        ret
.ok:    clc
        ret

tick:   push    es
        xor     ax, ax
        mov     es, ax
        mov     ax, [es:0x46C]
        pop     es
        ret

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
dec16:  push    ax
        push    bx
        push    cx
        push    dx
        mov     bx, 10
        xor     cx, cx
.l:     xor     dx, dx
        div     bx
        push    dx
        inc     cx
        or      ax, ax
        jnz     .l
.p:     pop     ax
        add     al, '0'
        call    putc
        loop    .p
        pop     dx
        pop     cx
        pop     bx
        pop     ax
        ret

s_head:   db 'HDSPEED 1.2 - IDE block mode and read speed (Auva 286 BIOS extension)', 13, 10, 13, 10, '$'
s_block:  db 'Block mode: ON, $'
s_block2: db ' sectors per interrupt (READ/WRITE MULTIPLE)', 13, 10, '$'
s_single: db 'Block mode: OFF, 1 sector per interrupt', 13, 10, '$'
s_noext:  db 'Auva BIOS extension not active for hard disks (no IDE drive?)', 13, 10, '$'
s_nodrv:  db 'No IDE drive on this unit.', 13, 10, '$'
s_reading: db 13, 10, 'Reading 2 MB from the start of the disk', 13, 10, '$'
s_m02:    db '  INT 13h 02h (CHS)     $'
s_m42:    db '  INT 13h 42h (LBA/EDD) $'
s_lba:    db 'To the drive: LBA addressing', 13, 10, '$'
s_chs:    db 'To the drive: CHS addressing', 13, 10, '$'
s_geo:    db 'DOS geometry (INT 13h 08h): $'
s_edd:    db 'INT 13h extensions (41h-48h): yes', 13, 10, '$'
s_noedd:  db 'INT 13h extensions (41h-48h): no', 13, 10, '$'
s_res:    db '$'
s_kbs:    db ' KB/s  ($'
s_ticks:  db ' timer ticks)', 13, 10, '$'
s_err:    db 'INT 13h error $'
s_crlf:   db 13, 10, '$'
s_model:  db 'Drive model: $'
s_w47:    db 'Drive block size: max $'
s_w59:    db ' sectors (word 47), set now $'
s_noid:   db 'IDENTIFY: no answer', 13, 10, '$'

drv:    db 0
flags:  db 0
edd:    db 0
dap:    db 0x10, 0
        dw 0, 0, 0
        dd 0, 0
spt:    db 0
heads:  db 0
head:   db 0
cnt:    db 0
cyl:    dw 0
left:   dw 0
t0:     dw 0
ticks:  dw 0
idbuf:  times 512 db 0
