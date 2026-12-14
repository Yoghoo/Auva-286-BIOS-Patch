; Auva 286 BIOS extension -- Copyright (c) 2026 Yoghoo -- MIT License (see LICENSE)
; ext.asm -- BIOS extension for the Auva 286 (Headland/G2 GC101/GC102) with
; the Award 286 Modular BIOS 3.03 of 10/20/87.  Lives in F000:0000-7FFF, the
; lower half of the two 27256 ROMs, which the original BIOS leaves unused.
;
;   ext_hd     POST, in place of Award's hard disk code: IDE auto-detection,
;              translation above 1024 cylinders (up to 8.4 GB), own INT 13h
;   ext_print  the POST summary screen in place of Award's TESTING lines
;   ext_int19  DEL -> setup, typematic, NumLock, boot sequence
;   ext_setup  the setup program (setup.inc)
;
; 80286 only: every instruction here must run on a 286 (cpu 286 below).

        cpu     286
        bits    16
        org     0

%include "common.inc"

ROM_SEG         equ     0xF000
IDBUF           equ     0x0600          ; 0:0600 IDENTIFY buffer (POST / setup only)
TMPDRV          equ     0x0580          ; 0:0580 two drive records (POST / setup)
BDA_HDSEG       equ     0x04AC          ; 0:04AC word: segment of our 1 KB data
BDA_HDMAG       equ     0x04AE          ; 0:04AE word: HDMAGIC while valid
HDMAGIC         equ     0x4448          ; 'HD'
AWARD_TYPES     equ     0xE401          ; ROM drive type table, 16 bytes per type
AWARD_NTYPES    equ     41

; data segment (1 KB taken from the top of base memory)
HD_TBL0         equ     0x00            ; INT 41h table (drive 80h)
HD_TBL1         equ     0x10            ; INT 46h table (drive 81h)
HD_DRV          equ     0x20            ; drive records, DRV_SIZE each
DRV_SIZE        equ     16
; drive record
D_FLAGS         equ     0               ; F_* below
D_PH            equ     1               ; physical heads
D_PS            equ     2               ; physical sectors per track
D_LH            equ     3               ; logical (INT 13h) heads
D_PC            equ     4               ; physical cylinders (word)
D_LC            equ     6               ; logical cylinders (word)
D_LS            equ     8               ; logical sectors per track
D_TYPE          equ     9               ; Award type (0 = IDENTIFY)
D_TOT           equ     10              ; total sectors (dword)
D_MULT          equ     14              ; sectors per DRQ block (block mode), 0/1 = off
; INT 13h extensions (42h-44h): the call in progress
X_MODE          equ     0x40            ; byte: 1 = extended read/write/verify
X_SAVEAX        equ     0x42            ; caller's AX, BX, ES (the frame is borrowed)
X_SAVEBX        equ     0x44
X_SAVEES        equ     0x46
X_LBA           equ     0x48            ; dword
X_DAP           equ     0x4C            ; far pointer to the caller's packet
F_PRESENT       equ     0x01
F_LBA           equ     0x02            ; address the drive with LBA
F_XLAT          equ     0x04            ; logical geometry differs from physical
F_SLAVE         equ     0x10            ; = bit 4 of the drive/head register

; timeouts in units of 65536 status reads (about 65 ms on the ISA bus)
TO_READY        equ     160             ; spin-up after power on: ~10 s
TO_CMD          equ     80              ; one sector / command: ~5 s
TO_IDENT        equ     48              ; IDENTIFY: ~3 s


; RAM before the boot (segment 0)
MEMACC          equ     0x04F2          ; word: memory count being read
PHASE           equ     0x04F4          ; 1 base test, 2 extended test, 3 sizing
MSGROW          equ     0x04F5
MSGCOL          equ     0x04F6
SIZEDBASE       equ     0x04F8          ; word: base memory as Award sized it
MEMSHOWN        equ     0x04FA          ; word
I10SAVE         equ     0x04FC          ; dword: INT 10h while the filter is in
I10ON           equ     0x04F7          ; byte: the filter drops text
BMREQ           equ     0x04F1          ; byte: F11 pressed, boot menu wanted
I15SAVE         equ     0x05E0          ; dword: INT 15h while the key watch is in
BMLIST          equ     0x05E8          ; boot menu: drive codes (8)
VCUR            equ     0x057C
OUT_ATTR        equ     0x057E
CLKCODE         equ     0x05C0

; ============================================================== header
        dw      SIG_A, SIG_B
        db      'AUVA EXT', 0
        times   EXT_HD - ($ - $$) db 0
        jmp     near ext_hd             ; 0010
        jmp     near ext_int19          ; 0013
        jmp     near ext_print          ; 0016
        jmp     near ext_char           ; 0019
        jmp     near ext_crlf           ; 001C
        jmp     near ext_mode           ; 001F
        jmp     near ext_fseek          ; 0022
        jmp     near ext_pre            ; 0025
        jmp     near ext_romdone        ; 0028

