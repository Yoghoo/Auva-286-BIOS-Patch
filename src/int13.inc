; Auva 286 BIOS extension -- Copyright (c) 2026 Yoghoo -- MIT License (see LICENSE)
; ============================================================== INT 13h
; Fixed disks 80h/81h. Everything else goes to the floppy code (INT 40h).
; Frame after the pushes: BP+0 AX, +2 BX, +4 CX, +6 DX, +8 SI, +10 DI,
; +12 ES, +14 DS, +16 BP, +18 IP, +20 CS, +22 FLAGS
F_AX    equ 0
F_AL    equ 0
F_AH    equ 1
F_BX    equ 2
F_CX    equ 4
F_CL    equ 4
F_CH    equ 5
F_DX    equ 6
F_DL    equ 6
F_DH    equ 7
F_ES    equ 12
F_FL    equ 22

; with "Swap Floppy Drives": diskette 0 <-> 1
ext_int13_swap:
        cmp     dl, 0x80
        jae     ext_int13
        sti
        cmp     dl, 1
        ja      ext_int13
        push    bp
        mov     bp, sp
        push    ax                      ; [BP-1] = the function
        xor     dl, 1
        int     0x40
        pushf
        cmp     byte [bp - 1], 0x08     ; 08h returns the drive count in DL
        je      .k
        xor     dl, 1
.k:     popf
        lea     sp, [bp]
        pop     bp
        retf    2

ext_int13:
        sti
        cmp     dl, 0x80
        jae     .hd
        int     0x40
        retf    2
.hd:    push    bp
        push    ds
        push    es
        push    di
        push    si
        push    dx
        push    cx
        push    bx
        push    ax
        mov     bp, sp
        cld
        xor     ax, ax
        mov     ds, ax
        mov     bl, [0x475]             ; number of drives
        cmp     word [BDA_HDMAG], HDMAGIC
        jne     .bad
        mov     ds, [BDA_HDSEG]
        mov     al, [bp + F_AH]
        cmp     al, 0x00
        je      .reset
        cmp     al, 0x0D
        je      .reset
        mov     ah, dl
        sub     ah, 0x80
        cmp     ah, bl
        jb      .ok
        ; no such drive
        cmp     al, 0x08
        jne     .n15
        mov     word [bp + F_CX], 0
        mov     word [bp + F_DX], 0
        mov     ah, 0x07
        jmp     .exit
.n15:   cmp     al, 0x15
        jne     .bad
        xor     ah, ah                  ; "no drive", CF = 0
        mov     [bp + F_AH], ah
        and     byte [bp + F_FL], 0xFE
        jmp     .pop
.bad:   mov     ah, 0x01
        jmp     .exit
.ok:    ; SI = drive record
        mov     al, ah
        mov     ah, DRV_SIZE
        mul     ah
        add     ax, HD_DRV
        mov     si, ax
        mov     al, [bp + F_AH]
        cmp     al, 0x41
        jb      .std
        cmp     al, 0x48
        ja      .bad
        sub     al, 0x41                ; extensions 41h-48h
        xor     ah, ah
        mov     bx, ax
        shl     bx, 1
        jmp     [cs:bx + i13xtab]
.std:   cmp     al, 0x15
        ja      .bad
        xor     ah, ah
        mov     bx, ax
        shl     bx, 1
        jmp     [cs:bx + i13tab]
.reset: call    hd_reset
        jmp     .exit

; AH = status. Sets 40:74, the caller's AH and CF.
.exit:  push    ds
        xor     bx, bx
        mov     ds, bx
        mov     [0x474], ah
        pop     ds
        mov     [bp + F_AH], ah
        or      ah, ah
        jz      .cf0
        or      byte [bp + F_FL], 0x01
        jmp     short .pop
.cf0:   and     byte [bp + F_FL], 0xFE
.pop:   pop     ax
        pop     bx
        pop     cx
        pop     dx
        pop     si
        pop     di
        pop     es
        pop     ds
        pop     bp
        iret

