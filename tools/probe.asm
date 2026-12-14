; Auva 286 BIOS extension -- Copyright (c) 2026 Yoghoo -- MIT License (see LICENSE)
; PROBE.COM 1.2 -- looks at the I/O ports of a 286 board, to find out which
; chipset registers there are (shadow RAM, wait states, speed).
;
;   PROBE      only reads (safe): BIOS, CMOS, ports, and tests whether
;              22h/23h are aliases of the interrupt controller (PIC)
;   PROBE /I   also index/data pairs: 1EDh/1EFh, and 22h/23h only if they
;              are NOT PIC aliases
;
; Always writes PROBE.TXT itself (no "> file" needed) and also shows every
; line on screen. After every line the file is flushed to disk, so if the PC
; hangs, PROBE.TXT and the screen show how far it got.
;
; 1.0 hung the PC: on this board 22h/23h are probably aliases of 20h/21h
; (the PIC). Writing an index there reprogrammed the PIC (ICW1) -> no more
; IRQs -> hang. 1.1 tests that first and then skips the pair.

        cpu     286
        bits    16
        org     0x100

start:  cld
        mov     si, 0x81                ; command line: /I
.cl:    lodsb
        cmp     al, 13
        je      .ce
        cmp     al, '/'
        jne     .cl
        lodsb
        or      al, 0x20
        cmp     al, 'i'
        jne     .cl
        mov     byte [idx], 1
        jmp     .cl
.ce:    mov     ah, 0x3C                ; create PROBE.TXT
        xor     cx, cx
        mov     dx, fname
        int     0x21
        jnc     .op
        mov     dx, s_ferr
        mov     ah, 0x09
        int     0x21
        mov     ax, 0x4C01
        int     0x21
.op:    mov     [fh], ax

        mov     si, s_head
        call    puts
        ; ------------------------------------------------- BIOS, memory
        mov     si, s_bios
        call    puts
        push    ds
        mov     ax, 0xF000
        mov     es, ax
        pop     ds
        mov     di, 0xFFF5
        mov     cx, 8
.d:     mov     al, [es:di]
        inc     di
        call    putc
        loop    .d
        mov     al, ' '
        call    putc
        mov     al, [es:0xFFFE]
        call    hex2
        call    crlf
        mov     si, s_mem
        call    puts
        int     0x12
        call    dec16
        mov     si, s_kbext
        call    puts
        mov     ah, 0x88
        int     0x15
        call    dec16
        mov     si, s_kb
        call    puts
        ; ------------------------------------------------- CMOS 00h-3Fh
        mov     si, s_cmos
        call    puts
        xor     bx, bx
.cr:    test    bl, 0x0F
        jnz     .cc
        call    rowhead
.cc:    mov     al, ' '
        call    putc
        cli
        mov     al, bl
        out     0x70, al
        jmp     short $+2
        in      al, 0x71
        sti
        call    hex2
        inc     bx
        cmp     bx, 0x40
        jb      .cr
        call    crlf
        ; ------------------------------------------------- ports (read only)
        mov     si, s_ports
        call    puts
        mov     bx, 0x20
.row:   test    bl, 0x0F
        jnz     .col
        call    rowhead
.col:   mov     al, ' '
        call    putc
        call    skip_port
        jc      .sk
        mov     dx, bx
        cli
        in      al, dx
        sti
        call    hex2
        jmp     short .nx
.sk:    mov     al, '-'
        call    putc
        call    putc