; ============================================================== options
; AX = CMOS 38h/39h, BL = 3Bh; all 0 when the check byte is wrong
opt_all:
        call    opt_all1
        je      .r
        call    opt_all1                ; a second read before using defaults
        je      .r
        xor     ax, ax
        xor     bl, bl
.r:     ret
opt_all1:
        push    cx
        mov     al, 0x80 | CM_OPT
        call    cmos_rd
        mov     cl, al
        mov     al, 0x80 | CM_TYP
        call    cmos_rd
        mov     ch, al
        mov     al, 0x80 | CM_OPT2
        call    cmos_rd
        mov     bl, al
        mov     al, 0x80 | CM_OPT3
        call    cmos_rd
        mov     ah, al
        mov     al, 0x80 | CM_CHK
        call    cmos_rd
        xor     al, ah
        xor     al, cl
        xor     al, ch
        xor     al, bl
        cmp     al, CHK_XOR
        mov     ax, cx
        pop     cx
        ret

; AL = CMOS 3Fh (0 if the option block is invalid); from the setup's copy
; while the setup runs
opt3_get:
        push    bx
        push    ds
        xor     bx, bx
        mov     ds, bx
        cmp     word [S_ACTIVE], S_MAGIC
        pop     ds
        jne     .c
        mov     al, 0x80 | CM_OPT3
        call    ucmos_rd
        jmp     short .r
.c:     call    opt_all1
        je      .v
        call    opt_all1
        je      .v
        xor     al, al
        jmp     short .r
.v:     mov     al, 0x80 | CM_OPT3
        call    cmos_rd
.r:     pop     bx
        ret

; AX = CMOS 38h/39h only
opt_get:
        push    bx
        call    opt_all
        pop     bx
        ret

cmos_rd:                                ; AL = index | 80h -> AL = value
        pushf
        cli
        out     0x70, al
        IODELAY
        in      al, 0x71
        IODELAY
        popf
        ret

; RTC register B: BCD, 24 hours, no automatic (US) summer time. Award and
; DOS read and write the clock as BCD; with the binary bit set the clock
; counts wrongly (hours like 34).
rtc_fixb:
        push    ax
        mov     al, 0x8B
        call    cmos_rd
        mov     ah, al
        and     ah, 0x62
        or      ah, 0x02
        cmp     ah, al
        je      .r
        mov     al, 0x8B
        call    cmos_wr
.r:     pop     ax
        ret

cmos_wr:                                ; AL = index | 80h, AH = value
        pushf
        cli
        out     0x70, al
        IODELAY
        mov     al, ah
        out     0x71, al
        IODELAY
        popf
        ret

; as cmos_rd, but from the setup's copy while the setup runs
ucmos_rd:
        push    bx
        push    ds
        xor     bx, bx
        mov     ds, bx
        cmp     word [S_ACTIVE], S_MAGIC
        jne     .c
        mov     bl, al
        and     bl, 0x7F
        mov     al, [CMBUF - 0x10 + bx]
        jmp     short .r
.c:     call    cmos_rd
.r:     pop     ds
        pop     bx
        ret

%include "video.inc"
%include "ide.inc"
%include "post.inc"

; ============================================================== Award's output
; called from the upper half: [SP+2] = return address of Award's caller

; 8F30: string CS:SI (length first). CF = done (SI moved past it)
ext_print:
        call    quiet
        jz      .q
        clc
        ret
.q:     push    bp
        mov     bp, sp
        pusha
        push    ds
        xor     ax, ax
        mov     ds, ax
        call    post_ensure
        mov     ax, [bp + 4]
        cmp     si, 0xF450              ; "PRESS F1 KEY TO CONTINUE ..."
        je      .prompt
        cmp     ax, 0x9CDD              ; TESTING SYSTEM MEMORY
        jne     .p1
        mov     byte [PHASE], 1
        jmp     short .skip
.p1:    cmp     ax, 0xA2DB              ; TESTING MEMORY IN PROTECTED MODE
        jne     .p2
        mov     byte [PHASE], 2
        jmp     short .skip
.p2:    cmp     ax, 0xA076              ; SIZING EXPANSION MEMORY
        jne     .p3
        mov     byte [PHASE], 3
        jmp     short .skip
.p3:    cmp     ax, 0x9CEF              ; the base memory count, " 64K" ... "640K"
        jne     .p4
        call    lnum
        call    post_mem
        jmp     short .skip
.p4:    cmp     ax, 0x8F22              ; errors (8F1F)
        je      .show
        cmp     ax, 0x8C59              ; keyboard locked
        je      .show
        cmp     ax, 0xE3E0              ; INT 18h
        je      .show
        cmp     ax, 0x8000              ; the extension's own (boot failure)
        jb      .show
        jmp     short .skip