i13tab: dw      ext_int13.reset         ; 00 reset
        dw      i13_status              ; 01
        dw      i13_read                ; 02
        dw      i13_write               ; 03
        dw      i13_verify              ; 04
        dw      i13_ok                  ; 05 format track: nothing to do on IDE
        dw      ext_int13.bad           ; 06
        dw      ext_int13.bad           ; 07
        dw      i13_params              ; 08
        dw      i13_init                ; 09
        dw      ext_int13.bad           ; 0A read long
        dw      ext_int13.bad           ; 0B write long
        dw      i13_seek                ; 0C
        dw      ext_int13.reset         ; 0D
        dw      ext_int13.bad           ; 0E
        dw      ext_int13.bad           ; 0F
        dw      i13_ready               ; 10
        dw      i13_ok                  ; 11 recalibrate
        dw      ext_int13.bad           ; 12
        dw      ext_int13.bad           ; 13
        dw      i13_ok                  ; 14 controller diagnostic
        dw      i13_type                ; 15

i13_ok: xor     ah, ah
        jmp     ext_int13.exit

; ---------------------------------------------------------- extensions
; EDD 1.1 subset "fixed disk access": 41h-44h, 47h, 48h. The packet DS:SI
; = 10h, 0, count (word), buffer offset, segment, LBA (qword).
F_SI    equ 8
F_DS    equ 14
i13xtab: dw     i13x_check              ; 41
        dw      i13x_read               ; 42
        dw      i13x_write              ; 43
        dw      i13x_verify             ; 44
        dw      ext_int13.bad           ; 45 lock
        dw      ext_int13.bad           ; 46 eject
        dw      i13x_seek               ; 47
        dw      i13x_params             ; 48

i13x_check:
        cmp     word [bp + F_BX], 0x55AA
        jne     .b
        mov     word [bp + F_BX], 0xAA55
        mov     word [bp + F_CX], 0x0001 ; fixed disk access subset
        mov     byte [bp + F_AH], 0x01  ; EDD 1.x
        and     byte [bp + F_FL], 0xFE
        jmp     ext_int13.pop
.b:     jmp     ext_int13.bad

; ES:DI = the caller's packet; DX:AX = its LBA; CF + AH = 01h if it is
; beyond the disk, CX = count
x_packet:
        mov     es, [bp + F_DS]
        mov     di, [bp + F_SI]
        mov     cx, [es:di + 2]
        mov     ax, [es:di + 12]
        or      ax, [es:di + 14]
        jnz     .bad
        mov     ax, [es:di + 8]
        mov     dx, [es:di + 10]
        ; LBA + count <= total
        push    ax
        push    dx
        add     ax, cx
        adc     dx, 0
        cmp     dx, [si + D_TOT + 2]
        ja      .bad2
        jb      .ok
        cmp     ax, [si + D_TOT]
        ja      .bad2
.ok:    pop     dx
        pop     ax
        clc
        ret
.bad2:  pop     dx
        pop     ax
.bad:   mov     ah, 0x01
        stc
        ret

i13x_seek:
        call    x_packet
        jc      .e
        xor     ah, ah
.e:     jmp     ext_int13.exit

i13x_verify:
        mov     dl, 0x40
        jmp     short i13x_rw
i13x_write:
        mov     dl, 0x30
        jmp     short i13x_rw
i13x_read:
        mov     dl, 0x20
i13x_rw:
        push    dx
        call    x_packet
        pop     bx                      ; BL = command
        jc      .e
        jcxz    .zero
        cmp     cx, 127
        ja      .bad
        mov     [X_LBA], ax
        mov     [X_LBA + 2], dx
        mov     [X_DAP], di
        mov     [X_DAP + 2], es
        mov     ax, [bp + F_AX]
        mov     [X_SAVEAX], ax
        mov     ax, [bp + F_BX]
        mov     [X_SAVEBX], ax
        mov     ax, [bp + F_ES]
        mov     [X_SAVEES], ax
        mov     [bp + F_AL], cl         ; the frame as for 02h/03h/04h
        mov     ax, [es:di + 4]
        mov     [bp + F_BX], ax
        mov     ax, [es:di + 6]
        mov     [bp + F_ES], ax
        mov     byte [X_MODE], 1
        mov     dl, bl
        jmp     xfer