.nx:    inc     bx
        cmp     bx, 0xF0
        jb      .row
        call    crlf
        ; ------------------------------------------------- 22h/23h alias test
        ; temporarily put a test value in the PIC mask (21h), with
        ; interrupts off, and see whether 23h shows the same value
        mov     si, s_alias
        call    puts
        cli
        in      al, 0x21
        mov     [imr], al
        mov     ah, al
        xor     ah, 0x5A
        mov     al, ah
        out     0x21, al
        jmp     short $+2
        in      al, 0x23
        mov     [t1], al
        mov     [w1], ah
        mov     al, [imr]
        xor     al, 0xA5
        mov     ah, al
        out     0x21, al
        jmp     short $+2
        in      al, 0x23
        mov     [t2], al
        mov     [w2], ah
        mov     al, [imr]
        out     0x21, al                ; mask back
        sti
        mov     al, [w1]
        call    hex2
        mov     si, s_arrow
        call    puts
        mov     al, [t1]
        call    hex2
        mov     al, ' '
        call    putc
        mov     al, [w2]
        call    hex2
        mov     si, s_arrow
        call    puts
        mov     al, [t2]
        call    hex2
        mov     al, [t1]
        cmp     al, [w1]
        jne     .noal
        mov     al, [t2]
        cmp     al, [w2]
        jne     .noal
        mov     byte [alias], 1
        mov     si, s_isal
        jmp     short .alp
.noal:  mov     si, s_noal
.alp:   call    puts
        ; ------------------------------------------------- 0E8h vs PIC2 mask
        ; is 0E8h (FD on this board) a copy of the PIC2 mask at 0A1h?
        mov     si, s_e8
        call    puts
        cli
        in      al, 0xA1
        mov     [imr], al
        xor     al, 0x5A
        mov     [w1], al
        out     0xA1, al
        jmp     short $+2
        in      al, 0xE8
        mov     [t1], al
        mov     al, [imr]
        xor     al, 0xA5
        mov     [w2], al
        out     0xA1, al
        jmp     short $+2
        in      al, 0xE8
        mov     [t2], al
        mov     al, [imr]
        out     0xA1, al
        sti
        mov     al, [w1]
        call    hex2
        mov     si, s_arrow
        call    puts
        mov     al, [t1]
        call    hex2
        mov     al, ' '
        call    putc
        mov     al, [w2]
        call    hex2
        mov     si, s_arrow
        call    puts
        mov     al, [t2]
        call    hex2
        call    crlf
        ; 0E0h-0EFh ten times, to see whether anything changes by itself
        mov     si, s_e8r
        call    puts
        mov     cx, 10
.e8l:   push    cx
        mov     bx, 0xE0
        call    rowhead
.e8c:   mov     al, ' '
        call    putc
        mov     dx, bx
        in      al, dx
        call    hex2
        inc     bx
        cmp     bx, 0xF0
        jb      .e8c
        pop     cx
        loop    .e8l
        call    crlf
        ; ------------------------------------------------- index pairs (/I)
        cmp     byte [idx], 0
        je      .end
        mov     word [pidx], 0x1ED
        mov     word [pdat], 0x1EF
        call    scan
        cmp     byte [alias], 0
        jne     .skip22
        mov     word [pidx], 0x22
        mov     word [pdat], 0x23
        call    scan
        jmp     short .end
.skip22: mov    si, s_sk22
        call    puts
.end:   mov     si, s_end
        call    puts
        mov     bx, [fh]
        mov     ah, 0x3E
        int     0x21
        mov     ax, 0x4C00
        int     0x21

; scan index 00h-FFh of [pidx]/[pdat]
scan:   mov     si, s_pair
        call    puts
        mov     ax, [pidx]
        call    hex3
        mov     al, '/'
        call    putc
        mov     ax, [pdat]
        call    hex3
        mov     si, s_pair2
        call    puts
        xor     bx, bx
.pr:    test    bl, 0x0F
        jnz     .pc
        call    rowhead
.pc:    mov     al, ' '
        call    putc
        cli
        mov     dx, [pidx]
        mov     al, bl
        out     dx, al
        jmp     short $+2
        jmp     short $+2
        mov     dx, [pdat]
        in      al, dx
        sti
        call    hex2
        inc     bl
        jnz     .pr
        jmp     crlf