.show:  call    msg_lstr
        jmp     short .skip
.prompt: call   post_prompt
.skip:  pop     ds
        popa
        xor     ax, ax
        mov     al, [cs:si]
        inc     ax
        add     si, ax
        pop     bp
        stc
        ret

; the number in the length-prefixed string CS:SI -> AX
lnum:   push    cx
        push    dx
        push    si
        xor     cx, cx
        mov     cl, [cs:si]
        inc     si
        xor     dx, dx
.l:     mov     al, [cs:si]
        inc     si
        sub     al, '0'
        cmp     al, 9
        ja      .n
        xor     ah, ah
        push    ax
        mov     ax, 10
        mul     dx
        pop     dx
        add     dx, ax
.n:     loop    .l
        mov     ax, dx
        pop     si
        pop     dx
        pop     cx
        ret

; A419: character AL. Digits of the extended memory count. CF = done
ext_char:
        call    quiet
        jz      .q
        clc
        ret
.q:     pusha
        push    ds
        xor     bx, bx
        mov     ds, bx
        mov     bp, sp
        call    post_ensure
        cmp     byte [PHASE], 2
        jne     .x
        mov     al, [bp + 2 + 14]       ; AL of the PUSHA frame
        cmp     al, 'K'
        je      .k
        sub     al, '0'
        cmp     al, 9
        ja      .x
        xor     ah, ah
        mov     cx, ax
        mov     ax, 10
        mul     word [MEMACC]
        add     ax, cx
        mov     [MEMACC], ax
        jmp     short .x
.k:     xor     ax, ax
        xchg    ax, [MEMACC]
        call    post_mem
.x:     pop     ds
        popa
        stc
        ret

; INT 10h while the option ROMs start: text output is dropped
i10_filter:
        push    ds
        push    ax
        xor     ax, ax
        mov     ds, ax
        cmp     byte [I10ON], 0
        pop     ax
        pop     ds
        je      .pass
        cmp     ah, 0x0E
        je      .eat
        cmp     ah, 0x09
        je      .eat
        cmp     ah, 0x0A
        je      .eat
        cmp     ah, 0x13
        je      .eat
.pass:  sub     sp, 4                   ; on to the saved handler
        push    bp
        mov     bp, sp
        push    ds
        push    ax
        xor     ax, ax
        mov     ds, ax
        mov     ax, [I10SAVE]
        mov     [bp + 2], ax
        mov     ax, [I10SAVE + 2]
        mov     [bp + 4], ax
        pop     ax
        pop     ds
        pop     bp
        retf
.eat:   iret

; 8B7E: the option ROMs C800-DFFF have run: the filter off
ext_romdone:
        push    ds
        push    ax
        xor     ax, ax
        mov     ds, ax
        cmp     byte [I10ON], 0
        je      .r
        mov     byte [I10ON], 0
        cli
        cmp     word [0x10 * 4], i10_filter
        jne     .k                      ; hooked by a ROM: the filter stays, passing all
        mov     ax, [I10SAVE]
        mov     [0x10 * 4], ax
        mov     ax, [I10SAVE + 2]
        mov     [0x10 * 4 + 2], ax
.k:     sti
.r:     pop     ax
        pop     ds
        ret

; 8FBD: CR/LF
ext_crlf:
        call    quiet
        jz      .q
        clc
        ret
.q:     stc
        ret

; 8D5C: the mode set before INT 19h: not over the POST screen
ext_mode:
        call    quiet
        jz      .q
        clc
        ret
.q:     stc
        ret

; A469 (in A433, ES = 0): detect the diskette drives by seeking them, or,
; with the seek switched off, take what the CMOS says (as if found)
ext_fseek:
        call    opt_get
        test    al, OPT_NOSEEK
        jnz     .no
        mov     al, 0
        call    0xA98B
        mov     al, 1
        jmp     0xA98B
.no:    pusha
        mov     al, 0x80 | 0x10
        call    cmos_rd
        mov     cl, al
        shr     cl, 4                   ; CL = A:, CH = B:
        mov     ch, al
        and     ch, 0x0F
        xor     dl, dl
.d:     xor     bx, bx                  ; none
        or      cl, cl
        jz      .s
        mov     bx, 0x9304              ; 40 tracks (360 KB): as Award's test finds
        cmp     cl, 1
        je      .s
        mov     bx, 0x0201              ; 80 tracks
.s:     mov     al, dl
        call    0xAF75
        mov     ah, bh
        call    0xAF84
        call    0xAFB5
        mov     ah, bl
        call    0xAFC5
        mov     cl, ch
        inc     dl
        cmp     dl, 2
        jb      .d
        popa
        ret