.zero:  xor     ah, ah
.e:     jmp     ext_int13.exit
.bad:   mov     ah, 0x01
        jmp     .e

i13x_params:
        mov     es, [bp + F_DS]
        mov     di, [bp + F_SI]
        cmp     word [es:di], 0x1A
        jb      .bad
        mov     word [es:di], 0x1A
        mov     word [es:di + 2], 0x0002 ; CHS information valid
        mov     ax, [si + D_LC]
        mov     [es:di + 4], ax
        xor     ax, ax
        mov     [es:di + 6], ax
        mov     [es:di + 10], ax
        mov     [es:di + 14], ax
        mov     [es:di + 22], ax
        mov     [es:di + 20], ax
        mov     al, [si + D_LH]
        mov     [es:di + 8], ax
        mov     al, [si + D_LS]
        mov     [es:di + 12], ax
        mov     ax, [si + D_TOT]
        mov     [es:di + 16], ax
        mov     ax, [si + D_TOT + 2]
        mov     [es:di + 18], ax
        mov     word [es:di + 24], 512
        xor     ah, ah
        jmp     ext_int13.exit
.bad:   mov     ah, 0x01
        jmp     ext_int13.exit

i13_status:
        push    ds
        xor     ax, ax
        mov     ds, ax
        mov     al, [0x474]
        pop     ds
        mov     [bp + F_AL], al
        xor     ah, ah
        jmp     ext_int13.exit

i13_params:
        mov     ax, [si + D_LC]
        sub     ax, 2                   ; as Award: the last cylinder is kept back
        jnc     .c
        xor     ax, ax
.c:     mov     cl, ah
        shl     cl, 6
        or      cl, [si + D_LS]
        mov     ch, al
        mov     [bp + F_CX], cx
        mov     dh, [si + D_LH]
        dec     dh
        push    ds
        xor     ax, ax
        mov     ds, ax
        mov     dl, [0x475]
        pop     ds
        mov     [bp + F_DX], dx
        mov     byte [bp + F_AL], 0
        xor     ah, ah
        jmp     ext_int13.exit

i13_type:
        mov     ax, [si + D_LC]
        dec     ax
        mov     cx, ax
        mov     al, [si + D_LH]
        mul     byte [si + D_LS]
        mul     cx
        mov     [bp + F_CX], dx
        mov     [bp + F_DX], ax
        mov     byte [bp + F_AH], 3
        and     byte [bp + F_FL], 0xFE
        push    ds
        xor     ax, ax
        mov     ds, ax
        mov     [0x474], al
        pop     ds
        jmp     ext_int13.pop

i13_init:
        call    hd_initp
        jmp     ext_int13.exit

i13_ready:
        call    sel_drive
        jmp     ext_int13.exit

i13_seek:
        mov     byte [bp + F_AL], 1     ; (for the range check only)
        call    hd_addr
        jc      .e
        xor     ah, ah
.e:     jmp     ext_int13.exit

; ---------------------------------------------------------- read / write
i13_verify:
        mov     dl, 0x40
        jmp     short xfer
i13_write:
        mov     dl, 0x30
        jmp     short xfer
i13_read:
        mov     dl, 0x20
xfer:   mov     al, [bp + F_AL]
        or      al, al
        jz      .bad
        cmp     al, 128
        ja      .bad
        push    dx
        call    hd_addr                 ; drive selected, task file written
        pop     dx
        jc      .ex
        ; block mode: READ / WRITE MULTIPLE
        mov     al, dl
        cmp     byte [si + D_MULT], 2
        jb      .cmd
        cmp     al, 0x20
        jne     .c5
        mov     al, 0xC4
