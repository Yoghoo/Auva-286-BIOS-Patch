; Auva 286 BIOS extension -- Copyright (c) 2026 Yoghoo -- MIT License (see LICENSE)
; ============================================================== IDE basics
; status 0FFh: no controller (floating bus)

; wait until BSY = 0. BX = timeout units. AL = status, CF on timeout
ide_wait:
        push    cx
        push    dx
        mov     dx, 0x1F7
.o:     xor     cx, cx
.i:     in      al, dx
        cmp     al, 0xFF
        je      .to
        test    al, 0x80
        jz      .ok
        loop    .i
        dec     bx
        jnz     .o
.to:    stc
        jmp     short .x
.ok:    clc
.x:     pop     dx
        pop     cx
        ret

; wait until BSY = 0 and (DRQ or ERR). BX = timeout units. AL = status, CF timeout
ide_wait_drq:
        push    cx
        push    dx
        mov     dx, 0x1F7
.o:     xor     cx, cx
.i:     in      al, dx
        cmp     al, 0xFF
        je      .to
        test    al, 0x80
        jnz     .n
        test    al, 0x09
        jnz     .ok
.n:     loop    .i
        dec     bx
        jnz     .o
.to:    stc
        jmp     short .x
.ok:    clc
.x:     pop     dx
        pop     cx
        ret

; 400 ns after a drive select
ide_delay:
        push    ax
        push    dx
        mov     dx, 0x3F6
        in      al, dx
        in      al, dx
        in      al, dx
        in      al, dx
        pop     dx
        pop     ax
        ret

; select: AL = drive/head register value
ide_select:
        push    dx
        mov     dx, 0x1F6
        out     dx, al
        pop     dx
        jmp     ide_delay

; IDENTIFY DEVICE. AL = 0 master, 10h slave. ES:DI = 512-byte buffer.
; CF = 1: no ATA drive. Keeps every register but AX.
ide_identify:
        push    bx
        push    cx
        push    dx
        push    di
        mov     ah, al
        mov     dx, 0x1F7
        in      al, dx
        cmp     al, 0xFF                ; no controller at all
        je      .no
        mov     al, ah
        or      al, 0xA0
        call    ide_select
        mov     dx, 0x1F7
        in      al, dx
        cmp     al, 0xFF
        je      .no
        or      al, al                  ; nothing answers for this drive
        jz      .no
        ; a register that a missing drive cannot keep (sector count)
        mov     dx, 0x1F2
        mov     al, 0x55
        out     dx, al
        inc     dx
        mov     al, 0xAA
        out     dx, al
        dec     dx
        in      al, dx
        cmp     al, 0x55
        jne     .no2                    ; (checked again after BSY below)
.chk:   mov     bx, TO_READY
        call    ide_wait
        jc      .no
        mov     dx, 0x1F1
        xor     al, al
        out     dx, al                  ; features = 0
        mov     dx, 0x1F7
        mov     al, 0xEC
        out     dx, al
        mov     bx, TO_IDENT
        call    ide_wait_drq
        jc      .no
        test    al, 0x01                ; ERR: ATAPI or not a disk
        jnz     .no
        mov     dx, 0x1F0
        mov     cx, 256
        rep     insw
        mov     bx, TO_CMD
        call    ide_wait
        pop     di
        push    di
        mov     ax, [es:di + 2]         ; cylinders
        or      ax, ax
        jz      .no
        mov     ax, [es:di + 6]         ; heads 1-16
        dec     ax
        cmp     ax, 15
        ja      .no
        mov     ax, [es:di + 12]        ; sectors 1-63
        dec     ax
        cmp     ax, 62
        ja      .no
        clc
        jmp     short .x
.no2:   ; the drive may still be busy (spinning up) and ignore writes:
        ; then wait and try once more
        mov     dx, 0x1F7
        in      al, dx
        test    al, 0x80
        jz      .no
        mov     bx, TO_READY
        call    ide_wait
        jc      .no
        mov     dx, 0x1F2
        mov     al, 0x55
        out     dx, al
        in      al, dx
        cmp     al, 0x55
        je      .chk
.no:    stc
.x:     pop     di
        pop     dx
        pop     cx
        pop     bx
        ret

; ============================================================== geometry
; Fill the drive record DS:SI from the IDENTIFY data ES:DI.
; No translation up to 1024 cylinders; above: LBA-assist geometry
; (63 sectors, 16/32/64/128/255 heads by capacity), at most 1024 cylinders,
; which is the same as ECHS for the usual 16-head, 63-sector drives.
geom_ident:
        pusha
        mov     byte [si + D_FLAGS], F_PRESENT
        mov     byte [si + D_TYPE], 0
        mov     ax, [es:di + 2]
        mov     [si + D_PC], ax
        mov     al, [es:di + 6]
        mov     [si + D_PH], al
        mov     al, [es:di + 12]
        mov     [si + D_PS], al
        ; total sectors: LBA count if the drive supports LBA, else C*H*S
        test    byte [es:di + 99], 0x02 ; word 49 bit 9
        jz      .chs
        mov     ax, [es:di + 120]
        mov     dx, [es:di + 122]
        mov     cx, ax
        or      cx, dx
        jz      .chs
        or      byte [si + D_FLAGS], F_LBA
        jmp     short .tot