; ============================================================== POST: disks
; Called from 89E9 in place of Award's hard disk code; returns to 8B6F.
ext_hd:
        pusha
        push    ds
        push    es
        cld
        xor     ax, ax
        mov     ds, ax
        mov     es, ax
        mov     word [BDA_HDMAG], 0
        call    rtc_fixb
        mov     ax, [0x413]
        mov     [SIZEDBASE], ax
        mov     byte [TMPDRV + D_FLAGS], 0
        mov     byte [TMPDRV + DRV_SIZE + D_FLAGS], 0
        ; watch the keyboard for DEL / F11 until the end of POST
        cli
        and     byte [0x417], 0xF0      ; shift states left over from Ctrl+Alt+Del
        and     byte [0x418], 0xFC
        mov     ax, [0x15 * 4]
        mov     [I15SAVE], ax
        mov     ax, [0x15 * 4 + 2]
        mov     [I15SAVE + 2], ax
        mov     word [0x15 * 4], i15_watch
        mov     [0x15 * 4 + 2], cs
        sti
        call    quiet
        jz      .q0
        mov     al, 0
        call    set_attr
        mov     si, s_banner
        call    pstr
        call    opt_get
        test    al, OPT_NODELMSG
        jnz     .q0
        mov     si, s_bandel
        call    pstr
.q0:    call    opt_get
        mov     bp, ax                  ; BP = options
        xor     cx, cx                  ; CL = drives found, CH = unit (0/1)
        mov     si, TMPDRV
.unit:  mov     byte [si + D_FLAGS], 0
        mov     byte [si + D_MULT], 0
        mov     ax, OPT_NOAUTOC
        or      ch, ch
        jz      .u0
        mov     ax, OPT_NOAUTOD
.u0:    test    ax, bp
        jnz     .cmos
        mov     al, ch
        shl     al, 4
        mov     di, IDBUF
        or      cl, cl
        jz      .ib
        mov     di, IDBUF + 0x200
.ib:    call    ide_identify
        jc      .cmos
        call    geom_ident
        ; block mode: the drive's largest block (word 47), at most 16, power of 2
        push    bx
        call    opt_all
        test    bl, OPT2_BLOCK
        pop     bx
        jz      .got0
        mov     al, [es:di + 94]
        mov     ah, 16
.pw:    cmp     al, ah
        jae     .ps
        shr     ah, 1
        jmp     short .pw
.ps:    cmp     ah, 2
        jb      .got0
        mov     [si + D_MULT], ah
.got0:
        jmp     short .got
.cmos:  ; not auto (or nothing answered): the setup type, CMOS 12h (19h/1Ah)
        mov     al, 0x80 | 0x12
        call    cmos_rd
        or      ch, ch
        jnz     .lo
        shr     al, 4
.lo:    and     al, 0x0F
        cmp     al, 0x0F
        jne     .t
        mov     al, 0x80 | 0x19
        add     al, ch
        call    cmos_rd
.t:     mov     ah, ch
        call    geom_type
        jc      .next
.got:   mov     al, ch
        shl     al, 4
        or      [si + D_FLAGS], al      ; F_SLAVE for unit 1
        call    quiet
        jz      .qd
        ; text: "Fixed disk C: model  geometry"
        push    si
        mov     si, s_drv
        call    pstr
        pop     si
        mov     al, 'C'
        add     al, cl
        call    pchar
        mov     al, ':'
        call    pchar
        mov     al, ' '
        call    pchar
        cmp     byte [si + D_TYPE], 0
        jne     .tt
        mov     di, IDBUF
        or      cl, cl
        jz      .im
        mov     di, IDBUF + 0x200
.im:    call    pmodel
        jmp     short .tg
.tt:    push    si
        mov     si, s_type
        call    pstr
        pop     si
        xor     ah, ah
        mov     al, [si + D_TYPE]
        call    pdec16
.tg:    call    pgeom
        push    si
        mov     si, s_crlf
        call    pstr
        pop     si
.qd:    inc     cl
        add     si, DRV_SIZE
.next:  inc     ch
        cmp     ch, 2
        jb      .unit
        call    quiet
        jnz     .nq
        call    post_ensure
        call    post_disks
        push    ds
        xor     ax, ax
        mov     ds, ax
        mov     dh, [MSGROW]
        pop     ds
        xor     dl, dl
        call    setcur                  ; option ROMs print below the list
        call    opt_all
        test    bl, OPT2_ROMMSG
        jnz     .nq
        ; their messages hidden: INT 10h text output filtered until 8B7E
        cli
        mov     ax, [0x10 * 4]
        mov     [I10SAVE], ax
        mov     ax, [0x10 * 4 + 2]
        mov     [I10SAVE + 2], ax
        mov     word [0x10 * 4], i10_filter
        mov     [0x10 * 4 + 2], cs
        mov     byte [I10ON], 1
        sti
