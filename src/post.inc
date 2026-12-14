; Auva 286 BIOS extension -- Copyright (c) 2026 Yoghoo -- MIT License (see LICENSE)
; post.inc -- the POST summary screen (instead of Award's TESTING ... lines)

PC_LBL  equ     0x03                    ; cyan
PC_VAL  equ     0x0B                    ; bright cyan
PC_HEAD equ     0x30                    ; black on cyan
PC_DIM  equ     0x08                    ; dark grey
PC_MSG  equ     0x0E                    ; yellow
PC_TAG  equ     0x30

R_CPU   equ     2
R_PORT  equ     7
R_ROM   equ     8
R_MEM   equ     10
R_FD    equ     12
R_HD    equ     14
R_MSG0  equ     19
R_MSG1  equ     22
R_DEL   equ     24
C_VAL   equ     15
C_LBL2  equ     46
C_VAL2  equ     60
BAR_W   equ     40

; ZF=1 when the summary screen is used (option, and an 80-column text mode)
quiet:  push    ax
        push    bx
        call    opt_all
        test    bl, OPT2_TEXT
        jnz     .r
        push    ds
        xor     ax, ax
        mov     ds, ax
        mov     al, [0x449]
        pop     ds
        cmp     al, 7
        je      .r
        cmp     al, 3
        je      .r
        cmp     al, 2
.r:     pop     bx
        pop     ax
        ret

; draw the screen unless it is there (the video BIOS cleared it otherwise)
post_ensure:
        pusha
        push    es
        call    vid_seg
        mov     al, PC_HEAD
        call    map_attr
        mov     ah, al
        mov     al, 'A'
        cmp     [es:2], ax
        pop     es
        je      .r
        call    post_draw
.r:     popa
        ret

post_draw:
        pusha
        push    ds
        xor     ax, ax
        mov     ds, ax
        mov     word [MEMACC], 0
        mov     word [MEMSHOWN], 0
        mov     byte [PHASE], 0
        mov     byte [MSGROW], R_MSG0
        mov     byte [MSGCOL], 2
        pop     ds
        call    curoff
        mov     al, 0x07
        call    cls
        ; header bar
        xor     dx, dx
        mov     al, PC_HEAD
        call    set_attr
        call    gotoxy
        mov     cx, 80
        mov     al, ' '
        call    prep
        mov     si, s_hdr1
        mov     dx, 0x0001
        mov     al, PC_HEAD
        call    atxy
        mov     si, s_hdr2
        mov     dl, 80 - (s_hdr2_e - s_hdr2)
        call    atxy
        ; labels and the values known now
        mov     bx, post_lbl
.l:     mov     dx, [cs:bx]
        cmp     dx, 0xFFFF
        je      .le
        mov     si, [cs:bx + 2]
        mov     al, PC_LBL
        call    atxy
        add     bx, 4
        jmp     .l
.le:    mov     dx, (R_CPU << 8) | C_VAL
        mov     si, s_286
        mov     al, PC_VAL
        call    atxy
        mov     dx, ((R_CPU + 1) << 8) | C_VAL
        call    gotoxy
        call    cpu_mhz
        call    pdec16
        mov     si, s_mhz
        call    pstr
        mov     dx, ((R_CPU + 2) << 8) | C_VAL
        mov     si, s_chipset
        mov     al, PC_VAL
        call    atxy
        mov     dx, ((R_CPU + 3) << 8) | C_VAL
        mov     si, s_biosid
        call    atxy
        ; right column: coprocessor and video later; boot sequence, battery now
        mov     dx, (R_CPU << 8) | C_VAL2
        mov     si, s_dots
        mov     al, PC_VAL
        call    atxy
        mov     dx, ((R_CPU + 1) << 8) | C_VAL2
        call    atxy
        mov     dx, ((R_CPU + 2) << 8) | C_VAL2
        call    gotoxy
        mov     al, PC_VAL
        call    set_attr
        call    opt_all
        mov     bl, al
        and     bx, OPT_BOOT
        shl     bx, 1
        mov     si, [cs:bx + v_boot]
        call    pstr
        mov     dx, ((R_CPU + 3) << 8) | C_VAL2
        call    gotoxy
        mov     al, PC_VAL
        call    set_attr
        mov     al, 0x80 | 0x0D
        call    cmos_rd
        mov     si, s_ok
        test    al, 0x80
        jnz     .bat
        mov     si, s_low
.bat:   call    pstr
        ; memory bar
        mov     dx, (R_MEM << 8) | C_VAL
        mov     al, PC_DIM
        call    set_attr
        call    gotoxy
        mov     al, 0xB1
        mov     cx, BAR_W
        call    prep
        ; still unknown
        mov     al, PC_VAL
        mov     si, s_dots
        mov     dx, (R_FD << 8) | C_VAL
        call    atxy
        mov     dl, C_VAL2
        call    atxy
        mov     si, s_autod
        mov     dx, (R_HD << 8) | C_VAL
        call    atxy
        mov     dx, ((R_HD + 2) << 8) | C_VAL
        call    atxy
        mov     si, s_dots
        mov     dx, (R_PORT << 8) | C_VAL
        call    atxy
        mov     dx, (R_ROM << 8) | C_VAL
        call    atxy
        call    post_delmsg
        call    post_early
        call    post_final
        popa
        ret

; "Hit <DEL> ..." (unless switched off)
post_delmsg:
        pusha
        call    opt_all
        test    al, OPT_NODELMSG
        jnz     .r
        mov     si, s_hitdel
        mov     dx, (R_DEL << 8) | 18
        mov     al, PC_VAL
        call    atxy
.r:     popa
        ret

; clear a row (DH) from column DL on
clr_eol:
        pusha
        call    gotoxy
        mov     al, 0x07
        call    set_attr
        mov     cl, 80
        sub     cl, dl
        xor     ch, ch
        mov     al, ' '
        call    prep
        popa
        ret

; memory counted so far: AX KB (as Award counts it). Bar + "nnnn KB".
post_mem:
        pusha
        push    ds
        xor     bx, bx
        mov     ds, bx
        mov     bx, ax                  ; BX = KB counted
        cmp     bx, [MEMSHOWN]          ; never backwards (Award's extended
        jb      .x0                     ; test counts from 128 K again)
        mov     [MEMSHOWN], bx
        ; total = base + extended (CMOS 30h/31h, sized by Award)
        mov     al, 0x80 | 0x30
        call    cmos_rd
        mov     cl, al
        mov     al, 0x80 | 0x31
        call    cmos_rd
        mov     ch, al
        add     cx, 640
        cmp     bx, cx
        jbe     .t
        mov     cx, bx
.t:     ; filled = BX * BAR_W / CX
        mov     ax, bx
        mov     dx, BAR_W
        mul     dx
        div     cx
        push    ax
        mov     dx, (R_MEM << 8) | C_VAL
        call    gotoxy
        mov     al, PC_VAL
        call    set_attr
        pop     cx
        jcxz    .n
        mov     al, 0xDB
        call    prep
.n:     mov     dx, (R_MEM << 8) | (C_VAL + BAR_W + 4)
        call    gotoxy
        mov     ax, bx
        call    pdec16
        mov     si, s_kb
        call    pstr
.x0:    pop     ds
        popa
        ret

; a character of an error message (row R_MSG0-R_MSG1)
msg_chr:
        pusha
        push    ds
        xor     bx, bx
        mov     ds, bx
        cmp     al, 13
        jne     .lf
        mov     byte [MSGCOL], 2
        jmp     short .x
.lf:    cmp     al, 10
        jne     .c
        cmp     byte [MSGROW], R_MSG1
        jae     .x
        inc     byte [MSGROW]
        jmp     short .x
.c:     cmp     byte [MSGCOL], 78
        jae     .x
        mov     dh, [MSGROW]
        mov     dl, [MSGCOL]
        call    gotoxy
        push    ax
        mov     al, PC_MSG
        call    set_attr
        pop     ax
        call    pchar
        inc     byte [MSGCOL]
.x:     pop     ds
        popa
        ret

; length-prefixed CS:SI to the message rows, on a new line
msg_lstr:
        pusha
        push    ds
        xor     ax, ax
        mov     ds, ax
        cmp     byte [MSGCOL], 2
        je      .s
        mov     al, 10
        call    msg_chr
        mov     al, 13
        call    msg_chr
.s:     pop     ds
        xor     cx, cx
        mov     cl, [cs:si]
        inc     si
        jcxz    .e
.l:     cs lodsb
        call    msg_chr
        loop    .l
.e:     popa
        ret

; text that option ROMs printed with the BIOS cursor: messages go below it
msg_sync:
        pusha
        push    ds
        xor     ax, ax
        mov     ds, ax
        mov     ah, 0x03
        xor     bh, bh
        int     0x10                    ; DH, DL
        or      dl, dl
        jz      .r0
        inc     dh
.r0:    cmp     dh, [MSGROW]
        jbe     .x
        cmp     dh, R_MSG1
        jbe     .s
        mov     dh, R_MSG1
.s:     mov     [MSGROW], dh
        mov     byte [MSGCOL], 2
.x:     pop     ds
        popa
        ret

; the F1 prompt
post_prompt:
        pusha
        mov     dx, (R_DEL << 8)
        call    clr_eol
        mov     dl, 10
        mov     si, s_f1
        mov     al, PC_VAL
        call    atxy
        popa
        ret

; --------------------------------------------------- filled in by ext_hd
; floppies, fixed disks (records 0:TMPDRV, IDENTIFY of each at 0:IDBUF and
; 0:IDBUF2 when D_TYPE = 0), ports
post_disks:
        pusha
        push    es
        mov     al, 0x80 | 0x10
        call    cmos_rd
        mov     bl, al
        call    fd_swap
        mov     dx, (R_FD << 8) | C_VAL
        call    clr_eol
        mov     al, PC_LBL
        mov     si, s_fdb
        mov     dl, C_LBL2
        call    atxy
        mov     al, PC_VAL
        call    set_attr
        mov     dl, C_VAL
        call    gotoxy
        mov     al, bl
        shr     al, 4
        call    pfloppy
        mov     dl, C_VAL2
        call    gotoxy
        mov     al, bl
        and     al, 0x0F
        call    pfloppy
        ; disks: lines R_HD..R_HD+3
        xor     cx, cx                  ; CL = BIOS unit
.d:     mov     dh, cl
        shl     dh, 1
        add     dh, R_HD
        mov     dl, 0
        call    clr_eol
        mov     al, PC_LBL
        mov     si, s_diskc
        or      cl, cl
        jz      .l
        mov     si, s_diskd
.l:     mov     dl, 2
        call    atxy
        inc     dh
        mov     dl, 0
        call    clr_eol
        dec     dh
        ; the record for unit CL
        mov     al, DRV_SIZE
        mul     cl
        add     ax, TMPDRV
        mov     si, ax
        push    ds
        xor     ax, ax
        mov     ds, ax
        mov     es, ax
        test    byte [si + D_FLAGS], F_PRESENT
        jz      .none
        mov     dl, C_VAL               ; "IDE:" / "HDD:" above "Auto" / "Type"
        call    gotoxy
        mov     al, PC_TAG
        call    set_attr
        mov     di, IDBUF
        or      cl, cl
        jz      .b
        mov     di, IDBUF2
.b:     push    si
        cmp     byte [si + D_TYPE], 0
        mov     si, s_tagide
        je      .tg
        mov     si, s_tagtyp
.tg:    call    pstr
        pop     si
        mov     dl, C_VAL + 5
        call    gotoxy
        mov     al, PC_VAL
        call    set_attr
        cmp     byte [si + D_TYPE], 0
        jne     .typ
        call    pmodel
        jmp     short .g
.typ:   push    si
        mov     si, s_type
        call    pstr
        pop     si
        xor     ah, ah
        mov     al, [si + D_TYPE]
        call    pdec16
.g:     inc     dh
        mov     dl, C_VAL
        call    gotoxy
        mov     al, PC_LBL
        call    set_attr
        push    si
        cmp     byte [si + D_TYPE], 0
        mov     si, s_auto
        je      .au
        mov     si, s_user
.au:    call    pstr
        pop     si
        mov     al, PC_VAL
        call    set_attr
        call    pgeom
        pop     ds
        jmp     short .nx
.none:  pop     ds
        mov     dl, C_VAL
        mov     si, s_none
        mov     al, PC_VAL
        call    atxy
.nx:    inc     cl
        cmp     cl, 2
        jb      .d
        ; ports: 40:00 COM1-4, 40:08 LPT1-3
        mov     dx, (R_PORT << 8) | C_VAL
        call    clr_eol
        call    gotoxy
        mov     al, PC_VAL
        call    set_attr
        push    ds
        xor     ax, ax
        mov     ds, ax
        xor     bx, bx
        xor     cx, cx                  ; CL = number shown
.p:     mov     ax, [bx + 0x400]
        or      ax, ax
        jz      .pn
        mov     si, s_com
        cmp     bx, 8
        jb      .pc
        mov     si, s_lpt
.pc:    call    pstr
        push    ax
        mov     al, bl
        cmp     al, 8
        jb      .pi
        sub     al, 8
.pi:    shr     al, 1
        add     al, '1'
        call    pchar
        mov     al, ' '
        call    pchar
        pop     ax
        call    phex3
        mov     al, ' '
        call    pchar
        call    pchar
        inc     cl
.pn:    add     bx, 2
        cmp     bx, 14
        jb      .p
        pop     ds
        or      cl, cl
        jnz     .pe
        mov     si, s_none
        call    pstr
.pe:    pop     es
        popa
        ret

; AX as three hex digits
phex3:  push    ax
        push    cx
        shl     ax, 4
        mov     cx, 3
        call    phexn
        pop     cx
        pop     ax
        ret

; BL = CMOS 10h -> as the drives are seen (A:/B: swapped by the option)
fd_swap:
        push    ax
        push    cx
        mov     cl, bl
        call    opt_all
        test    bl, OPT2_SWAPFD
        mov     bl, cl
        jz      .r
        rol     bl, 4
.r:     pop     cx
        pop     ax
        ret

; floppy type AL (CMOS nibble)
pfloppy:
        push    si
        push    bx
        cmp     al, 4
        jbe     .k
        xor     al, al
.k:     xor     bh, bh
        mov     bl, al
        shl     bx, 1
        mov     si, [cs:bx + v_floppy]
        call    pstr
        pop     bx
        pop     si
        ret

; the model of IDENTIFY data ES:DI, trailing blanks dropped
pmodel: pusha
        add     di, 54
        mov     cx, 40
.t:     mov     bx, cx
        dec     bx
        xor     bx, 1
        cmp     byte [es:di + bx], ' '
        ja      .tl
        loop    .t
.tl:    xor     dx, dx
        jcxz    .md
.m:     mov     bx, dx
        xor     bx, 1
        mov     al, [es:di + bx]
        cmp     al, ' '
        jb      .ms
        cmp     al, 0x7E
        jbe     .mo
.ms:    mov     al, '?'
.mo:    call    pchar
        inc     dx
        loop    .m
.md:    popa
        ret

; "  1986/16/63 -> DOS 993/32/63  977 MB" for record DS:SI
pgeom:  pusha
        mov     al, ' '
        call    pchar
        call    pchar
        mov     ax, [si + D_PC]
        call    pdec16
        mov     al, '/'
        call    pchar
        xor     ah, ah
        mov     al, [si + D_PH]
        call    pdec16
        mov     al, '/'
        call    pchar
        mov     al, [si + D_PS]
        call    pdec16
        test    byte [si + D_FLAGS], F_XLAT
        jz      .sz
        push    si
        mov     si, s_arrow
        call    pstr
        pop     si
        mov     ax, [si + D_LC]
        call    pdec16
        mov     al, '/'
        call    pchar
        xor     ah, ah
        mov     al, [si + D_LH]
        call    pdec16
        mov     al, '/'
        call    pchar
        mov     al, [si + D_LS]
        call    pdec16
.sz:    mov     al, ' '
        call    pchar
        call    pchar
        call    log_size
        mov     cx, 2048
        call    div32
        call    pdec
        push    si
        mov     si, s_mb
        call    pstr
        pop     si
        popa
        ret

; --------------------------------------------------- at INT 19h
post_final:
        pusha
        push    es
        ; the clock again: Award has set the speed (CPU Speed At Boot) by now
        mov     dx, ((R_CPU + 1) << 8) | C_VAL
        call    gotoxy
        mov     al, PC_VAL
        call    set_attr
        mov     cx, 8
        mov     al, ' '
        call    prep
        call    gotoxy
        call    cpu_mhz
        call    pdec16
        mov     si, s_mhz
        call    pstr
        ; coprocessor and video adapter: detected here, not taken from Award
        mov     dx, (R_CPU << 8) | C_VAL2
        call    clr_eol
        mov     al, PC_VAL
        call    set_attr
        call    gotoxy
        mov     si, s_287
        call    fpu_detect
        jnc     .np
        mov     si, s_none
.np:    call    pstr
        mov     dx, ((R_CPU + 1) << 8) | C_VAL2
        call    clr_eol
        call    gotoxy
        mov     al, PC_VAL
        call    set_attr
        call    video_detect
        call    pstr
        ; option ROMs C000-EFFF (2 KB steps)
        mov     dx, (R_ROM << 8) | C_VAL
        call    clr_eol
        call    gotoxy
        mov     al, PC_VAL
        call    set_attr
        mov     bx, 0xC000
        xor     cx, cx
.r:     mov     es, bx
        cmp     word [es:0], 0xAA55
        jne     .rn
        mov     ax, bx
        call    phex4
        mov     al, ' '
        call    pchar
        xor     ah, ah
        mov     al, [es:2]              ; size in 512-byte blocks
        inc     ax
        shr     ax, 1
        call    pdec16
        mov     al, 'K'
        call    pchar
        mov     al, ' '
        call    pchar
        call    pchar
        inc     cx
        xor     ah, ah
        mov     al, [es:2]
        add     ax, 3                   ; next 2 KB boundary after the ROM
        shr     ax, 2
        jnz     .sk
        inc     ax
.sk:    shl     ax, 7
        add     bx, ax
        jmp     short .rc
.rn:    add     bx, 0x80
.rc:    cmp     bx, 0xF000
        jb      .r
        jcxz    .no
        jmp     short .e
.no:    mov     si, s_none
        call    pstr
.e:     pop     es
        popa
        ret

; CF = no 80287. FNINIT / FNSTSW / FNSTCW without WAIT, as BIOSes do
; (without a coprocessor nothing answers and the words stay as they were)
FPUTMP  equ     0x05D0
fpu_detect:
        push    ax
        push    ds
        xor     ax, ax
        mov     ds, ax
        db      0xDB, 0xE3              ; fninit
        mov     word [FPUTMP], 0x5A5A
        db      0xDD, 0x3E              ; fnstsw [FPUTMP]
        dw      FPUTMP
        cmp     byte [FPUTMP], 0
        jne     .no
        db      0xD9, 0x3E              ; fnstcw [FPUTMP]
        dw      FPUTMP
        mov     ax, [FPUTMP]
        and     ax, 0x103F
        cmp     ax, 0x003F
        jne     .no
        clc
        jmp     short .r
.no:    stc
.r:     pop     ds
        pop     ax
        ret

; video adapter -> SI (VGA: INT 10h AX=1A00h, EGA: AH=12h BL=10h)
video_detect:
        pusha
        mov     ax, 0x1A00
        int     0x10
        cmp     al, 0x1A
        jne     .ega
        mov     si, pv_vga
        cmp     bl, 7
        je      .x
        cmp     bl, 8
        je      .x
        mov     si, pv_mcga
        cmp     bl, 0x0A
        jae     .x
.ega:   mov     ah, 0x12
        mov     bl, 0x10
        int     0x10
        mov     si, pv_ega
        cmp     bl, 0x10
        jne     .x
        push    ds
        xor     ax, ax
        mov     ds, ax
        cmp     byte [0x449], 7
        pop     ds
        mov     si, pv_cga
        jne     .x
        mov     si, pv_mda
.x:     mov     bp, sp
        mov     [bp + 2], si            ; SI of the PUSHA frame
        popa
        ret

; floppies from the CMOS, ports probed (before Award fills 40:00-40:0F)
post_early:
        pusha
        mov     al, 0x80 | 0x10
        call    cmos_rd
        mov     bl, al
        call    fd_swap
        mov     dx, (R_FD << 8) | C_VAL
        call    clr_eol
        mov     al, PC_LBL
        mov     si, s_fdb
        mov     dl, C_LBL2
        call    atxy
        mov     al, PC_VAL
        call    set_attr
        mov     dl, C_VAL
        call    gotoxy
        mov     al, bl
        shr     al, 4
        call    pfloppy
        mov     dl, C_VAL2
        call    gotoxy
        mov     al, bl
        and     al, 0x0F
        call    pfloppy
        mov     dx, (R_PORT << 8) | C_VAL
        call    clr_eol
        call    gotoxy
        mov     al, PC_VAL
        call    set_attr
        xor     cx, cx                  ; shown
        mov     di, '1'                 ; next number
        mov     si, com_ports
.c:     mov     dx, [cs:si]
        or      dx, dx
        jz      .lpt
        add     dx, 3                   ; LCR: write, read back, restore
        in      al, dx
        mov     ah, al
        mov     al, 0x1A
        out     dx, al
        jmp     short $+2
        in      al, dx
        xchg    al, ah
        out     dx, al
        cmp     ah, 0x1A
        jne     .cn
        dec     dx
        in      al, dx                  ; IIR: bits 4-5 are 0
        test    al, 0x30
        jnz     .cn
        push    si
        mov     si, s_com
        call    pstr
        pop     si
        mov     ax, di
        call    pchar
        inc     di
        mov     al, ' '
        call    pchar
        mov     ax, [cs:si]
        call    phex3
        mov     al, ' '
        call    pchar
        call    pchar
        inc     cx
.cn:    add     si, 3
        jmp     .c
.lpt:   mov     si, lpt_ports
        mov     di, '1'
.l:     mov     dx, [cs:si]
        or      dx, dx
        jz      .e
        in      al, dx
        mov     ah, al
        mov     al, 0xAA
        out     dx, al
        jmp     short $+2
        in      al, dx
        xchg    al, ah
        out     dx, al
        cmp     ah, 0xAA
        jne     .ln
        push    si
        mov     si, s_lpt
        call    pstr
        pop     si
        mov     ax, di
        call    pchar
        inc     di
        mov     al, ' '
        call    pchar
        mov     ax, [cs:si]
        call    phex3
        mov     al, ' '
        call    pchar
        call    pchar
        inc     cx
.ln:    add     si, 3
        jmp     .l
.e:     jcxz    .no
        jmp     short .hd
.no:    mov     si, s_none
        call    pstr
.hd:    ; disks that are not on Auto: known from the CMOS already
        xor     ch, ch                  ; CH = unit 0 (C:) / 1 (D:)
.u:     call    opt_get
        mov     ah, OPT_NOAUTOC
        or      ch, ch
        jz      .ua
        mov     ah, OPT_NOAUTOD
.ua:    test    al, ah
        jz      .un                     ; Auto: shown after IDENTIFY
        mov     al, 0x80 | 0x12
        call    cmos_rd
        or      ch, ch
        jnz     .lo
        shr     al, 4
.lo:    and     al, 0x0F
        cmp     al, 0x0F
        jne     .ty
        mov     al, 0x80 | 0x19
        add     al, ch
        call    cmos_rd
.ty:    mov     dh, ch
        shl     dh, 1
        add     dh, R_HD
        mov     dl, C_VAL
        call    clr_eol
        push    ax
        mov     al, PC_VAL
        call    set_attr
        call    gotoxy
        pop     ax
        mov     si, s_none
        or      al, al
        jz      .tn
        push    ax
        mov     al, PC_TAG
        call    set_attr
        mov     si, s_tagtyp
        call    pstr
        mov     al, PC_VAL
        call    set_attr
        mov     al, ' '
        call    pchar
        mov     si, s_type
        call    pstr
        pop     ax
        xor     ah, ah
        call    pdec16
        jmp     short .un
.tn:    call    pstr
.un:    inc     ch
        cmp     ch, 2
        jb      .u
        popa
        ret
com_ports: dw 0x3F8
        db '1'
        dw 0x2F8
        db '2'
        dw 0x3E8
        db '3'
        dw 0x2E8
        db '4'
        dw 0
lpt_ports: dw 0x3BC
        db '1'
        dw 0x378
        db '1'
        dw 0x278
        db '2'
        dw 0
pv_vga:   db 'VGA', 0
pv_mcga:  db 'MCGA', 0
pv_ega:   db 'EGA', 0
pv_cga:   db 'CGA', 0
pv_mda:   db 'Monochrome', 0

; --------------------------------------------------- CPU clock
; AAM (16 clocks) four times and LOOP, run from RAM; timed with PIT
; channel 2. Rounded to whole MHz. -> AX
cpu_mhz:
        push    bx
        push    cx
        push    dx
        push    si
        push    di
        push    ds
        push    es
        xor     ax, ax
        mov     es, ax
        mov     di, CLKCODE
        push    cs
        pop     ds
        mov     si, clk_loop
        mov     cx, clk_loop_e - clk_loop
        cld
        rep     movsb
        pushf
        cli
        in      al, 0x61
        and     al, 0xFC                ; gate off, speaker off
        out     0x61, al
        mov     al, 0xB0                ; channel 2, lo/hi, mode 0
        out     0x43, al
        mov     al, 0xFF
        out     0x42, al
        jmp     short $+2
        out     0x42, al
        in      al, 0x61
        or      al, 1                   ; gate on: counting starts
        out     0x61, al
        mov     cx, CLK_N
        call    0:CLKCODE
        mov     al, 0x80                ; latch channel 2
        out     0x43, al
        jmp     short $+2
        in      al, 0x42
        mov     ah, al
        jmp     short $+2
        in      al, 0x42
        xchg    al, ah
        mov     bx, ax
        in      al, 0x61
        and     al, 0xFC
        out     0x61, al
        popf
        not     bx                      ; elapsed ticks = FFFFh - count
        or      bx, bx
        jz      .z
        ; MHz*10 = CLK_N * clocks * 1.193182 / ticks
        mov     ax, CLK_K & 0xFFFF
        mov     dx, CLK_K >> 16
        mov     cx, bx
        call    div32
        add     ax, 5
        adc     dx, 0
        mov     cx, 10
        call    div32
        jmp     short .x
.z:     xor     ax, ax
.x:     pop     es
        pop     ds
        pop     di
        pop     si
        pop     dx
        pop     cx
        pop     bx
        ret
CLK_N   equ     2000
CLK_K   equ     CLK_N * 76 * 11932 / 1000      ; (16*4 + LOOP ~10 + refill ~2) * 1.1932 * 10
clk_loop:
        aam
        aam
        aam
        aam
        loop    clk_loop
        retf
clk_loop_e:

; --------------------------------------------------- texts
post_lbl:
        dw      (R_CPU << 8) | 2,       s_l_cpu
        dw      ((R_CPU+1) << 8) | 2,   s_l_clock
        dw      ((R_CPU+2) << 8) | 2,   s_l_chip
        dw      ((R_CPU+3) << 8) | 2,   s_l_bios
        dw      (R_CPU << 8) | C_LBL2,  s_l_fpu
        dw      ((R_CPU+1) << 8) | C_LBL2, s_l_video
        dw      ((R_CPU+2) << 8) | C_LBL2, s_l_boot
        dw      ((R_CPU+3) << 8) | C_LBL2, s_l_rtc
        dw      (R_MEM << 8) | 2,       s_l_mem
        dw      (R_FD << 8) | 2,        s_fda
        dw      (R_FD << 8) | C_LBL2,   s_fdb
        dw      (R_HD << 8) | 2,        s_diskc
        dw      ((R_HD+2) << 8) | 2,    s_diskd
        dw      (R_PORT << 8) | 2,      s_l_ports
        dw      (R_ROM << 8) | 2,       s_l_roms
        dw      0xFFFF

s_hdr1:   db 'Award 286 BIOS 3.03 ', 0xFE, ' Power-On Self Test', 0
s_hdr2:   db 'Auva 286 extension ', VERSION_STR, ' '
s_hdr2_e: db 0
s_l_cpu:  db 'Processor', 0
s_l_clock: db 'Clock', 0
s_l_chip: db 'Chipset', 0
s_l_bios: db 'BIOS', 0
s_l_fpu:  db 'Coprocessor', 0
s_l_video: db 'Display', 0
s_l_boot: db 'Boot from', 0
s_l_rtc:  db 'RTC battery', 0
s_l_mem:  db 'Memory', 0
s_fda:    db 'Floppy A:', 0
s_fdb:    db 'Floppy B:', 0
s_diskc:  db 'Disk C:', 0
s_diskd:  db 'Disk D:', 0
s_l_ports: db 'Ports', 0
s_l_roms: db 'Option ROMs', 0
s_286:    db '80286', 0
s_287:    db '80287', 0
s_mhz:    db ' MHz', 0
s_chipset: db 'Headland G2 GC101/GC102', 0
s_biosid: db 'Award 10/20/87 ', 0xFE, ' ext ', VERSION_STR, 0
s_dots:   db '...', 0
s_autod:  db 'Auto discovery', 0
s_ok:     db 'OK', 0
s_low:    db 'Low', 0
s_kb:     db ' KB  ', 0
s_none:   db 'None', 0
s_tagide: db 'IDE:', 0
s_tagtyp: db 'HDD:', 0
s_auto:   db 'Auto', 0
s_user:   db 'Type', 0
s_type:   db 'Setup type ', 0
s_arrow:  db ' ', 0x1A, ' DOS ', 0
s_mb:     db ' MB', 0
s_com:    db 'COM', 0
s_lpt:    db 'LPT', 0
s_hitdel: db 'Hit <DEL> to run SETUP, <F11> for BOOT MENU', 0
s_f1:     db 'Press <F1> to continue, <DEL> for SETUP, <F11> for BOOT MENU', 0