.c5:    cmp     al, 0x30
        jne     .cmd
        mov     al, 0xC5
.cmd:   mov     dx, 0x1F7
        out     dx, al                  ; the command
        xor     cx, cx
        mov     cl, [bp + F_AL]         ; sectors
        mov     byte [bp + F_AL], 0     ; done so far
        cmp     al, 0x40
        je      .ver
        ; buffer ES:DI, normalised
        mov     di, [bp + F_BX]
        mov     bx, di
        shr     bx, 4
        add     bx, [bp + F_ES]
        mov     es, bx
        and     di, 0x0F
        cmp     al, 0x30
        je      .wr
        cmp     al, 0xC5
        je      .wr
.rd:    mov     bx, TO_CMD
        call    ide_wait_drq
        jc      .to
        test    al, 0x21                ; ERR / DF
        jnz     .err
        call    .blk                    ; BX = sectors in this DRQ block
        push    cx
        mov     cx, bx
        shl     cx, 8                   ; words
        mov     dx, 0x1F0
        rep     insw
        pop     cx
        add     [bp + F_AL], bl
        sub     cx, bx
        call    .norm
        or      cx, cx
        jnz     .rd
        jmp     short .fin
.wr:    mov     bx, TO_CMD
        call    ide_wait_drq
        jc      .to
        test    al, 0x21
        jnz     .err
        call    .blk
        push    cx
        push    ds
        push    si
        push    es
        pop     ds
        mov     si, di
        mov     cx, bx
        shl     cx, 8
        mov     dx, 0x1F0
        rep     outsw
        mov     di, si
        pop     si
        pop     ds
        pop     cx
        add     [bp + F_AL], bl
        sub     cx, bx
        call    .norm
        or      cx, cx
        jnz     .wr
        jmp     short .fin
.ver:   mov     bx, TO_CMD * 4
        call    ide_wait
        jc      .to
        test    al, 0x21
        jnz     .err
        mov     al, cl
        mov     [bp + F_AL], al
        xor     ah, ah
        jmp     short .ex
.blk:   ; sectors of the next DRQ block: min(CX, D_MULT), at least 1
        xor     bh, bh
        mov     bl, [si + D_MULT]
        cmp     bl, 2
        jae     .b1
        mov     bl, 1
.b1:    cmp     bx, cx
        jbe     .b2
        mov     bx, cx
.b2:    ret
.fin:   mov     bx, TO_CMD
        call    ide_wait
        jc      .to
        test    al, 0x21
        jnz     .err
        xor     ah, ah
.ex:    cmp     byte [X_MODE], 0
        je      .ex2
        ; extended call: sectors done into the packet, caller's AL/BX/ES back
        mov     byte [X_MODE], 0
        push    ax
        les     di, [X_DAP]
        mov     al, [bp + F_AL]
        xor     ah, ah
        mov     [es:di + 2], ax
        mov     ax, [X_SAVEAX]
        mov     [bp + F_AX], ax
        mov     ax, [X_SAVEBX]
        mov     [bp + F_BX], ax
        mov     ax, [X_SAVEES]
        mov     [bp + F_ES], ax
        pop     ax
.ex2:   jmp     ext_int13.exit
.bad:   mov     ah, 0x01
        jmp     .ex
.to:    mov     ah, 0x80
        jmp     .ex
.err:   call    ata_err
        jmp     .ex
.norm:  ; ES:DI -> ES:DI with DI < 16
        push    ax
        mov     ax, di
        shr     ax, 4
        mov     bx, es
        add     bx, ax
        mov     es, bx
        and     di, 0x0F
        pop     ax
        ret