.nq:
        or      cl, cl
        jnz     .have
        ; nothing: no fixed disk (as Award without drives)
        mov     byte [0x475], 0
        call    opt_all
        test    bl, OPT2_SWAPFD
        jz      .done
        cli
        call    i13_install
        sti
        jmp     .done
.have:  ; 1 KB at the top of base memory
        dec     word [0x413]
        mov     ax, [0x413]
        shl     ax, 6
        mov     es, ax
        mov     [BDA_HDSEG], ax
        ; clear it, copy the records
        xor     di, di
        push    cx
        mov     cx, 512
        xor     ax, ax
        rep     stosw
        pop     cx
        mov     si, TMPDRV
        mov     di, HD_DRV
        push    cx
        mov     cx, DRV_SIZE            ; two records
        rep     movsw
        pop     cx
        ; INT 41h / 46h tables
        push    ds
        push    es
        pop     ds                      ; DS = data segment
        mov     si, HD_DRV
        mov     di, HD_TBL0
        call    mk_table
        mov     si, HD_DRV + DRV_SIZE
        mov     di, HD_TBL1
        call    mk_table
        pop     ds
        mov     [0x475], cl
        cli
        mov     byte [es:X_MODE], 0
        mov     word [0x41 * 4], HD_TBL0
        mov     [0x41 * 4 + 2], es
        mov     word [0x46 * 4], HD_TBL1
        mov     [0x46 * 4 + 2], es
        call    i13_install
        ; IRQ 14 (INT 76h): Award's handler
        mov     word [0x76 * 4], 0xED00
        mov     word [0x76 * 4 + 2], ROM_SEG
        mov     word [BDA_HDMAG], HDMAGIC
        in      al, 0xA1
        and     al, 0xBF
        out     0xA1, al
        in      al, 0x21
        and     al, 0xFB
        out     0x21, al
        sti
        ; set up the drives (INITIALIZE DEVICE PARAMETERS where needed)
        mov     dl, 0x80
.init:  mov     ah, 0x09
        int     0x13
        inc     dl
        dec     cl
        jnz     .init
        ; CMOS 0Eh bit 3 (fixed disk failure) off
        mov     al, 0x80 | 0x0E
        call    cmos_rd
        and     al, 0xF7
        mov     ah, al
        mov     al, 0x80 | 0x0E
        call    cmos_wr
.done:  mov     al, 0x8E                ; as Award leaves the index
        out     0x70, al
        pop     es
        pop     ds
        popa
        ret

; INT 13h -> ext_int13 (or ext_int13_swap), the diskette handler to INT 40h
i13_install:
        push    ax
        push    bx
        mov     ax, [0x13 * 4]
        mov     [0x40 * 4], ax
        mov     ax, [0x13 * 4 + 2]
        mov     [0x40 * 4 + 2], ax
        call    opt_all
        mov     ax, ext_int13
        test    bl, OPT2_SWAPFD
        jz      .s
        mov     ax, ext_int13_swap
.s:     mov     [0x13 * 4], ax
        mov     word [0x13 * 4 + 2], ROM_SEG
        pop     bx
        pop     ax
        ret

; INT 15h AH=4Fh (keyboard intercept, called by Award's INT 09h with the
; scan code in AL): note DEL and F11
i15_watch:
        cmp     ah, 0x4F
        jne     .chain
        cmp     al, 0x53
        je      .k
        cmp     al, 0x57
        jne     .chain
.k:     push    ds
        push    bx
        xor     bx, bx
        mov     ds, bx
        mov     [DELFLAG], al
        ; no Ctrl/Alt during POST: after Ctrl+Alt+Del their release can be
        ; lost, and DEL would then reboot again instead of opening the setup
        and     byte [0x417], 0xF3
        and     byte [0x418], 0xFC
        pop     bx
        pop     ds
.chain: sub     sp, 4                   ; on to the saved handler
        push    bp
        mov     bp, sp
        push    ds
        push    ax
        xor     ax, ax
        mov     ds, ax
        mov     ax, [I15SAVE]
        mov     [bp + 2], ax
        mov     ax, [I15SAVE + 2]
        mov     [bp + 4], ax
        pop     ax
        pop     ds
        pop     bp
        retf

; NMI with the parity check off: clear the latches, nothing else
; INT 06h (invalid opcode). A 286 raises it for 386 instructions, e.g. in
; the boot code of disks made by newer systems (NTFS, FAT32, Windows MBR).
; Award's handler only returns, so the same instruction faults forever.
; Here: a message, a key, a restart.
i06_bad:
        sti
        cld
        mov     bp, sp
        push    cs
        pop     ds
        mov     si, s_ud1
        call    .str
        mov     ax, [ss:bp + 2]         ; CS
        call    .hex
        mov     al, ':'
        call    .chr
        mov     ax, [ss:bp]             ; IP
        call    .hex
        mov     si, s_ud2
        call    .str
        xor     ah, ah
        int     0x16
        xor     ax, ax
        mov     ds, ax
        mov     word [0x472], 0x1234    ; warm start
        jmp     0xF000:0xFFF0