.chs:   mov     al, [si + D_PH]
        mul     byte [si + D_PS]        ; AX = H*S
        mul     word [si + D_PC]        ; DX:AX
.tot:   mov     [si + D_TOT], ax
        mov     [si + D_TOT + 2], dx
.core:  cmp     word [si + D_PC], 1024
        ja      .xl
        ; Disk Translation LBA: LBA-assist for every LBA drive (as newer PCs)
        test    byte [si + D_FLAGS], F_LBA
        jz      .nox
        call    opt3_get
        test    al, OPT3_LBAXL
        jnz     .xl
.nox:
        ; no translation
        and     byte [si + D_FLAGS], ~F_LBA
        mov     ax, [si + D_PC]
        mov     [si + D_LC], ax
        mov     al, [si + D_PH]
        mov     [si + D_LH], al
        mov     al, [si + D_PS]
        mov     [si + D_LS], al
        popa
        ret
.xl:    or      byte [si + D_FLAGS], F_XLAT
        mov     byte [si + D_LS], 63
        ; heads by capacity: <= 1024*H*63 sectors for H = 16, 32, 64, 128
        mov     cx, 16
.h:     mov     ax, 1024 * 63 / 16      ; 4032 = 1024*63 / 16
        mul     cx                      ; DX:AX = 4032 * H ...
        mov     bx, ax                  ; ... times 16 = 1024 * 63 * H
        mov     ax, dx
        mov     bp, 16
        mul     bp
        xchg    ax, bx
        mul     bp
        add     dx, bx                  ; DX:AX = 1024*63*H
        cmp     dx, [si + D_TOT + 2]
        ja      .hok
        jb      .hn
        cmp     ax, [si + D_TOT]
        jae     .hok
.hn:    shl     cx, 1
        cmp     cx, 256
        jb      .h
        mov     cx, 255
.hok:   mov     [si + D_LH], cl
        ; cylinders = total / (H * 63), at most 1024
        mov     al, cl
        mov     ah, 63
        mul     ah                      ; AX = H*63 (<= 16065)
        mov     cx, ax
        mov     ax, [si + D_TOT]
        mov     dx, [si + D_TOT + 2]
        call    div32
        or      dx, dx
        jnz     .cmax
        cmp     ax, 1024
        jbe     .cok
.cmax:  mov     ax, 1024
.cok:   mov     [si + D_LC], ax
        popa
        ret

; geometry from D_PC/D_PH/D_PS/D_TOT (and F_LBA) of record DS:SI
geom_core:
        pusha
        jmp     geom_ident.core

; Fill the record DS:SI from setup type AL (1-41 from the ROM table, 47 =
; user type from CMOS 1Bh-23h / 24h-2Ch), AH = unit (0/1). CF if none.
geom_type:
        pusha
        mov     byte [si + D_FLAGS], 0
        cmp     al, 47
        je      .user
        or      al, al
        jz      .no
        cmp     al, AWARD_NTYPES
        ja      .no
        mov     [si + D_TYPE], al
        dec     al
        mov     ah, 16
        mul     ah
        mov     bx, ax
        mov     ax, [cs:bx + AWARD_TYPES]       ; cylinders
        or      ax, ax
        jz      .no
        mov     [si + D_PC], ax
        mov     al, [cs:bx + AWARD_TYPES + 2]   ; heads
        mov     [si + D_PH], al
        mov     al, [cs:bx + AWARD_TYPES + 14]  ; sectors
        mov     [si + D_PS], al
        jmp     short .fin
.user:  mov     [si + D_TYPE], al
        mov     bl, ah
        mov     al, 9
        mul     bl
        add     al, 0x80 | CM_USER
        mov     bl, al                  ; BL = CMOS index of the cylinders
        call    ucmos_rd
        mov     cl, al
        mov     al, bl
        inc     al
        call    ucmos_rd
        mov     ch, al
        jcxz    .no
        mov     [si + D_PC], cx
        mov     al, bl
        add     al, 2
        call    ucmos_rd
        or      al, al
        jz      .no
        cmp     al, 16
        ja      .no
        mov     [si + D_PH], al
        mov     al, bl
        add     al, 8
        call    ucmos_rd
        or      al, al
        jz      .no
        cmp     al, 63
        ja      .no
        mov     [si + D_PS], al
.fin:   mov     byte [si + D_FLAGS], F_PRESENT
        mov     al, [si + D_PH]
        mul     byte [si + D_PS]
        mul     word [si + D_PC]
        mov     [si + D_TOT], ax
        mov     [si + D_TOT + 2], dx
        popa
        call    geom_core
        clc
        ret
.no:    popa
        stc
        ret

; DX:AX = logical capacity in sectors of record DS:SI (LC*LH*LS)
log_size:
        push    bx
        mov     al, [si + D_LH]
        mul     byte [si + D_LS]
        mul     word [si + D_LC]
        pop     bx
        ret