; AL = status with ERR or DF -> AH = INT 13h status
ata_err:
        test    al, 0x20
        mov     ah, 0xCC                ; write fault
        jnz     .r
        mov     dx, 0x1F1
        in      al, dx
        mov     ah, 0x0A                ; bad block
        test    al, 0x80
        jnz     .r
        mov     ah, 0x10                ; uncorrectable data error
        test    al, 0x40
        jnz     .r
        mov     ah, 0x04                ; sector not found
        test    al, 0x10
        jnz     .r
        mov     ah, 0x01                ; aborted command
        test    al, 0x04
        jnz     .r
        mov     ah, 0x40                ; track 0 not found
        test    al, 0x02
        jnz     .r
        mov     ah, 0x02                ; address mark not found
        test    al, 0x01
        jnz     .r
        mov     ah, 0xE0                ; status error
.r:     ret

; select the drive of record DS:SI and wait until it is ready. AH = status
sel_drive:
        mov     al, [si + D_FLAGS]
        and     al, F_SLAVE
        or      al, 0xA0
        call    ide_select
        mov     bx, TO_CMD
        call    ide_wait
        mov     ah, 0x80
        jc      .r
        mov     ah, 0xAA                ; drive not ready
        test    al, 0x40
        jz      .r
        xor     ah, ah
.r:     ret

; Task file from the caller's CX / DH and AL (count), record DS:SI.
; Translation: LBA = (C * LH + H) * LS + S - 1, then LBA or physical CHS.
; CF + AH = status on error.
hd_addr:
        call    sel_drive
        or      ah, ah
        jnz     .fail
        cmp     byte [X_MODE], 0
        je      .cxs
        mov     ax, [X_LBA]             ; extended call: the LBA as given
        mov     dx, [X_LBA + 2]
        test    byte [si + D_FLAGS], F_LBA
        jz      .tochs
        jmp     short .lba
.cxs:
        ; C, H, S of the call
        mov     cl, [bp + F_CL]
        mov     bl, cl
        and     bl, 0x3F                ; S
        jz      .nf
        cmp     bl, [si + D_LS]
        ja      .nf
        mov     al, [bp + F_CH]
        mov     ah, cl
        shr     ah, 6                   ; AX = C
        cmp     ax, [si + D_LC]
        jae     .nf
        mov     bh, [bp + F_DH]         ; H
        cmp     bh, [si + D_LH]
        jae     .nf
        test    byte [si + D_FLAGS], F_XLAT
        jnz     .xl
        ; as given: physical CHS
        mov     cx, ax
        mov     al, bl
        jmp     .chs
.xl:    ; LBA = (C*LH + H) * LS + S - 1
        push    bx
        mov     cl, [si + D_LH]
        xor     ch, ch
        mul     cx                      ; DX:AX = C*LH
        mov     cl, bh
        add     ax, cx
        adc     dx, 0
        mov     cl, [si + D_LS]         ; CX = LS
        mov     bx, ax
        mov     ax, dx
        mul     cx                      ; high * LS (fits: < 2^24 total)
        xchg    ax, bx
        mul     cx
        add     dx, bx                  ; DX:AX
        pop     bx
        xor     bh, bh
        dec     bx
        add     ax, bx
        adc     dx, 0                   ; DX:AX = LBA
        test    byte [si + D_FLAGS], F_LBA
        jz      .tochs
        ; LBA 28: 1F3 = bits 0-7, 1F4 = 8-15, 1F5 = 16-23, 1F6 = 24-27
.lba:   push    ax
        mov     al, [bp + F_AL]
        mov     cx, dx
        mov     dx, 0x1F2
        out     dx, al
        pop     ax
        inc     dx
        out     dx, al                  ; 1F3
        mov     al, ah
        inc     dx
        out     dx, al                  ; 1F4
        mov     al, cl
        inc     dx
        out     dx, al                  ; 1F5
        mov     al, ch
        and     al, 0x0F
        or      al, 0xE0
        mov     ah, [si + D_FLAGS]
        and     ah, F_SLAVE
        or      al, ah
        jmp     .dh