.str:   lodsb
        or      al, al
        jz      .r
        call    .chr
        jmp     .str
.chr:   push    ax
        push    bx
        mov     ah, 0x0E
        mov     bx, 0x0007
        int     0x10
        pop     bx
        pop     ax
.r:     ret
.hex:   mov     cx, 4
.h:     rol     ax, 4
        push    ax
        and     al, 0x0F
        add     al, '0'
        cmp     al, '9'
        jbe     .d
        add     al, 7
.d:     call    .chr
        pop     ax
        loop    .h
        ret
s_ud1:  db 13, 10, 13, 10, 'Invalid instruction at ', 0
s_ud2:  db 13, 10, 'This program or boot code needs a 386 or newer CPU', 13, 10
        db '(boot code of FAT32/NTFS or a newer MBR). Use FDISK /MBR and a FAT16', 13, 10
        db 'partition, or boot from A:.  Press a key to restart.', 0

nmi_quiet:
        push    ax
        in      al, 0x61
        and     al, 0x0F
        or      al, 0x0C                ; parity and I/O check off: latches clear
        out     0x61, al
        and     al, 0x07                ; I/O check on again, parity stays off
        out     0x61, al
        pop     ax
        iret

; INT 41h-style table DS:DI for the record DS:SI (logical geometry)
mk_table:
        test    byte [si + D_FLAGS], F_PRESENT
        jz      .r
        mov     al, [si + D_TYPE]
        dec     al
        cmp     al, AWARD_NTYPES - 1
        ja      .id
        ; an Award type: copy the ROM entry
        push    si
        push    es
        push    ds
        pop     es
        xor     ah, ah
        mov     al, [si + D_TYPE]
        dec     ax
        shl     ax, 4
        add     ax, AWARD_TYPES
        mov     si, ax
        mov     cx, 8
.c:     cs lodsw
        stosw
        loop    .c
        pop     es
        pop     si
.r:     ret
.id:    mov     ax, [si + D_LC]
        mov     [di + 0], ax
        mov     [di + 12], ax           ; landing zone
        mov     al, [si + D_LH]
        mov     [di + 2], al
        mov     word [di + 5], 0xFFFF   ; no write precompensation
        mov     al, 0
        cmp     byte [si + D_LH], 8
        jbe     .ct
        mov     al, 0x08
.ct:    mov     [di + 8], al
        mov     al, [si + D_LS]
        mov     [di + 14], al
        ret


s_banner: db 13, 10, 'Auva 286 BIOS extension ', VERSION_STR, 13, 10, 0
s_bandel: db 'Hit <DEL> if you want to run SETUP', 13, 10, 0
s_drv:    db 'Fixed disk ', 0
s_crlf:   db 13, 10, 0

%include "int13.inc"

; ============================================================== INT 19h
; 8D81, just before INT 19h (an option ROM such as the PicoMEM may have
; taken over INT 19h): POST screen, DEL -> setup, typematic, NumLock
ext_pre:
        pusha
        push    ds
        push    es
        xor     ax, ax
        mov     ds, ax
        sti
        cld
        call    quiet
        jnz     .nq
        call    post_ensure
        call    post_final
        call    msg_sync
.nq:    ; warm start (Ctrl+Alt+Del): no memory test, POST is over quickly.
        ; One second for DEL / F11 before the key watch goes.
        mov     al, 0x80 | CM_WARM
        call    cmos_rd
        push    ax
        mov     ax, 0x0080 | CM_WARM
        call    cmos_wr
        pop     ax
        cmp     al, WARM_MAGIC
        jne     .nw
        mov     bx, [0x46C]
.ww:    cmp     byte [DELFLAG], 0
        jne     .nw
        mov     ah, 0x01
        int     0x16
        jnz     .nw
        mov     ax, [0x46C]
        sub     ax, bx
        cmp     ax, 18
        jb      .ww
.nw:    ; the key watch off
        cli
        cmp     word [0x15 * 4], i15_watch
        jne     .w
        mov     ax, [I15SAVE]
        mov     [0x15 * 4], ax
        mov     ax, [I15SAVE + 2]
        mov     [0x15 * 4 + 2], ax
.w:     sti
        ; DEL / F11 during POST: noted by the key watch, the keyboard test,
        ; the F1 prompt, or waiting in the keyboard buffer
        mov     byte [BMREQ], 0
        cmp     byte [DELFLAG], 0x57
        jne     .d0
        mov     byte [BMREQ], 1
.d0:    cmp     byte [DELFLAG], 0x53
        je      .setup
.dk:    mov     ah, 0x01
        int     0x16
        jz      .nokey
        xor     ah, ah
        int     0x16
        cmp     ah, 0x57                ; F11
        jne     .d1
        mov     byte [BMREQ], 1