; CF = port BX is not read
; 40h-5Fh timer + aliases, 60h-6Fh keyboard + aliases (61h and 64h are read),
; C0h-DFh second DMA controller
skip_port:
        cmp     bx, 0x40
        jb      .ok
        cmp     bx, 0x60
        jb      .no
        cmp     bx, 0x61
        je      .ok
        cmp     bx, 0x64
        je      .ok
        cmp     bx, 0x70
        jb      .no
        cmp     bx, 0xC0
        jb      .ok
        cmp     bx, 0xDF
        jbe     .no
.ok:    clc
        ret
.no:    stc
        ret

; ------------------------------------------------- output
; putc collects a line; at LF it goes to the screen (BIOS) and to the file,
; and the file is flushed to disk (dup + close).
putc:   pusha
        mov     di, [lpos]
        mov     [lbuf+di], al
        inc     di
        mov     [lpos], di
        cmp     al, 10
        je      .fl
        cmp     di, 120
        jb      .r
.fl:    mov     si, lbuf
        mov     cx, di
.sc:    lodsb
        mov     ah, 0x0E
        mov     bx, 0x0007
        push    cx
        push    si
        int     0x10
        pop     si
        pop     cx
        loop    .sc
        mov     cx, [lpos]
        mov     bx, [fh]
        mov     dx, lbuf
        mov     ah, 0x40
        int     0x21
        mov     word [lpos], 0
        mov     bx, [fh]                ; flush: dup handle and close the dup
        mov     ah, 0x45
        int     0x21
        jc      .r
        mov     bx, ax
        mov     ah, 0x3E
        int     0x21
.r:     popa
        ret
puts:   lodsb
        or      al, al
        jz      .r
        call    putc
        jmp     puts
.r:     ret
crlf:   push    ax
        mov     al, 13
        call    putc
        mov     al, 10
        call    putc
        pop     ax
        ret
rowhead:
        call    crlf
        mov     ax, bx
        call    hex3
        mov     al, ':'
        jmp     putc
hex3:   push    ax
        mov     al, ah
        and     al, 0x0F
        call    hex1
        pop     ax
hex2:   push    ax
        shr     al, 4
        call    hex1
        pop     ax
        push    ax
        call    hex1
        pop     ax
        ret
hex1:   and     al, 0x0F
        add     al, '0'
        cmp     al, '9'
        jbe     .d
        add     al, 7
.d:     jmp     putc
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

fname:  db      'PROBE.TXT', 0
s_ferr: db      'Cannot create PROBE.TXT', 13, 10, '$'
s_head: db      'PROBE 1.2 - I/O ports of a 286 board (FF = nothing answers)', 13, 10, 0
s_bios: db      13, 10, 'BIOS date / model: ', 0
s_mem:  db      'Base memory (INT 12h): ', 0
s_kbext: db     ' KB, extended (INT 15h AH=88h): ', 0
s_kb:   db      ' KB', 13, 10, 0
s_cmos: db      13, 10, 'CMOS 00h-3Fh:', 0
s_ports: db     13, 10, 'Ports 020h-0EFh, read only (-- = skipped):', 0
s_alias: db     13, 10, 'Alias test 21h -> 23h (written -> read): ', 0
s_arrow: db     '->', 0
s_isal: db      13, 10, '22h/23h are PIC aliases (not a chipset register).', 13, 10, 0
s_noal: db      13, 10, '22h/23h are not PIC aliases.', 13, 10, 0
s_sk22: db      13, 10, 'Index pair 22h/23h skipped (PIC alias).', 13, 10, 0
s_e8:   db      13, 10, 'Test 0A1h -> 0E8h (written to 0A1h -> read at 0E8h): ', 0
s_e8r:  db      13, 10, 'Ports 0E0h-0EFh, 10 times:', 0
s_pair: db      13, 10, 'Index port / data port ', 0
s_pair2: db     ', index 00h-FFh:', 0
s_end:  db      13, 10, 'Done. PROBE.TXT is ready.', 13, 10, 0

idx:    db      0
alias:  db      0
imr:    db      0
t1:     db      0
t2:     db      0
w1:     db      0
w2:     db      0
fh:     dw      0
pidx:   dw      0
pdat:   dw      0
lpos:   dw      0
lbuf:   times 128 db 0