.tochs: ; physical CHS: C = LBA / (PH*PS), H = rest / PS, S = rest % PS + 1
        push    ax
        mov     al, [si + D_PH]
        mul     byte [si + D_PS]
        mov     cx, ax
        pop     ax
        call    div32                   ; DX:AX = C, BX = rest
        mov     cx, ax                  ; C (< 65536)
        mov     ax, bx
        div     byte [si + D_PS]        ; AL = H, AH = S - 1
        mov     bh, al
        mov     al, ah
        inc     al                      ; AL = S
.chs:   ; CX = cylinder, AL = sector, BH = head
        push    ax
        mov     dx, 0x1F2
        mov     al, [bp + F_AL]
        out     dx, al
        pop     ax
        inc     dx
        out     dx, al                  ; 1F3 sector
        mov     al, cl
        inc     dx
        out     dx, al                  ; 1F4
        mov     al, ch
        inc     dx
        out     dx, al                  ; 1F5
        mov     al, bh
        and     al, 0x0F
        or      al, 0xA0
        mov     ah, [si + D_FLAGS]
        and     ah, F_SLAVE
        or      al, ah
.dh:    mov     dx, 0x1F6
        out     dx, al
        clc
        ret
.nf:    mov     ah, 0x04
.fail:  stc
        ret

; INITIALIZE DEVICE PARAMETERS (91h) with the physical geometry. AH = status
hd_initp:
        call    sel_drive
        or      ah, ah
        jnz     .r
        test    byte [si + D_FLAGS], F_LBA
        jnz     .mult                   ; LBA addressing needs no geometry
        mov     dx, 0x1F2
        mov     al, [si + D_PS]
        out     dx, al
        mov     al, [si + D_PH]
        dec     al
        mov     ah, [si + D_FLAGS]
        and     ah, F_SLAVE
        or      al, ah
        or      al, 0xA0
        mov     dx, 0x1F6
        out     dx, al
        mov     al, 0x91
        mov     dx, 0x1F7
        out     dx, al
        mov     bx, TO_CMD
        call    ide_wait
        mov     ah, 0x80
        jc      .r
.mult:  ; block mode: SET MULTIPLE MODE, off if the drive refuses
        cmp     byte [si + D_MULT], 2
        jb      .ok
        mov     dx, 0x1F2
        mov     al, [si + D_MULT]
        out     dx, al
        mov     al, [si + D_FLAGS]
        and     al, F_SLAVE
        or      al, 0xA0
        mov     dx, 0x1F6
        out     dx, al
        mov     al, 0xC6
        mov     dx, 0x1F7
        out     dx, al
        mov     bx, TO_CMD
        call    ide_wait
        jc      .off
        test    al, 0x01
        jz      .ok
.off:   mov     byte [si + D_MULT], 0
.ok:    xor     ah, ah                  ; old drives may abort 91h: not an error
.r:     ret

; reset: floppy (AH = 00h only), then both IDE drives (soft reset)
hd_reset:
        cmp     byte [bp + F_AH], 0
        jne     .hd
        push    dx
        xor     ax, ax
        xor     dl, dl
        int     0x40
        pop     dx
.hd:    mov     dx, 0x3F6
        mov     al, 0x0C                ; SRST
        out     dx, al
        mov     cx, 50
.d1:    in      al, dx
        loop    .d1
        mov     al, 0x08
        out     dx, al
        mov     cx, 2000                ; ~2 ms
.d2:    in      al, dx
        loop    .d2
        mov     bx, TO_READY * 2
        call    ide_wait
        mov     ah, 0x05                ; reset failed
        jc      .r
        ; parameters again for every drive
        push    ds
        xor     ax, ax
        mov     ds, ax
        mov     cl, [0x475]
        pop     ds
        or      cl, cl
        jz      .ok
        mov     si, HD_DRV
.p:     push    cx
        call    hd_initp
        pop     cx
        add     si, DRV_SIZE
        dec     cl
        jnz     .p
.ok:    xor     ah, ah
.r:     ret