.d1:    cmp     ah, 0x53                ; DEL
        jne     .dk
.setup: mov     byte [DELFLAG], 0
        call    ext_setup               ; returns only for "exit without saving"
        jmp     short .nokey2
.nokey: call    quiet
        jnz     .nokey2
        mov     dx, (R_DEL << 8)        ; the DEL message off, cursor below
        call    clr_eol
        mov     dx, ((R_DEL - 1) << 8)
        call    setcur
        call    curon
.nokey2:
        mov     byte [DELFLAG], 0
        cli                             ; invalid opcode: message, not a hang
        mov     word [0x06 * 4], i06_bad
        mov     [0x06 * 4 + 2], cs
        sti
        ; memory parity check off?
        call    opt_all
        test    bl, OPT2_NOPARITY
        jz      .par
        in      al, 0x61
        and     al, 0x0F
        or      al, 0x04
        out     0x61, al
        cli
        mov     word [0x02 * 4], nmi_quiet
        mov     [0x02 * 4 + 2], cs
        sti
.par:   call    opt_all
        mov     bp, ax                  ; BP = options
        test    bl, OPT2_NOKBD
        jnz     .done                   ; no keyboard: no typematic, no NumLock
        ; typematic (if enabled): INT 16h AX=0305h, BH = delay, BL = rate
        test    ah, TYP_KBPROG
        jz      .num
        mov     bl, ah
        and     bx, TYP_RATE
        cmp     bx, 8
        ja      .num
        mov     bl, [cs:bx + rate_code]
        mov     bh, ah
        shr     bh, 4
        and     bh, 3
        xor     bh, 1
        mov     ax, 0x0305
        int     0x16
.num:   test    bp, OPT_NUML
        jz      .done
        or      byte [0x417], 0x20
        mov     ah, 0x01                ; INT 16h updates the LEDs
        int     0x16
.done:  cmp     byte [BMREQ], 0
        je      .x
        call    boot_menu               ; boots, or returns for the normal way
.x:     pop     es
        pop     ds
        popa
        ret

; ============================================================== F11 menu
; one boot from a chosen drive (through INT 13h, so also the PicoMEM's
; drives); Esc or "Normal boot" returns
BM_ROW  equ     7
BM_COL  equ     24
BM_W    equ     32
boot_menu:
        pusha
        mov     byte [BMREQ], 0
        ; the list: A:, B:, the fixed disks, normal boot
        mov     di, BMLIST
        mov     al, [0x410]
        test    al, 1
        jz      .h
        mov     byte [di], 0x00
        inc     di
        test    al, 0xC0
        jz      .h
        mov     byte [di], 0x01
        inc     di
.h:     mov     cl, [0x475]
        cmp     cl, 4
        jbe     .h1
        mov     cl, 4
.h1:    mov     al, 0x80
.h2:    or      cl, cl
        jz      .h3
        mov     [di], al
        inc     di
        inc     al
        dec     cl
        jmp     .h2
.h3:    mov     byte [di], 0xFF         ; normal boot
        inc     di
        mov     cx, di
        sub     cx, BMLIST              ; CX = entries
        xor     bx, bx                  ; BX = selected
        call    curoff
        ; box
        mov     dx, (BM_ROW << 8) | BM_COL
        push    cx
        mov     ch, cl
        add     ch, 4
        mov     cl, BM_W
        mov     al, 0x30
        call    fillbox
        call    box
        pop     cx
        mov     dx, ((BM_ROW + 1) << 8) | (BM_COL + 10)
        mov     si, s_bm_title
        mov     al, 0x30
        call    atxy
.draw:  push    cx
        xor     di, di
.dl:    mov     dx, di
        add     dx, BM_ROW + 3
        mov     dh, dl
        mov     dl, BM_COL + 2
        call    gotoxy
        mov     al, 0x30
        cmp     di, bx
        jne     .na
        mov     al, 0x0F
.na:    call    set_attr
        push    cx
        mov     cx, BM_W - 4
        mov     al, ' '
        call    prep
        pop     cx
        mov     dl, BM_COL + 3
        call    gotoxy
        mov     al, [BMLIST + di]
        call    bm_label
        inc     di
        cmp     di, cx
        jb      .dl
        pop     cx
.key:   xor     ah, ah
        int     0x16
        cmp     ah, 0x48
        je      .up
        cmp     ah, 0x50
        je      .dn
        cmp     al, 0x1B
        je      .normal
        cmp     al, 0x0D
        je      .go
        jmp     .key
.up:    dec     bx
        jns     .draw
        mov     bx, cx
        dec     bx
        jmp     .draw
.dn:    inc     bx
        cmp     bx, cx
        jb      .draw
        xor     bx, bx
        jmp     .draw
.go:    mov     dl, [BMLIST + bx]
        cmp     dl, 0xFF
        je      .normal
        ; INT 1Eh as INT 19h sets it, the screen as it is, cursor below
        cli
        mov     word [0x1E * 4], 0xEFC7
        mov     [0x1E * 4 + 2], cs
        sti
        push    dx
        mov     al, 0x07
        call    cls
        xor     dx, dx
        call    setcur
        call    curon
        pop     dx
        push    dx
        call    boot_from
        pop     dx
        jc      .fail
        jmp     0x0000:0x7C00
.fail:  mov     si, s_bm_fail
        mov     dx, 0x0000
        mov     al, 0x0E
        call    atxy
        xor     ah, ah
        int     0x16
.normal:
        call    quiet
        jz      .q
        popa
        ret
.q:     ; (the POST screen is gone or covered: a clean screen for the boot)
        mov     al, 0x07
        call    cls
        xor     dx, dx
        call    setcur
        call    curon
        popa
        ret

; name of boot drive code AL
bm_label:
        push    si
        mov     si, s_bm_norm
        cmp     al, 0xFF
        je      .p
        mov     si, s_bm_fd
        cmp     al, 0x80
        jb      .d
        mov     si, s_bm_hd
        sub     al, 0x80 - 2            ; 80h -> C
.d:     add     al, 'A'
        call    pstr
        call    pchar
        mov     al, ':'
        call    pchar
        pop     si
        ret
.p:     call    pstr
        pop     si
        ret

s_bm_title: db 'Boot Menu', 0
s_bm_fd:    db 'Floppy ', 0
s_bm_hd:    db 'Hard Disk ', 0
s_bm_norm:  db 'Normal boot sequence', 0
s_bm_fail:  db 'Boot failed - press a key for the normal boot', 0

ext_int19:
        xor     ax, ax
        mov     ds, ax
        cli
        mov     word [0x1E * 4], 0xEFC7 ; diskette parameters, as Award
        mov     [0x1E * 4 + 2], cs
        sti
        cld
        call    opt_get
        mov     bp, ax                  ; BP = options
.boot:  mov     bx, bp
        and     bx, OPT_BOOT
        shl     bx, 1
        mov     si, [cs:bx + boot_seq]  ; drive list, FFh ends
.try:   mov     dl, [cs:si]
        cmp     dl, 0xFF
        je      .fail
        push    si
        call    boot_from
        pop     si
        jnc     .go
        inc     si
        jmp     .try
.go:    jmp     0x0000:0x7C00           ; DL = boot drive
.fail:  ; nothing booted: ROM BASIC / a network ROM if INT 18h was taken over
        cmp     word [0x18 * 4], 0xE3CE
        jne     .i18
        cmp     word [0x18 * 4 + 2], ROM_SEG
        je      .msg
.i18:   int     0x18
.msg:   mov     si, 0xF352              ; Award: "DISK BOOT FAILURE, ..."
        call    0x8F30
.key:   xor     ah, ah
        int     0x16
        cmp     ah, 0x1C                ; Enter
        jne     .key
        call    quiet
        jz      .boot
        mov     al, [0x449]
        xor     ah, ah
        int     0x10
        jmp     .boot

boot_seq:   dw  .ac, .ca, .c, .a
.ac:        db  0x00, 0x80, 0xFF
.ca:        db  0x80, 0x00, 0xFF
.c:         db  0x80, 0xFF
.a:         db  0x00, 0xFF
; typematic rate index 1-8 -> 8042 rate code
rate_code:  db  0x0B, 0x12, 0x0F, 0x0C, 0x0A, 0x08, 0x04, 0x02, 0x00
            ;   10.9  6     8     10    12    15    20    24    30 characters/s

; read the boot sector of drive DL to 0:7C00 and check it. CF if not.
boot_from:
        xor     ax, ax
        mov     es, ax
        mov     di, 3                   ; tries
        or      dl, dl
        js      .hd
        test    byte [0x410], 1         ; any diskette drive?
        jz      .no
        jmp     short .rd
.hd:    cmp     byte [0x475], 0
        je      .no
        mov     di, 2
.rd:    xor     ax, ax                  ; reset (fixed disk: AH = 0Dh, so the
        or      dl, dl                  ; diskette controller is not reset too)
        jns     .rs
        mov     ah, 0x0D
.rs:    int     0x13
        mov     ax, 0x0201
        mov     bx, 0x7C00
        mov     cx, 1
        xor     dh, dh
        int     0x13
        jnc     .chk
        cmp     ah, 0x80                ; timeout: no disk in the drive
        je      .no
        dec     di
        jnz     .rd
        jmp     short .no
.chk:   ; Award's test: floppy (DI = 0) a plausible first word, disk 55AAh
        xor     di, di
        or      dl, dl
        jns     .t
        inc     di
.t:     push    dx
        call    0x8E16
        pop     dx
        ret
.no:    stc
        ret


%include "setup.inc"

ext_end:
