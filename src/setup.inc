; Auva 286 BIOS extension -- Copyright (c) 2026 Yoghoo -- MIT License (see LICENSE)
; setup.inc -- the setup program (DEL during POST). Pages Summary, Standard,
; Advanced, Tools, Exit. All work is done on a copy of CMOS 10h-4Fh
; (0:CMBUF), written back by "Save". Date and time go to the RTC at once.
; DS = 0 throughout; strings in CS.

; The setup's RAM: 0:7000-70FF. Not 0:0500-05FF: on the real board that area
; was changed while the setup ran (options read back as defaults).
SETUPRAM equ    0x7000
CMBUF   equ     SETUPRAM + 0x00         ; CMOS 10h-4Fh
S_PAGE  equ     SETUPRAM + 0x40
S_ITEM  equ     SETUPRAM + 0x41
S_SUB   equ     SETUPRAM + 0x42
S_NUMED equ     SETUPRAM + 0x43         ; typing a number
S_ACTIVE equ    SETUPRAM + 0x44         ; word S_MAGIC: geom_type reads the user type from CMBUF
S_MAGIC equ     0x5354
S_TICK  equ     SETUPRAM + 0x46         ; word
S_MSG   equ     SETUPRAM + 0x48         ; word: one-line message of Tools (0 = none)
S_YEDIT equ     SETUPRAM + 0x4A         ; word: year being typed
S_BAR   equ     SETUPRAM + 0x4C         ; 1 = the tab bar has the focus
RTC_V   equ     SETUPRAM + 0x50         ; sec, min, hour, day, month, year(0-99), century
ENTRAW  equ     SETUPRAM + 0x58         ; CMOS 38h-3Bh as first read at setup entry (4)
ENTRST  equ     SETUPRAM + 0x5C         ; 1 OK, 2 OK after re-reading, 3 bad: POST's values
CFGDRV  equ     SETUPRAM + 0xA0         ; records of C: / D: as configured (2 x 16)
SDRV    equ     TMPDRV                  ; records of what IDENTIFY found (master, slave)
IDBUF2  equ     IDBUF + 0x200

A_FRAME equ     0x03
A_LBL   equ     0x03
A_VAL   equ     0x0B
A_SEL   equ     0x30
A_TAB   equ     0x20
A_TITLE equ     0x0B
A_HELP  equ     0x03

K_ENUM  equ     0
K_DATE  equ     1
K_TIME  equ     2
K_HD    equ     3
K_ACT   equ     4

%macro ITEM 13  ; row, label col, value col, kind, label, CMOS idx/unit/action, shift, mask, xor, count, width, list, map
        db      %1, %2, %3, %4
        dw      %5
        db      %6, %7, %8, %9, %10, %11
        dw      %12, %13
%endmacro
I_ROW   equ 0
I_LCOL  equ 1
I_VCOL  equ 2
I_KIND  equ 3
I_LBL   equ 4
I_IDX   equ 6
I_SHIFT equ 7
I_MASK  equ 8
I_XOR   equ 9
I_CNT   equ 10
I_WID   equ 11
I_LIST  equ 12
I_MAP   equ 14

; ============================================================== entry
ext_setup:
        pusha
        push    ds
        push    es
        cld
        sti
        xor     ax, ax
        mov     ds, ax
        mov     es, ax
        mov     word [S_ACTIVE], S_MAGIC
        call    load_cmos
        call    curoff
        ; "detecting" while IDENTIFY runs
        mov     al, 0x07
        call    cls
        mov     dx, 0x0C1C
        mov     si, s_detecting
        mov     al, A_VAL
        call    atxy
        call    detect_drives
        ; keys that came in before the setup (DEL repeats and the like)
.fl:    mov     ah, 0x01
        int     0x16
        jz      .fe
        xor     ah, ah
        int     0x16
        jmp     .fl
.fe:    mov     byte [S_PAGE], 0
        mov     byte [S_BAR], 1
        mov     word [S_MSG], 0
.newpage:
        mov     byte [S_ITEM], 0
        mov     byte [S_SUB], 0
        mov     byte [S_NUMED], 0
        call    cur_page                ; a page without items: tab bar
        cmp     byte [cs:bx + 2], 0
        jne     .redraw
        mov     byte [S_BAR], 1
.redraw:
        call    draw_screen
.loop:  call    draw_items
.idle:  mov     ah, 0x01
        int     0x16
        jnz     .key
        ; refresh the clock and the calendar twice a second (Standard)
        mov     ax, [0x46C]
        sub     ax, [S_TICK]
        cmp     ax, 9
        jb      .idle
        mov     ax, [0x46C]
        mov     [S_TICK], ax
        cmp     byte [S_PAGE], 1
        jne     .idle
        cmp     byte [S_NUMED], 0
        jne     .idle
        ; only the time, unless the date changed (no flicker)
        push    word [RTC_V + 3]        ; day, month
        push    word [RTC_V + 5]        ; year, century
        call    rtc_read
        pop     ax
        pop     cx
        cmp     ax, [RTC_V + 5]
        jne     .loop
        cmp     cx, [RTC_V + 3]
        jne     .loop
        call    draw_clock
        jmp     .idle
.key:   xor     ah, ah
        int     0x16
        cmp     ah, 0x0F                ; Tab / Shift+Tab
        je      .tab
        cmp     ah, 0x44                ; F10
        je      .f10
        cmp     ah, 0x3F                ; F5: values from the CMOS again
        je      .f5
        cmp     ah, 0x40                ; F6: setup defaults
        je      .f6
        cmp     ah, 0x41                ; F7: power-on defaults
        je      .f7
        cmp     byte [S_BAR], 0
        jne     .bar
        cmp     al, 0x1B                ; Esc: back to the tab bar
        je      .back
        call    page_key                ; the page's own keys; CF = new page
        jc      .newpage
        jmp     .loop
        ; tab bar: Left/Right page, Enter/Down open it, Esc exit
.bar:   cmp     al, 0x1B
        je      .quit
        cmp     ah, 0x4D
        je      .bnext
        cmp     ah, 0x4B
        je      .bprev
        cmp     al, 0x0D
        je      .open
        cmp     ah, 0x50
        je      .open
        jmp     .idle
.bnext: call    next_page
        jmp     .newpage
.bprev: call    prev_page
        jmp     .newpage
.open:  call    cur_page
        cmp     byte [cs:bx + 2], 0
        je      .idle
        mov     byte [S_BAR], 0
        jmp     .redraw
.back:  call    leave_field
        mov     byte [S_BAR], 1
        jmp     .redraw
.tab:   call    leave_field
        or      al, al                  ; AL = 0: Shift+Tab
        jz      .prev
        call    next_page
        jmp     .newpage
.prev:  call    prev_page
        jmp     .newpage
.quit:  mov     si, s_q_quit
        call    confirm
        jc      .redraw
        jmp     exit_nosave
.f10:   mov     si, s_q_save
        call    confirm
        jc      .redraw
        jmp     exit_save
.f5:    mov     si, s_q_f5
        call    confirm
        jc      .redraw
        call    load_cmos
        mov     word [S_MSG], s_m_old
        jmp     .redraw
.f6:    mov     si, s_q_f6
        call    confirm
        jc      .redraw
        call    defaults_setup
        jmp     .redraw
.f7:    mov     si, s_q_f7
        call    confirm
        jc      .redraw
        call    defaults_poweron
        jmp     .redraw

next_page:
        inc     byte [S_PAGE]
        cmp     byte [S_PAGE], NPAGES
        jb      .r
        mov     byte [S_PAGE], 0
.r:     ret
prev_page:
        dec     byte [S_PAGE]
        jns     .r
        mov     byte [S_PAGE], NPAGES - 1
.r:     ret

; Standard: redraw only the time (item 1)
draw_clock:
        pusha
        mov     al, 1
        call    item_ptr
        xor     ax, ax
        cmp     byte [S_BAR], 0
        jne     .d
        cmp     byte [S_ITEM], 1
        jne     .d
        inc     ah
.d:     call    draw_time
        popa
        ret

; Y/N in a box. SI = question. CF = no
confirm:
        pusha
        mov     dx, 0x0A13
        mov     cx, 0x0528
        mov     al, A_SEL
        call    fillbox
        mov     al, A_SEL
        call    box
        mov     dx, 0x0C16
        mov     al, A_SEL
        call    atxy
.k:     xor     ah, ah
        int     0x16
        or      al, 0x20
        cmp     al, 'y'
        je      .y
        cmp     al, 0x0D | 0x20
        je      .y
        cmp     al, 'n'
        je      .n
        cmp     al, 0x1B | 0x20
        je      .n
        jmp     .k
.y:     popa
        clc
        ret
.n:     popa
        stc
        ret

; DH,DL, CH rows, CL cols, AL attribute: blank rectangle
fillbox:
        pusha
        call    set_attr
        mov     bl, ch
.r:     call    gotoxy
        push    cx
        xor     ch, ch
        mov     al, ' '
        call    prep
        pop     cx
        inc     dh
        dec     bl
        jnz     .r
        popa
        ret

exit_save:
        call    save_cmos
        mov     word [S_ACTIVE], 0
        mov     al, 0x07
        call    cls
        jmp     0x80C0                  ; POST again, as Award's setup does

exit_nosave:
        mov     word [S_ACTIVE], 0
        mov     al, [0x449]
        xor     ah, ah
        int     0x10                    ; clear the screen
        call    curon
        pop     es
        pop     ds
        popa
        ret

; ============================================================== CMOS copy
load_cmos:
        pusha
        mov     di, CMBUF
        mov     bl, 0x10
.l:     mov     al, bl
        or      al, 0x80
        call    cmos_rd2
        mov     [di], al
        inc     di
        inc     bl
        cmp     bl, 0x40                ; 40h-4Fh: not in a 64-byte RTC
        jb      .l
        mov     ax, [CMBUF + CM_OPT - 0x10]
        mov     [ENTRAW], ax
        mov     ax, [CMBUF + CM_CHK - 0x10]
        mov     [ENTRAW + 2], ax
        mov     byte [ENTRST], 1
        mov     cx, 4
.chk:   mov     al, [CMBUF + CM_OPT - 0x10]
        xor     al, [CMBUF + CM_TYP - 0x10]
        xor     al, [CMBUF + CM_OPT2 - 0x10]
        xor     al, [CMBUF + CM_OPT3 - 0x10]
        xor     al, [CMBUF + CM_CHK - 0x10]
        cmp     al, CHK_XOR
        je      .ok
        mov     byte [ENTRST], 2        ; read the option block again
        mov     di, CMBUF + CM_OPT - 0x10
        mov     bl, CM_OPT
.rr:    mov     al, bl
        or      al, 0x80
        call    cmos_rd2
        mov     [di], al
        inc     di
        inc     bl
        cmp     bl, CM_OPT2 + 1
        jb      .rr
        mov     al, 0x80 | CM_OPT3
        call    cmos_rd2
        mov     [CMBUF + CM_OPT3 - 0x10], al
        loop    .chk
        ; still invalid: the values POST works with (defaults if invalid)
        mov     byte [ENTRST], 3
        call    opt_all
        mov     [CMBUF + CM_OPT - 0x10], ax
        mov     [CMBUF + CM_OPT2 - 0x10], bl
        mov     byte [CMBUF + CM_OPT3 - 0x10], 0
        xor     al, ah
        xor     al, bl
        xor     al, CHK_XOR
        mov     [CMBUF + CM_CHK - 0x10], al
.ok:    call    rtc_read
        popa
        ret

; read a CMOS byte until two reads agree (at most 6 reads)
cmos_rd2:
        push    cx
        push    bx
        mov     bl, al
        call    cmos_rd
        mov     cx, 5
.a:     mov     bh, al
        mov     al, bl
        call    cmos_rd
        cmp     al, bh
        je      .r
        loop    .a
.r:     pop     bx
        pop     cx
        ret

save_cmos:
        pusha
        ; equipment byte 14h: diskette drives
        mov     al, [CMBUF + 0x10 - 0x10]
        xor     bl, bl                  ; number of drives
        test    al, 0xF0
        jz      .a
        inc     bl
.a:     test    al, 0x0F
        jz      .b
        inc     bl
.b:     mov     al, [CMBUF + 0x14 - 0x10]
        and     al, 0x3E
        or      bl, bl
        jz      .e
        or      al, 1
        dec     bl
        shl     bl, 6
        or      al, bl
.e:     mov     [CMBUF + 0x14 - 0x10], al
        ; memory: base as sized, extended = what Award found (30h/31h)
        mov     ax, [SIZEDBASE]
        or      ax, ax
        jnz     .bm
        mov     ax, 640
.bm:    mov     [CMBUF + 0x15 - 0x10], ax
        mov     ax, [CMBUF + 0x30 - 0x10]
        mov     [CMBUF + 0x17 - 0x10], ax
        ; option check byte, Award's 3Ch, the standard checksum 10h-2Dh
        mov     al, [CMBUF + CM_OPT - 0x10]
        xor     al, [CMBUF + CM_TYP - 0x10]
        xor     al, [CMBUF + CM_OPT2 - 0x10]
        xor     al, [CMBUF + CM_OPT3 - 0x10]
        xor     al, CHK_XOR
        mov     [CMBUF + CM_CHK - 0x10], al
        mov     al, [CMBUF + 0x3D - 0x10]
        add     al, [CMBUF + 0x3E - 0x10]
        inc     al
        mov     [CMBUF + 0x3C - 0x10], al
        xor     ax, ax
        mov     si, CMBUF
        mov     cx, 0x2E - 0x10
.s:     xor     bh, bh
        mov     bl, [si]
        add     ax, bx
        inc     si
        loop    .s
        xchg    al, ah                  ; 2Eh = high byte, 2Fh = low byte
        mov     [CMBUF + 0x2E - 0x10], ax
        ; write 10h-3Fh (not 40h-4Fh: not ours), read back, up to 3 times
        mov     dx, 3
.pass:  mov     si, CMBUF
        mov     bl, 0x10
.w:     mov     ah, [si]
        mov     al, bl
        or      al, 0x80
        call    cmos_wr
        inc     si
        inc     bl
        cmp     bl, 0x40
        jb      .w
        mov     si, CMBUF
        mov     bl, 0x10
.v:     mov     al, bl
        or      al, 0x80
        call    cmos_rd
        cmp     al, [si]
        jne     .again
        inc     si
        inc     bl
        cmp     bl, 0x40
        jb      .v
        jmp     short .ok
.again: dec     dx
        jnz     .pass
.ok:
        ; status 0Eh: no errors
        mov     ax, 0x0080 | 0x0E
        call    cmos_wr
        popa
        ret

; F6: optimised settings of the Advanced page (the disks stay as they are)
defaults_setup:
        mov     al, [CMBUF + CM_OPT - 0x10]
        and     al, OPT_NOAUTOC | OPT_NOAUTOD
        or      al, 1 | OPT_QEXT | OPT_NUML | OPT_NOSEEK
        mov     [CMBUF + CM_OPT - 0x10], al
        mov     byte [CMBUF + CM_TYP - 0x10], TYP_KBPROG | TYP_QBASE | 5
        jmp     short dflt_c
; F7: safe settings of the Advanced page
defaults_poweron:
        and     byte [CMBUF + CM_OPT - 0x10], OPT_NOAUTOC | OPT_NOAUTOD
        mov     byte [CMBUF + CM_TYP - 0x10], 0
dflt_c: mov     byte [CMBUF + CM_OPT2 - 0x10], 0
        and     byte [CMBUF + 0x3E - 0x10], 0xF8 ; halt on all errors
        mov     word [S_MSG], s_m_dflt
        ret

; ============================================================== drives
; IDENTIFY master and slave -> SDRV records, IDBUF / IDBUF2
detect_drives:
        pusha
        xor     cx, cx
.u:     mov     al, DRV_SIZE
        mul     cl
        add     ax, SDRV
        mov     si, ax
        mov     byte [si + D_FLAGS], 0
        mov     di, IDBUF
        or      cl, cl
        jz      .b
        mov     di, IDBUF2
.b:     mov     al, cl
        shl     al, 4
        call    ide_identify
        jc      .n
        call    geom_ident
.n:     inc     cl
        cmp     cl, 2
        jb      .u
        popa
        ret

; setting of drive CL (0 = C:/master, 1 = D:/slave) -> AL: 0FFh auto,
; 0 none, 1-46, 47
hd_get: push    bx
        mov     bl, OPT_NOAUTOC
        or      cl, cl
        jz      .a
        mov     bl, OPT_NOAUTOD
.a:     test    [CMBUF + CM_OPT - 0x10], bl
        mov     al, 0xFF
        jz      .r
        mov     al, [CMBUF + 0x12 - 0x10]
        or      cl, cl
        jnz     .lo
        shr     al, 4
.lo:    and     al, 0x0F
        cmp     al, 0x0F
        jne     .r
        xor     bh, bh
        mov     bl, cl
        mov     al, [CMBUF + 0x19 - 0x10 + bx]
.r:     pop     bx
        ret

; AL -> drive CL
hd_set: pusha
        mov     bl, OPT_NOAUTOC
        mov     bh, 0x0F                ; nibble mask kept
        mov     dl, 4                   ; shift
        or      cl, cl
        jz      .a
        mov     bl, OPT_NOAUTOD
        mov     bh, 0xF0
        xor     dl, dl
.a:     or      [CMBUF + CM_OPT - 0x10], bl
        cmp     al, 0xFF
        jne     .t
        not     bl
        and     [CMBUF + CM_OPT - 0x10], bl
        xor     al, al                  ; auto: no setup type
.t:     xor     ah, ah
        push    cx
        mov     cl, cl
        xor     ch, ch
        mov     si, cx
        pop     cx
        mov     [CMBUF + 0x19 - 0x10 + si], ah
        mov     ah, al
        cmp     al, 15
        jb      .n
        mov     [CMBUF + 0x19 - 0x10 + si], al
        mov     ah, 0x0F
.n:     mov     cl, dl
        shl     ah, cl
        and     [CMBUF + 0x12 - 0x10], bh
        or      [CMBUF + 0x12 - 0x10], ah
        popa
        ret

; next / previous valid setting: auto, none, 1-14, 16-41, 47
hd_next:
        inc     al
        cmp     al, 15
        je      hd_next
        cmp     al, AWARD_NTYPES + 1
        jb      .r
        cmp     al, 47
        jbe     .u
        mov     al, 0xFF
        ret
.u:     mov     al, 47
.r:     ret
hd_prev:
        cmp     al, 0xFF
        jne     .d
        mov     al, 47
        ret
.d:     cmp     al, 47
        jne     .e
        mov     al, AWARD_NTYPES
        ret
.e:     dec     al
        cmp     al, 15
        je      .e
        ret

; record of drive CL as configured -> SI (CFGDRV + CL*16); DI = IDENTIFY
; data or 0
cfg_drive:
        push    ax
        mov     al, DRV_SIZE
        mul     cl
        mov     si, CFGDRV
        add     si, ax
        mov     byte [si + D_FLAGS], 0
        xor     di, di
        call    hd_get
        cmp     al, 0xFF
        jne     .t
        ; auto: what was found
        push    cx
        push    si
        mov     di, si
        mov     al, DRV_SIZE
        mul     cl
        mov     si, SDRV
        add     si, ax
        push    es
        push    ds
        pop     es
        mov     cx, DRV_SIZE / 2
        rep     movsw
        pop     es
        pop     si
        pop     cx
        mov     di, IDBUF
        or      cl, cl
        jz      .r
        mov     di, IDBUF2
        jmp     short .r
.t:     mov     ah, cl
        call    geom_type
.r:     pop     ax
        ret

; user type field CMOS index for drive CL -> BX (offset in CMBUF)
user_base:
        mov     bl, cl
        mov     al, 9
        mul     bl
        mov     bx, ax
        add     bx, CMBUF + CM_USER - 0x10
        ret

; ============================================================== RTC
rtc_wait:
        push    ax
        push    cx
        mov     cx, 0xFFFF
.w:     mov     al, 0x8A
        call    cmos_rd
        test    al, 0x80
        loopnz  .w
        pop     cx
        pop     ax
        ret

bcd2bin:                                ; AL
        push    cx
        mov     ah, al
        shr     ah, 4
        and     al, 0x0F
        mov     cl, al
        mov     al, 10
        mul     ah
        add     al, cl
        pop     cx
        ret
bin2bcd:
        aam
        shl     ah, 4
        or      al, ah
        ret

rtc_regs:  db 0x00, 0x02, 0x04, 0x07, 0x08, 0x09, 0x32

rtc_read:
        pusha
        call    rtc_wait
        xor     bx, bx
.l:     mov     al, [cs:bx + rtc_regs]
        or      al, 0x80
        call    cmos_rd
        call    bcd2bin
        mov     [RTC_V + bx], al
        inc     bx
        cmp     bx, 7
        jb      .l
        popa
        ret

; write RTC_V entry BX (0-6), and the day of the week
rtc_write:
        pusha
        call    rtc_fixb
        call    rtc_wait
        mov     al, [RTC_V + bx]
        call    bin2bcd
        mov     ah, al
        mov     al, [cs:bx + rtc_regs]
        or      al, 0x80
        call    cmos_wr
        call    weekday
        inc     al                      ; RTC: 1 = Sunday
        mov     ah, al
        mov     al, 0x86
        call    cmos_wr
        popa
        ret

; full year -> AX
year4:  mov     al, [RTC_V + 6]
        mov     ah, 100
        mul     ah
        add     al, [RTC_V + 5]
        adc     ah, 0
        ret

; days in the month of RTC_V -> AL
mdays:  push    bx
        xor     bh, bh
        mov     bl, [RTC_V + 4]
        dec     bl
        and     bl, 0x0F
        mov     al, [cs:bx + mdays_t]
        cmp     bl, 1
        jne     .r
        push    ax
        call    year4
        test    al, 3                   ; leap year (1980-2099)
        pop     ax
        jnz     .r
        inc     al
.r:     pop     bx
        ret
mdays_t: db 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31, 31, 31, 31, 31

; weekday (0 = Sunday) of day DL? -> of RTC_V's date with day AL? : AL
; Sakamoto: (y + y/4 - y/100 + y/400 + t[m-1] + d) mod 7, y -= m < 3
weekday:
        push    bx
        push    cx
        push    dx
        xor     dx, dx
        mov     dl, [RTC_V + 3]
        jmp     short wday_d
; weekday of day DL of the month of RTC_V
weekday_of:
        push    bx
        push    cx
        push    dx
        xor     dh, dh
wday_d: call    year4
        mov     cx, ax                  ; CX = y
        xor     bh, bh
        mov     bl, [RTC_V + 4]
        cmp     bl, 3
        jae     .m
        dec     cx
.m:     dec     bl
        and     bl, 0x0F
        mov     al, [cs:bx + wday_t]
        xor     ah, ah
        add     dx, ax                  ; d + t
        add     dx, cx                  ; + y
        mov     ax, cx
        shr     ax, 2
        add     dx, ax                  ; + y/4
        push    dx
        mov     ax, cx
        xor     dx, dx
        mov     bx, 100
        div     bx
        pop     dx
        sub     dx, ax                  ; - y/100
        shr     ax, 2
        add     dx, ax                  ; + y/400
        mov     ax, dx
        xor     dx, dx
        mov     bx, 7
        div     bx
        mov     al, dl
        pop     dx
        pop     cx
        pop     bx
        ret
wday_t: db 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4, 0, 0, 0, 0

; ============================================================== pages
NPAGES  equ     5
; page: items, number of items, two panes, extra drawing, key help
%macro PAGE 5
        dw      %1
        db      %2, %3
        dw      %4, %5
%endmacro
pages:  PAGE    0,          0,         1, draw_summary,  s_k_sum
        PAGE    std_items,  NSTD,      0, draw_standard, s_k_std
        PAGE    adv_items,  NADV,      1, draw_adv,      s_k_adv
        PAGE    tool_items, NTOOL,     0, draw_tools,    s_k_act
        PAGE    exit_items, NEXIT,     0, draw_tools,    s_k_act

tabs:   db      4, 15, 27, 39, 48
tabname: dw     s_t_sum, s_t_std, s_t_adv, s_t_tools, s_t_exit

; BX = page descriptor of the current page
cur_page:
        xor     bh, bh
        mov     bl, [S_PAGE]
        shl     bx, 3
        add     bx, pages
        ret

; BX = descriptor of item AL of the current page (CS)
item_ptr:
        push    ax
        call    cur_page
        xor     ah, ah
        shl     ax, 4
        add     ax, [cs:bx]
        mov     bx, ax
        pop     ax
        ret

draw_screen:
        pusha
        mov     al, 0x07
        call    cls
        ; title
        mov     dx, 0x0001
        mov     si, s_title
        mov     al, A_TITLE
        call    atxy
        mov     dl, 80 - (s_title2_e - s_title2) - 1
        mov     si, s_title2
        call    atxy
        ; tab box, main box, key box
        mov     dx, 0x0100
        mov     cx, 0x0350
        mov     al, A_FRAME
        call    box
        mov     dx, 0x0400
        mov     cx, 0x1250
        call    box
        mov     dx, 0x1600
        mov     cx, 0x0350
        call    box
        ; tabs
        xor     cx, cx
.t:     mov     bx, cx
        mov     dl, [cs:bx + tabs]
        mov     dh, 2
        shl     bx, 1
        mov     si, [cs:bx + tabname]
        mov     al, A_LBL
        cmp     cl, [S_PAGE]
        jne     .tn
        mov     al, A_TAB
        cmp     byte [S_BAR], 0
        je      .tn
        mov     al, A_SEL
.tn:    call    gotoxy
        call    set_attr
        push    ax
        mov     al, ' '
        call    pchar
        call    pstr
        call    pchar
        pop     ax
        inc     cx
        cmp     cx, NPAGES
        jb      .t
        ; two panes?
        call    cur_page
        cmp     byte [cs:bx + 3], 0
        je      .np
        mov     al, A_FRAME
        call    set_attr
        mov     dx, 0x0427
        call    gotoxy
        mov     al, 0xCB
        call    pchar
        mov     dh, 5
.v:     call    gotoxy
        mov     al, 0xBA
        call    pchar
        inc     dh
        cmp     dh, 21
        jb      .v
        call    gotoxy
        mov     al, 0xCA
        call    pchar
.np:    ; key help
        mov     si, [cs:bx + 6]
        cmp     byte [S_BAR], 0
        je      .kh
        mov     si, s_k_bar
.kh:        mov     dx, 0x1702
        mov     al, A_LBL
        call    atxy
        ; item labels
        xor     cx, cx
.i:     cmp     cl, [cs:bx + 2]
        jae     .ie
        mov     al, cl
        push    bx
        call    item_ptr
        mov     dh, [cs:bx + I_ROW]
        mov     dl, [cs:bx + I_LCOL]
        mov     si, [cs:bx + I_LBL]
        cmp     byte [cs:bx + I_KIND], K_ACT
        je      .ia                     ; actions: drawn by draw_items
        mov     al, A_LBL
        call    atxy
        cmp     byte [cs:bx + I_KIND], K_HD
        je      .ia
        ; ": " before the value
        mov     dl, [cs:bx + I_VCOL]
        sub     dl, 2
        call    gotoxy
        mov     al, ':'
        call    pchar
.ia:    pop     bx
        inc     cx
        jmp     .i
.ie:    call    [cs:bx + 4]             ; the page's own drawing
        popa
        ret

; values of all items, the selected one highlighted
draw_items:
        pusha
        call    cur_page
        xor     cx, cx
.i:     cmp     cl, [cs:bx + 2]
        jae     .e
        push    bx
        mov     al, cl
        call    item_ptr
        xor     ax, ax                  ; AH = selected
        cmp     byte [S_BAR], 0
        jne     .ns
        cmp     cl, [S_ITEM]
        jne     .ns
        inc     ah
.ns:    mov     al, [cs:bx + I_KIND]
        push    cx
        xor     ch, ch
        mov     cl, al
        mov     di, cx
        shl     di, 1
        pop     cx
        call    [cs:di + kind_draw]
        pop     bx
        inc     cx
        jmp     .i
.e:     ; page extras that follow the values
        cmp     byte [S_PAGE], 1
        jne     .a
        call    draw_calendar
        cmp     byte [S_BAR], 0
        jne     .r
        call    draw_std_help
.a:     cmp     byte [S_BAR], 0
        jne     .t
        cmp     byte [S_PAGE], 2
        jne     .t
        call    draw_adv_help
.t:     cmp     byte [S_PAGE], 3
        jb      .r
        call    draw_msg
.r:     popa
        ret
kind_draw: dw draw_enum, draw_date, draw_time, draw_hd, draw_act

; attribute for a value: AH = selected (and AL = this subfield is the one)
sel_attr:
        mov     al, A_VAL
        or      ah, ah
        jz      .r
        mov     al, A_SEL
.r:     jmp     set_attr

; ---------------------------------------------- enum
; value index of item BX -> AL
enum_get:
        push    bx
        push    cx
        push    si
        xor     ah, ah
        mov     al, [cs:bx + I_IDX]
        mov     si, ax
        mov     al, [CMBUF - 0x10 + si]
        mov     cl, [cs:bx + I_SHIFT]
        shr     al, cl
        and     al, [cs:bx + I_MASK]
        xor     al, [cs:bx + I_XOR]
        mov     si, [cs:bx + I_MAP]
        or      si, si
        jz      .r
        xor     cx, cx                  ; find it in the map
.m:     cmp     [cs:si], al
        je      .f
        inc     si
        inc     cl
        cmp     cl, [cs:bx + I_CNT]
        jb      .m
        xor     cl, cl
.f:     mov     al, cl
.r:     cmp     al, [cs:bx + I_CNT]
        jb      .x
        xor     al, al
.x:     pop     si
        pop     cx
        pop     bx
        ret

; AL = value index -> item BX
enum_set:
        pusha
        mov     si, [cs:bx + I_MAP]
        or      si, si
        jz      .n
        xor     ah, ah
        add     si, ax
        mov     al, [cs:si]
.n:     xor     al, [cs:bx + I_XOR]
        and     al, [cs:bx + I_MASK]
        mov     cl, [cs:bx + I_SHIFT]
        shl     al, cl
        mov     dl, [cs:bx + I_MASK]
        shl     dl, cl
        not     dl
        xor     ah, ah
        push    ax
        mov     al, [cs:bx + I_IDX]
        mov     si, ax
        pop     ax
        and     [CMBUF - 0x10 + si], dl
        or      [CMBUF - 0x10 + si], al
        popa
        ret

; string of value AL of item BX -> SI
enum_str:
        push    bx
        xor     ah, ah
        mov     si, ax
        shl     si, 1
        add     si, [cs:bx + I_LIST]
        mov     si, [cs:si]
        pop     bx
        ret

draw_enum:
        pusha
        mov     dh, [cs:bx + I_ROW]
        mov     dl, [cs:bx + I_VCOL]
        call    gotoxy
        mov     al, A_VAL
        call    set_attr
        xor     ch, ch
        mov     cl, [cs:bx + I_WID]
        mov     al, ' '
        call    prep
        call    gotoxy
        call    sel_attr
        push    ax
        call    enum_get
        call    enum_str
        call    pstr
        pop     ax
        popa
        ret

; ---------------------------------------------- date / time
; subfield layout: date "Www, Mmm dd yyyy", time "hh : mm : ss"
draw_date:
        pusha
        mov     dh, [cs:bx + I_ROW]
        mov     dl, [cs:bx + I_VCOL]
        call    gotoxy
        mov     cl, ah                  ; CL = selected
        mov     al, A_VAL
        call    set_attr
        call    weekday
        xor     ah, ah
        mov     si, ax
        shl     si, 1
        mov     si, [cs:si + s_days]
        call    pstr
        mov     al, ','
        call    pchar
        mov     al, ' '
        call    pchar
        ; month
        mov     ch, 0
        call    sub_attr
        xor     bh, bh
        mov     bl, [RTC_V + 4]
        dec     bx
        and     bx, 0x0F
        shl     bx, 1
        mov     si, [cs:bx + s_months]
        call    pstr
        mov     al, A_VAL
        call    set_attr
        mov     al, ' '
        call    pchar
        mov     ch, 1
        call    sub_attr
        mov     al, [RTC_V + 3]
        call    pdec2
        mov     al, A_VAL
        call    set_attr
        mov     al, ' '
        call    pchar
        mov     ch, 2
        call    sub_attr
        call    year4
        xor     di, di
        or      cl, cl
        jz      .yn
        cmp     byte [S_SUB], 2
        jne     .yn
        cmp     byte [S_NUMED], 0
        je      .yn
        mov     ax, [S_YEDIT]           ; the digits typed so far
        inc     di
.yn:    call    pdec16
        or      di, di
        jz      .y4
        mov     al, ' '                 ; to 4 characters
        cmp     word [S_YEDIT], 1000
        jae     .y4
        call    pchar
        cmp     word [S_YEDIT], 100
        jae     .y4
        call    pchar
        cmp     word [S_YEDIT], 10
        jae     .y4
        call    pchar
.y4:
        mov     al, A_VAL
        call    set_attr
        mov     al, ' '
        call    pchar
        popa
        ret
; CL = item selected, CH = this subfield: attribute
sub_attr:
        push    ax
        mov     al, A_VAL
        or      cl, cl
        jz      .r
        cmp     ch, [S_SUB]
        jne     .r
        mov     al, A_SEL
.r:     call    set_attr
        pop     ax
        ret

draw_time:
        pusha
        mov     dh, [cs:bx + I_ROW]
        mov     dl, [cs:bx + I_VCOL]
        call    gotoxy
        mov     cl, ah
        mov     ch, 0
        call    sub_attr
        mov     al, [RTC_V + 2]
        call    pdec2
        mov     al, A_VAL
        call    set_attr
        mov     si, s_colon3
        call    pstr
        mov     ch, 1
        call    sub_attr
        mov     al, [RTC_V + 1]
        call    pdec2
        mov     al, A_VAL
        call    set_attr
        call    pstr
        mov     ch, 2
        call    sub_attr
        mov     al, [RTC_V + 0]
        call    pdec2
        popa
        ret

; ---------------------------------------------- hard disk
; "Hard Disk C: Type  : 47 = USER TYPE  Cyln Head WPcom LZone Sect Size"
HD_C_CYL equ    39
HD_C_HD  equ    45
HD_C_WP  equ    50
HD_C_LZ  equ    56
HD_C_SEC equ    62
HD_C_SZ  equ    67

draw_hd:
        pusha
        mov     cl, [cs:bx + I_IDX]     ; unit
        mov     ch, ah                  ; selected
        mov     dh, [cs:bx + I_ROW]
        mov     dl, 0x18                ; ": " at 22, value at 24
        push    dx
        mov     dl, 22
        call    gotoxy
        mov     al, A_LBL
        call    set_attr
        mov     al, ':'
        call    pchar
        pop     dx
        call    gotoxy
        mov     al, A_VAL
        call    set_attr
        push    cx
        mov     cx, 80 - 24 - 1
        mov     al, ' '
        call    prep
        pop     cx
        call    gotoxy
        ; the type
        push    cx
        mov     cl, ch
        mov     ch, 0
        call    sub_attr
        pop     cx
        call    hd_get
        cmp     al, 0xFF
        jne     .n1
        mov     si, s_hd_auto
        call    pstr
        jmp     short .geo
.n1:    or      al, al
        jnz     .n2
        mov     si, s_hd_none
        call    pstr
        jmp     .x
.n2:    xor     ah, ah
        push    ax
        call    pdec16
        pop     ax
        cmp     al, 47
        jne     .geo
        mov     si, s_hd_user
        call    pstr
.geo:   ; the numbers
        push    cx
        call    cfg_drive               ; SI = record
        pop     cx
        test    byte [si + D_FLAGS], F_PRESENT
        jnz     .pr
        mov     al, A_VAL
        call    set_attr
        mov     dl, HD_C_CYL
        call    gotoxy
        push    si
        mov     si, s_hd_nf
        call    hd_get
        cmp     al, 0xFF
        je      .nf
        mov     si, s_hd_bad
.nf:    call    pstr
        pop     si
        jmp     .x
.pr:    call    hd_get
        mov     bl, al                  ; BL = setting
        ; cylinders (subfield 1)
        mov     dl, HD_C_CYL
        mov     ax, [si + D_PC]
        mov     bh, 1
        call    hd_num
        mov     dl, HD_C_HD
        xor     ah, ah
        mov     al, [si + D_PH]
        mov     bh, 2
        call    hd_num
        ; write precompensation and landing zone: ROM table / user / -
        call    hd_wplz                 ; AX = wpcom, DX? -> AX wp, DI lz
        push    di
        mov     dl, HD_C_WP
        mov     bh, 3
        call    hd_num
        pop     ax
        mov     dl, HD_C_LZ
        mov     bh, 4
        call    hd_num
        mov     dl, HD_C_SEC
        xor     ah, ah
        mov     al, [si + D_PS]
        mov     bh, 5
        call    hd_num
        mov     dl, HD_C_SZ
        call    gotoxy
        mov     al, A_VAL
        call    set_attr
        push    dx
        call    log_size
        mov     cx, 2048
        call    div32
        call    pdec
        pop     dx
        push    si
        mov     si, s_mb
        call    pstr
        pop     si
.x:     popa
        ret

; number AX at column DL (row DH); subfield BH; editable only for type 47
hd_num: push    ax
        call    gotoxy
        mov     al, A_VAL
        or      ch, ch
        jz      .a
        cmp     bl, 47
        jne     .a
        cmp     bh, [S_SUB]
        jne     .a
        mov     al, A_SEL
.a:     call    set_attr
        pop     ax
        cmp     ax, 0xFFFF
        je      .none
        jmp     pdec16
.none:  push    si
        mov     si, s_65535
        call    pstr
        pop     si
        ret

; write precompensation -> AX, landing zone -> DI, for drive CL setting BL
hd_wplz:
        cmp     bl, 47
        je      .u
        cmp     bl, 0xFF
        je      .auto
        ; ROM table: +5 precomp, +0Ch landing zone
        push    bx
        xor     bh, bh
        dec     bl
        shl     bx, 4
        mov     ax, [cs:bx + AWARD_TYPES + 5]
        mov     di, [cs:bx + AWARD_TYPES + 12]
        pop     bx
        ret
.u:     push    bx
        push    ax
        call    user_base
        pop     ax
        mov     ax, [bx + 3]
        mov     di, [bx + 6]
        pop     bx
        ret
.auto:  mov     ax, 0xFFFF
        mov     di, [si + D_PC]
        ret

draw_act:
        pusha
        mov     dh, [cs:bx + I_ROW]
        mov     dl, [cs:bx + I_LCOL]
        call    gotoxy
        mov     al, A_LBL
        or      ah, ah
        jz      .a
        mov     al, A_SEL
.a:     call    set_attr
        mov     al, ' '
        call    pchar
        mov     si, [cs:bx + I_LBL]
        call    pstr
        mov     al, ' '
        call    pchar
        popa
        ret

; ---------------------------------------------- page drawings
draw_standard:
        pusha
        mov     al, A_LBL
        mov     si, s_hdcols
        mov     dx, (8 << 8) | HD_C_CYL
        call    atxy
        ; memory
        mov     al, A_LBL
        mov     si, s_basemem
        mov     dx, 0x0634
        call    atxy
        mov     si, s_extmem
        mov     dx, 0x0734
        call    atxy
        mov     al, A_VAL
        call    set_attr
        mov     dx, 0x0642
        call    gotoxy
        mov     ax, [SIZEDBASE]
        or      ax, ax
        jnz     .b
        mov     ax, 640
.b:     call    pdec16
        mov     si, s_kb
        call    pstr
        mov     dx, 0x0742
        call    gotoxy
        mov     ax, [CMBUF + 0x30 - 0x10]
        call    pdec16
        call    pstr
        ; help box
        mov     dx, 0x1102
        mov     cx, 0x042C
        mov     al, A_SEL
        call    fillbox
        popa
        ret

draw_std_help:
        pusha
        mov     dx, 0x1103
        mov     cx, 0x042A
        mov     al, A_SEL
        call    fillbox
        xor     bh, bh
        mov     bl, [S_ITEM]
        shl     bx, 1
        mov     si, [cs:bx + std_help]
        mov     dx, 0x1104
.l:     cmp     byte [cs:si], 0
        je      .e
        mov     al, A_SEL
        call    atxy
.z:     cs lodsb                        ; past this line's 0
        or      al, al
        jnz     .z
        inc     dh
        jmp     .l
.e:     popa
        ret

; month calendar, today highlighted
draw_calendar:
        pusha
        mov     al, A_LBL
        mov     si, s_calhdr
        mov     dx, 0x0D33
        call    atxy
        mov     dx, 0x0E33              ; clear 6 week rows
        mov     cx, 6
.c:     push    cx
        call    gotoxy
        mov     al, A_VAL
        call    set_attr
        mov     cx, 21
        mov     al, ' '
        call    prep
        pop     cx
        inc     dh
        loop    .c
        mov     dl, 1
        call    weekday_of              ; AL = weekday of the 1st
        mov     bl, al                  ; BL = column
        mov     bh, 0x0E                ; BH = row
        call    mdays
        mov     cl, al                  ; CL = days
        mov     ch, 1                   ; CH = day
.d:     mov     dh, bh
        mov     al, 3
        mul     bl
        add     al, 0x33
        mov     dl, al
        call    gotoxy
        mov     al, A_VAL
        cmp     ch, [RTC_V + 3]
        jne     .n
        mov     al, A_SEL
.n:     call    set_attr
        mov     al, ch
        aam
        or      ah, ah
        jz      .sp
        add     ah, '0'
        jmp     short .t
.sp:    mov     ah, ' '
.t:     add     al, '0'
        push    ax
        mov     al, ah
        call    pchar
        pop     ax
        call    pchar
        inc     bl
        cmp     bl, 7
        jb      .w
        xor     bl, bl
        inc     bh
.w:     inc     ch
        cmp     ch, cl
        jbe     .d
        popa
        ret

draw_summary:
        pusha
        ; left pane
        mov     bx, sum_left
        call    sum_labels
        mov     bx, sum_right
        call    sum_labels
        mov     al, A_VAL
        call    set_attr
        mov     dx, 0x0617
        call    gotoxy
        mov     si, s_286
        call    pstr
        mov     dx, 0x0717
        call    gotoxy
        call    cpu_mhz
        call    pdec16
        mov     si, s_mhz
        call    pstr
        mov     dx, 0x0817
        call    gotoxy
        mov     si, s_present
        test    byte [0x410], 2
        jnz     .fp
        mov     si, s_none
.fp:    call    pstr
        mov     dx, 0x0917
        call    gotoxy
        mov     si, s_chipshort
        call    pstr
        mov     dx, 0x0B17
        call    gotoxy
        mov     ax, [SIZEDBASE]
        or      ax, ax
        jnz     .bm
        mov     ax, 640
.bm:    mov     bx, ax
        call    pdec16
        mov     al, 'K'
        call    pchar
        mov     dx, 0x0C17
        call    gotoxy
        mov     ax, [CMBUF + 0x30 - 0x10]
        add     bx, ax
        call    pdec16
        mov     al, 'K'
        call    pchar
        mov     dx, 0x0D17
        call    gotoxy
        mov     ax, bx
        call    pdec16
        mov     al, 'K'
        call    pchar
        mov     dx, 0x0F17
        call    gotoxy
        mov     si, s_core
        call    pstr
        mov     dx, 0x1017
        call    gotoxy
        mov     si, s_extver
        call    pstr
        ; right pane
        mov     dx, 0x063B
        call    gotoxy
        mov     al, [CMBUF + 0x10 - 0x10]
        shr     al, 4
        call    pfloppy
        mov     dx, 0x073B
        call    gotoxy
        mov     al, [CMBUF + 0x10 - 0x10]
        and     al, 0x0F
        call    pfloppy
        mov     cl, 0
        mov     dh, 9
        call    sum_disk
        mov     cl, 1
        mov     dh, 12
        call    sum_disk
        mov     dx, 0x0F3B
        call    gotoxy
        mov     al, A_VAL
        call    set_attr
        mov     bl, [CMBUF + CM_OPT - 0x10]
        and     bx, OPT_BOOT
        shl     bx, 1
        mov     si, [cs:bx + v_boot]
        call    pstr
        mov     dx, 0x103B
        call    gotoxy
        mov     si, s_off
        test    byte [CMBUF + CM_OPT - 0x10], OPT_NUML
        jz      .nl
        mov     si, s_on
.nl:    call    pstr
        mov     dx, 0x113B
        call    gotoxy
        mov     al, [CMBUF + 0x14 - 0x10]
        shr     al, 4
        and     ax, 3
        mov     bx, ax
        shl     bx, 1
        mov     si, [cs:bx + v_video]
        call    pstr
        ; footer
        mov     dx, 0x132B
        mov     si, s_sumfoot
        mov     al, A_LBL
        call    atxy
        popa
        ret

; label list BX: dw row/col, string ... 0FFFFh. Dots up to the value column.
sum_labels:
        pusha
.l:     cmp     byte [cs:bx], 0xFF
        je      .e
        mov     dh, [cs:bx]
        mov     dl, [cs:bx + 1]
        mov     si, [cs:bx + 3]
        mov     al, A_LBL
        call    atxy
        mov     al, 0x08
        call    set_attr
        mov     al, ' '
        call    pchar
        mov     cl, [cs:bx + 2]         ; value column
.d:     mov     ax, [VCUR]
        shr     ax, 1
        mov     ch, 80
        div     ch                      ; AH = column
        mov     al, ah
        inc     al
        cmp     al, cl
        jae     .de
        mov     al, 0xFA
        call    pchar
        jmp     .d
.de:    add     bx, 5
        jmp     .l
.e:     popa
        ret

; disk CL at row DH of the summary
sum_disk:
        pusha
        push    dx
        call    cfg_drive
        pop     dx
        mov     dl, 0x3B
        call    gotoxy
        mov     al, A_VAL
        call    set_attr
        test    byte [si + D_FLAGS], F_PRESENT
        jnz     .p
        push    si
        mov     si, s_none
        call    pstr
        pop     si
        jmp     .x
.p:     push    dx
        call    log_size
        mov     cx, 2048
        call    div32
        call    pdec
        pop     dx
        push    si
        mov     si, s_mb
        call    pstr
        pop     si
        mov     al, ' '
        call    pchar
        mov     al, '['
        call    pchar
        cmp     byte [si + D_TYPE], 0
        jne     .ty
        push    si
        mov     si, s_auto
        call    pstr
        pop     si
        jmp     short .tc
.ty:    xor     ah, ah
        mov     al, [si + D_TYPE]
        call    pdec16
.tc:    mov     al, ']'
        call    pchar
        ; physical / DOS
        inc     dh
        mov     dl, 0x2B
        push    si
        mov     si, s_phys
        mov     al, A_LBL
        call    atxy
        pop     si
        mov     dl, 0x3B
        call    gotoxy
        mov     al, A_VAL
        call    set_attr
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
        inc     dh
        mov     dl, 0x2B
        push    si
        mov     si, s_dosg
        mov     al, A_LBL
        call    atxy
        pop     si
        mov     dl, 0x3B
        call    gotoxy
        mov     al, A_VAL
        call    set_attr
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
.x:     popa
        ret

draw_adv:
        ret

; right pane: the values of the selected item
draw_adv_help:
        pusha
        mov     dx, 0x0529
        mov     cx, 0x1026
        mov     al, A_VAL
        call    fillbox
        mov     al, [S_ITEM]
        call    item_ptr
        mov     si, [cs:bx + I_LBL]
        mov     dx, 0x062B
        mov     al, A_VAL
        call    atxy
        call    enum_get
        mov     ch, al                  ; current
        xor     cl, cl
        mov     dh, 8
.l:     cmp     cl, [cs:bx + I_CNT]
        jae     .e
        mov     dl, 0x2D
        mov     al, A_LBL
        cmp     cl, ch
        jne     .n
        mov     al, A_VAL
.n:     call    gotoxy
        call    set_attr
        mov     al, ' '
        cmp     cl, ch
        jne     .m
        mov     al, 0x10                ; arrow at the current value
.m:     call    pchar
        mov     al, ' '
        call    pchar
        mov     al, cl
        call    enum_str
        call    pstr
        inc     cl
        inc     dh
        jmp     .l
.e:     popa
        ret

draw_tools:
        ret

; Tools / Exit: the message line
draw_msg:
        pusha
        mov     dx, 0x1104
        call    gotoxy
        mov     al, A_VAL
        call    set_attr
        mov     cx, 72
        mov     al, ' '
        call    prep
        mov     si, [S_MSG]
        or      si, si
        jz      .r
        mov     dx, 0x1106
        mov     al, A_VAL
        call    atxy
.r:     popa
        ret

; ============================================================== keys
; AX = key. CF = page changed
page_key:
        cmp     ah, 0x48                ; up
        je      .up
        cmp     ah, 0x50                ; down
        je      .dn
        mov     word [S_MSG], 0
        push    ax
        mov     al, [S_ITEM]
        call    item_ptr
        pop     ax
        xor     ch, ch
        mov     cl, [cs:bx + I_KIND]
        mov     di, cx
        shl     di, 1
        jmp     [cs:di + kind_key]
.up:    call    leave_field
        cmp     byte [S_ITEM], 0        ; Up on the first item: tab bar
        jne     .u1
        mov     byte [S_BAR], 1
        stc
        ret
.u1:    dec     byte [S_ITEM]
        jns     .ok
        call    cur_page
        mov     al, [cs:bx + 2]
        dec     al
        mov     [S_ITEM], al
        jmp     short .ok
.dn:    call    leave_field
        inc     byte [S_ITEM]
        call    cur_page
        mov     al, [S_ITEM]
        cmp     al, [cs:bx + 2]
        jb      .ok
        mov     byte [S_ITEM], 0
.ok:    mov     byte [S_SUB], 0
        clc
        ret
kind_key: dw key_enum, key_date, key_time, key_hd, key_act

; leaving a field after typing: values were checked while typing
; A year typed as 2 digits counts as 1980-2079 (80-99 = 19xx).
leave_field:
        cmp     byte [S_NUMED], 0
        je      .r
        mov     byte [S_NUMED], 0
        cmp     byte [S_PAGE], 1
        jne     .r
        cmp     byte [S_ITEM], 0
        jne     .r
        cmp     byte [S_SUB], 2
        jne     .r
        pusha
        mov     ax, [S_YEDIT]
        cmp     ax, 100
        jae     .p
        add     ax, 1900
        cmp     ax, 1980
        jae     .s
        add     ax, 100
.s:     call    key_date.sety
.p:     popa
.r:     ret

; +1 / -1 / 0 for AX = key: PgDn, Right(*), Space, '+' -> +1; PgUp, Left(*),
; '-' -> -1. (*) only when ARROWS = 1. -> CL (0 = not a change key)
chg_dir:
        mov     cl, 1
        cmp     ah, 0x51
        je      .r
        cmp     al, ' '
        je      .r
        cmp     al, '+'
        je      .r
        mov     cl, 0xFF
        cmp     ah, 0x49
        je      .r
        cmp     al, '-'
        je      .r
        mov     cl, 0
.r:     ret

key_enum:
        call    chg_dir                 ; PgUp/PgDn, +/-, space (no arrows)
        or      cl, cl
        jz      .x
.c:     call    enum_get
        add     al, cl
        cmp     al, [cs:bx + I_CNT]
        jb      .s
        or      cl, cl
        js      .w
        xor     al, al
        jmp     short .s
.w:     mov     al, [cs:bx + I_CNT]
        dec     al
.s:     call    enum_set
.x:     clc
        ret

key_act:
        cmp     al, 0x0D
        jne     .x
        xor     bh, bh
        mov     bl, [S_ITEM]
        cmp     byte [S_PAGE], 4
        jne     .t
        add     bl, 3
.t:     shl     bx, 1
        call    [cs:bx + act_fn]
.x:     clc
        ret
act_fn: dw act_dflt, act_poweron, act_detect, act_save, act_quit

act_dflt:
        call    defaults_setup
        ret
act_poweron:
        call    defaults_poweron
        ret
act_detect:
        pusha
        mov     dx, 0x1106
        mov     si, s_detecting
        mov     al, A_VAL
        call    atxy
        call    detect_drives
        ; found: Auto; not found: Not Installed (no probing at boot)
        xor     cx, cx
.u:     mov     al, DRV_SIZE
        mul     cl
        add     ax, SDRV
        mov     si, ax
        mov     al, 0xFF
        test    byte [si + D_FLAGS], F_PRESENT
        jnz     .s
        xor     al, al
.s:     call    hd_set
        inc     cl
        cmp     cl, 2
        jb      .u
        mov     word [S_MSG], s_m_det
        popa
        ret
act_save:
        mov     si, s_q_save
        call    confirm
        jc      .r
        jmp     exit_save
.r:     pop     ax                      ; (return address of key_act)
        pop     ax                      ; (of page_key)
        jmp     ext_setup.redraw
act_quit:
        mov     si, s_q_quit
        call    confirm
        jc      act_save.r
        pop     ax
        pop     ax
        jmp     exit_nosave

; ---------------------------------------------- numbers
; digit AL typed into value DX (max BX): -> DX
num_digit:
        push    ax
        sub     al, '0'
        xor     ah, ah
        cmp     byte [S_NUMED], 0
        jne     .m
        mov     byte [S_NUMED], 1
        mov     dx, ax
        jmp     short .c
.m:     push    ax
        mov     ax, 10
        mul     dx
        pop     dx
        jc      .re
        add     ax, dx
        jc      .re
        mov     dx, ax
.c:     cmp     dx, bx
        jbe     .r
.re:    pop     ax
        push    ax
        sub     al, '0'
        xor     ah, ah
        mov     dx, ax                  ; too big: start again with this digit
.r:     pop     ax
        ret

; ---------------------------------------------- date
; subfield limits: month 1-12, day 1-days, year 1980-2079
key_date:
        cmp     al, 0x0D                ; Enter: done typing
        jne     .ne
        call    leave_field
        jmp     .x
.ne:    call    subfield_lr             ; Left/Right: subfield 0-2
        jnc     .x
        call    chg_dir
        mov     ch, [S_SUB]
        cmp     al, '0'
        jb      .nd
        cmp     al, '9'
        ja      .nd
        ; typing
        or      ch, ch
        jnz     .td
        xor     dh, dh
        mov     dl, [RTC_V + 4]
        mov     bx, 12
        call    num_digit
        or      dl, dl
        jz      .x
        mov     [RTC_V + 4], dl
        mov     bx, 4
        jmp     .fix
.td:    cmp     ch, 1
        jne     .ty
        xor     dh, dh
        mov     dl, [RTC_V + 3]
        mov     bx, 31
        call    num_digit
        or      dl, dl
        jz      .x
        mov     [RTC_V + 3], dl
        mov     bx, 3
        jmp     .fix
.ty:    mov     dx, [S_YEDIT]
        mov     bx, 2079
        call    num_digit
        mov     [S_YEDIT], dx
        cmp     dx, 1980
        jb      .x                      ; not yet a whole year
        mov     ax, dx
        jmp     short .sety
.nd:    or      cl, cl
        jz      .x
        or      ch, ch
        jnz     .dd
        mov     al, [RTC_V + 4]         ; month
        add     al, cl
        jnz     .m1
        mov     al, 12
.m1:    cmp     al, 12
        jbe     .m2
        mov     al, 1
.m2:    mov     [RTC_V + 4], al
        mov     bx, 4
        jmp     short .fix
.dd:    cmp     ch, 1
        jne     .yy
        call    mdays
        mov     ah, al
        mov     al, [RTC_V + 3]
        add     al, cl
        jnz     .d1
        mov     al, ah
.d1:    cmp     al, ah
        jbe     .d2
        mov     al, 1
.d2:    mov     [RTC_V + 3], al
        mov     bx, 3
        jmp     short .fix
.yy:    call    year4
        mov     ch, cl
        sar     cx, 8                   ; CX = -1 / +1
        add     ax, cx
        cmp     ax, 1980
        jae     .y1
        mov     ax, 2079
.y1:    cmp     ax, 2079
        jbe     .sety
        mov     ax, 1980
.sety:  mov     bl, 100
        div     bl
        mov     [RTC_V + 6], al
        mov     [RTC_V + 5], ah
        mov     bx, 6
        call    rtc_write
        mov     bx, 5
.fix:   ; the day must fit the month
        push    bx
        call    mdays
        cmp     [RTC_V + 3], al
        jbe     .f
        mov     [RTC_V + 3], al
        mov     bx, 3
        call    rtc_write
.f:     pop     bx
        call    rtc_write
.x:     clc
        ret

; Left/Right move the subfield (0 .. SUBMAX). CF = not such a key
subfield_lr:
        mov     dh, 2
subfield_lr_n:
        cmp     ah, 0x4D
        jne     .l
        call    leave_field
        inc     byte [S_SUB]
        cmp     [S_SUB], dh
        jbe     .r
        mov     byte [S_SUB], 0
        jmp     short .r
.l:     cmp     ah, 0x4B
        jne     .no
        call    leave_field
        dec     byte [S_SUB]
        jns     .r
        mov     [S_SUB], dh
.r:     clc
        ret
.no:    stc
        ret

; ---------------------------------------------- time
key_time:
        call    subfield_lr
        jnc     .x
        call    chg_dir
        xor     bh, bh
        mov     bl, 2
        sub     bl, [S_SUB]             ; RTC_V index: 2 hour, 1 min, 0 sec
        mov     dl, 59
        cmp     bl, 2
        jne     .lim
        mov     dl, 23
.lim:   cmp     al, '0'
        jb      .nd
        cmp     al, '9'
        ja      .nd
        mov     di, bx
        xor     dh, dh
        mov     bx, dx                  ; max
        mov     dl, [RTC_V + di]
        call    num_digit
        mov     bx, di
        mov     [RTC_V + bx], dl
        call    rtc_write
        jmp     short .x
.nd:    or      cl, cl
        jz      .x
        mov     al, [RTC_V + bx]
        add     al, cl
        cmp     al, 0xFF
        jne     .a
        mov     al, dl
.a:     cmp     al, dl
        jbe     .s
        xor     al, al
.s:     mov     [RTC_V + bx], al
        call    rtc_write
.x:     clc
        ret

; ---------------------------------------------- hard disk
; subfield 0 = type; type 47: 1 cyl, 2 heads, 3 wpcom, 4 landing, 5 sectors
key_hd:
        mov     cl, [cs:bx + I_IDX]     ; unit
        push    ax
        call    hd_get
        mov     ch, al                  ; CH = setting
        pop     ax
        xor     dh, dh
        cmp     ch, 47
        jne     .lr
        mov     dh, 5
.lr:    call    subfield_lr_n
        jnc     .x
        cmp     byte [S_SUB], 0
        jne     .uf
        cmp     al, '0'
        jb      .nd
        cmp     al, '9'
        ja      .nd
        xor     dx, dx
        mov     dl, ch
        cmp     dl, 0xFF
        jne     .t0
        xor     dl, dl
.t0:    mov     bx, 47
        call    num_digit
        mov     al, dl
        cmp     al, 15
        je      .x
        cmp     al, AWARD_NTYPES
        jbe     .set
        cmp     al, 47
        jne     .x
.set:   call    hd_set
        cmp     al, 47
        jne     .x
        call    user_init
        jmp     short .x
.nd:    push    cx
        call    chg_dir
        mov     dl, cl
        pop     cx
        or      dl, dl
        jz      .x
        mov     al, ch
        cmp     dl, 1
        jne     .p
        call    hd_next
        jmp     short .s2
.p:     call    hd_prev
.s2:    call    leave_field
        jmp     .set
.uf:    call    user_key
.x:     clc
        ret

; a new user type: start from what IDENTIFY found, or 1024/16/63
user_init:
        pusha
        call    user_base               ; BX
        cmp     word [bx], 0
        jne     .r
        mov     al, DRV_SIZE
        mul     cl
        add     ax, SDRV
        mov     si, ax
        mov     ax, 1024
        mov     dx, 0x3F10              ; 63 sectors, 16 heads
        test    byte [si + D_FLAGS], F_PRESENT
        jz      .w
        mov     ax, [si + D_PC]
        mov     dl, [si + D_PH]
        mov     dh, [si + D_PS]
.w:     mov     [bx], ax
        mov     [bx + 2], dl
        mov     word [bx + 3], 0xFFFF
        mov     byte [bx + 5], 0
        cmp     dl, 8
        jbe     .c
        mov     byte [bx + 5], 0x08
.c:     mov     [bx + 6], ax
        mov     [bx + 8], dh
.r:     popa
        ret

; user type subfield keys (CL = unit)
; field: offset in the 9 bytes, size, min, max
user_fld:
        db      0, 2
        dw      1, 16383
        db      2, 1
        dw      1, 16
        db      3, 2
        dw      0, 65535
        db      6, 2
        dw      0, 16383
        db      8, 1
        dw      1, 63
user_key:
        push    cx
        call    chg_dir
        mov     ch, cl
        pop     dx                      ; DL = unit
        mov     cl, dl
        push    ax
        call    user_base               ; BX = the 9 bytes
        pop     ax
        xor     dh, dh
        mov     dl, [S_SUB]
        dec     dl
        mov     di, dx
        shl     di, 1
        add     di, dx
        shl     di, 1                   ; DI = 6 * field
        add     di, user_fld
        xor     dh, dh
        mov     dl, [cs:di]
        mov     si, bx
        add     si, dx                  ; SI = the value
        mov     dx, [si]
        cmp     byte [cs:di + 1], 1
        jne     .w
        xor     dh, dh
.w:     cmp     al, '0'
        jb      .nd
        cmp     al, '9'
        ja      .nd
        mov     bx, [cs:di + 4]
        call    num_digit
        jmp     short .st
.nd:    or      ch, ch
        jz      .x
        cmp     ch, 1
        jne     .dec
        cmp     dx, [cs:di + 4]
        jae     .min
        inc     dx
        jmp     short .st
.min:   mov     dx, [cs:di + 2]
        jmp     short .st
.dec:   cmp     dx, [cs:di + 2]
        jbe     .max
        dec     dx
        jmp     short .st
.max:   mov     dx, [cs:di + 4]
.st:    cmp     dx, [cs:di + 2]
        jae     .s2
        cmp     byte [S_NUMED], 0
        jne     .s2                     ; still typing (may grow)
        mov     dx, [cs:di + 2]
.s2:    cmp     byte [cs:di + 1], 1
        jne     .s16
        mov     [si], dl
        jmp     short .x
.s16:   mov     [si], dx
.x:     ret

; ============================================================== items
std_items:
        ITEM    6, 2, 24, K_DATE, s_i_date, 0, 0, 0, 0, 0, 16, 0, 0
        ITEM    7, 2, 24, K_TIME, s_i_time, 0, 0, 0, 0, 0, 12, 0, 0
        ITEM    9, 2, 24, K_HD,   s_i_hdc, 0, 0, 0, 0, 0, 14, 0, 0
        ITEM   10, 2, 24, K_HD,   s_i_hdd, 1, 0, 0, 0, 0, 14, 0, 0
        ITEM   11, 2, 24, K_ENUM, s_xl, CM_OPT3, 0, 1, 0, 2, 14, v_xl, 0
        ITEM   12, 2, 24, K_ENUM, s_i_fda, 0x10, 4, 0x0F, 0, 5, 14, v_floppy, 0
        ITEM   13, 2, 24, K_ENUM, s_i_fdb, 0x10, 0, 0x0F, 0, 5, 14, v_floppy, 0
        ITEM   14, 2, 24, K_ENUM, s_i_disp, 0x14, 4, 0x03, 0, 4, 14, v_video, 0
        ITEM   15, 2, 24, K_ENUM, s_kbd, CM_OPT2, 5, 1, 0, 2, 14, v_kbd, 0
        ITEM   16, 2, 24, K_ENUM, s_speed, 0x3E, 3, 7, 0, 3, 14, v_speed, 0
NSTD    equ     10
std_help: dw h_date, h_time, h_hd, h_hd, h_xl, h_fd, h_fd, h_disp, h_kbd, h_speed

adv_items:
        ITEM    5, 2, 31, K_ENUM, s_a_kbprog, CM_TYP, 7, 1, 0, 2, 8, v_disen, 0
        ITEM    6, 2, 31, K_ENUM, s_a_delay,  CM_TYP, 4, 3, 1, 4, 8, v_delay, 0
        ITEM    7, 2, 31, K_ENUM, s_a_rate,   CM_TYP, 0, 0x0F, 0, 9, 8, v_rate, 0
        ITEM    8, 2, 31, K_ENUM, s_a_qbase,  CM_TYP, 6, 1, 0, 2, 8, v_fullq, 0
        ITEM    9, 2, 31, K_ENUM, s_a_qext,   CM_OPT, 2, 1, 0, 2, 8, v_fullq, 0
        ITEM   10, 2, 31, K_ENUM, s_a_seek,   CM_OPT, 6, 1, 0, 2, 8, v_endis, 0
        ITEM   11, 2, 31, K_ENUM, s_a_delmsg, CM_OPT, 7, 1, 0, 2, 8, v_endis, 0
        ITEM   12, 2, 31, K_ENUM, s_a_halt,   0x3E, 0, 7, 0, 5, 8, v_halt, m_halt
        ITEM   13, 2, 31, K_ENUM, s_a_num,    CM_OPT, 3, 1, 0, 2, 8, v_offon, 0
        ITEM   14, 2, 31, K_ENUM, s_a_boot,   CM_OPT, 0, 3, 0, 4, 8, v_boot, 0
        ITEM   15, 2, 31, K_ENUM, s_a_post,   CM_OPT2, 0, 1, 0, 2, 8, v_post, 0
        ITEM   16, 2, 31, K_ENUM, s_a_rommsg, CM_OPT2, 1, 1, 0, 2, 8, v_hidshow, 0
        ITEM   17, 2, 31, K_ENUM, s_a_block,  CM_OPT2, 2, 1, 0, 2, 8, v_disauto, 0
        ITEM   18, 2, 31, K_ENUM, s_a_parity, CM_OPT2, 3, 1, 0, 2, 8, v_endis, 0
        ITEM   19, 2, 31, K_ENUM, s_a_swap,   CM_OPT2, 4, 1, 0, 2, 8, v_disen, 0
        ITEM   20, 2, 31, K_ENUM, s_a_beep,   CM_OPT2, 6, 3, 0, 4, 8, v_beep, 0
NADV    equ     16

tool_items:
        ITEM    7, 27, 0, K_ACT, s_x_dflt, 0, 0, 0, 0, 0, 0, 0, 0
        ITEM    9, 27, 0, K_ACT, s_x_pwr, 1, 0, 0, 0, 0, 0, 0, 0
        ITEM   11, 27, 0, K_ACT, s_x_det, 2, 0, 0, 0, 0, 0, 0, 0
NTOOL   equ     3
exit_items:
        ITEM    7, 27, 0, K_ACT, s_x_save, 3, 0, 0, 0, 0, 0, 0, 0
        ITEM    9, 27, 0, K_ACT, s_x_quit, 4, 0, 0, 0, 0, 0, 0, 0
NEXIT   equ     2

sum_left:
        db      6, 3, 23
        dw      s_su_cpu
        db      7, 3, 23
        dw      s_su_clk
        db      8, 3, 23
        dw      s_su_fpu
        db      9, 3, 23
        dw      s_su_chip
        db      11, 3, 23
        dw      s_su_base
        db      12, 3, 23
        dw      s_su_ext
        db      13, 3, 23
        dw      s_su_tot
        db      15, 3, 23
        dw      s_su_core
        db      16, 3, 23
        dw      s_su_ext2
        dw      0xFFFF
sum_right:
        db      6, 0x2B, 0x3B
        dw      s_fda
        db      7, 0x2B, 0x3B
        dw      s_fdb
        db      9, 0x2B, 0x3B
        dw      s_su_hdc
        db      12, 0x2B, 0x3B
        dw      s_su_hdd
        db      15, 0x2B, 0x3B
        dw      s_su_boot
        db      16, 0x2B, 0x3B
        dw      s_su_num
        db      17, 0x2B, 0x3B
        dw      s_su_vid
        dw      0xFFFF

; ============================================================== texts
s_title:  db 'Award 286 BIOS Setup  ', 0xFE, '  Auva 286 extension ', VERSION_STR, 0
s_title2: db 'Headland G2 GC101/GC102'
s_title2_e: db 0
s_t_sum:  db 'Summary', 0
s_t_std:  db 'Standard', 0
s_t_adv:  db 'Advanced', 0
s_t_tools: db 'Tools', 0
s_t_exit: db 'Exit', 0
s_k_bar:  db 0x1B, 0x1A, ':Page  Enter:Open  ESC:Exit  F6/F7:Setup/Power-On Defaults  F10:Save', 0
s_k_sum:  db 'ESC:Exit  Tab/', 0x1B, 0x1A, ':Page  F6/F7:Setup/Power-On Defaults  F10:Save & Exit', 0
s_k_std:  db 'ESC:Back  Tab:Page  ', 0x18, 0x19, 0x1B, 0x1A, ':Select  PgUp/PgDn/0-9:Modify  F10:Save', 0
s_k_adv:  db 'ESC:Back  Tab:Page  ', 0x18, 0x19, ':Select  PgUp/PgDn:Modify  F10:Save', 0
s_k_act:  db 'ESC:Back  Tab:Page  ', 0x18, 0x19, ':Select  Enter:Run  F10:Save & Exit', 0
s_detecting: db 'Detecting IDE drives ...', 0
s_q_save: db ' Save to CMOS and EXIT (Y/N)? ', 0
s_q_quit: db ' Quit without saving (Y/N)?   ', 0
s_q_f5:   db ' Undo all changes (Y/N)?      ', 0
s_q_f6:   db ' Load Setup Defaults (Y/N)?   ', 0
s_q_f7:   db ' Load Power-On Defaults (Y/N)?', 0
s_m_dflt: db 'Defaults loaded (Advanced page). F10 saves them.', 0
s_m_old:  db 'Values loaded from the CMOS again.', 0
s_m_det:  db 'Drives found are set to Auto, the others to Not Installed.', 0
s_colon3: db ' : ', 0
s_colon2: db ': ', 0
s_i_date: db 'Date (mn/date/year)', 0
s_i_time: db 'Time (hour/min/sec)', 0
s_i_hdc:  db 'Hard Disk C: Type', 0
s_i_hdd:  db 'Hard Disk D: Type', 0
s_i_fda:  db 'Floppy Drive A:', 0
s_i_fdb:  db 'Floppy Drive B:', 0
s_i_disp: db 'Primary Display', 0
s_kbd:    db 'Keyboard', 0
s_installed: db 'Installed', 0
s_basemem: db 'Base Memory :', 0
s_extmem: db 'Ext. Memory :', 0
s_hdcols: db 'Cyln  Head WPcom LZone Sect Size', 0
s_hd_auto: db 'Auto', 0
s_hd_none: db 'Not Installed', 0
s_hd_user: db ' = USER TYPE', 0
s_hd_nf:  db '(no drive found)', 0
s_hd_bad: db '(not valid)', 0
s_65535:  db '65535', 0
s_calhdr: db 'Su Mo Tu We Th Fr Sa', 0
s_days:   dw d_su, d_mo, d_tu, d_we, d_th, d_fr, d_sa
d_su: db 'Sun', 0
d_mo: db 'Mon', 0
d_tu: db 'Tue', 0
d_we: db 'Wed', 0
d_th: db 'Thu', 0
d_fr: db 'Fri', 0
d_sa: db 'Sat', 0
s_months: dw m01, m02, m03, m04, m05, m06, m07, m08, m09, m10, m11, m12, m01, m01, m01, m01
m01: db 'Jan', 0
m02: db 'Feb', 0
m03: db 'Mar', 0
m04: db 'Apr', 0
m05: db 'May', 0
m06: db 'Jun', 0
m07: db 'Jul', 0
m08: db 'Aug', 0
m09: db 'Sep', 0
m10: db 'Oct', 0
m11: db 'Nov', 0
m12: db 'Dec', 0
h_date:   db 'Month : Jan, Feb, ..... Dec', 0
          db 'Date  : 01, 02, 03 ... 31', 0
          db 'Year  : 1980 ... 2079', 0, 0
h_time:   db 'Hour   : 00 ... 23', 0
          db 'Minute : 00 ... 59', 0
          db 'Second : 00 ... 59', 0, 0
h_hd:     db 'Auto : detected at every boot', 0
          db '1-46 : standard types, Not Installed', 0
          db '47   : user type (', 0x1B, 0x1A, ' to the values)', 0, 0
h_fd:     db 'Not Installed, 360 KB 5', 0xAC, '", 1.2 MB 5', 0xAC, '",', 0
          db '720 KB 3', 0xAB, '", 1.44 MB 3', 0xAB, '"', 0, 0
h_disp:   db 'VGA/PGA/EGA, CGA 40, CGA 80,', 0
          db 'Monochrome', 0, 0
s_a_kbprog: db 'Typematic Rate Programming', 0
s_a_delay: db 'Typematic Rate Delay (msec)', 0
s_a_rate: db 'Typematic Rate (Chars/Sec)', 0
s_a_qbase: db 'Base Memory Test', 0
s_a_qext: db 'Above 1 MB Memory Test', 0
s_a_seek: db 'Floppy Drive Seek At Boot', 0
s_a_delmsg: db 'Hit <DEL> Message Display', 0
s_a_halt: db 'Wait For <F1> If Error', 0
s_a_num:  db 'System Boot Up Num Lock', 0
s_a_boot: db 'System Boot Up Sequence', 0
s_a_post: db 'POST Screen', 0
s_a_rommsg: db 'Option ROM Messages', 0
s_a_block: db 'IDE Block Mode', 0
s_a_parity: db 'Memory Parity Check', 0
s_a_swap: db 'Swap Floppy Drives', 0
s_a_beep: db 'Boot Up Beeps', 0
v_beep:   dw t_ena, t_bstart, t_bend, t_dis
t_bstart: db 'Start', 0
t_bend:   db 'End', 0
v_disauto: dw t_dis, t_auto2
t_auto2:  db 'Auto', 0
v_kbd:    dw s_installed, t_notinst
t_notinst: db 'Not Installed', 0
h_speed:  db 'Award',39,'s Speed Select: the speed the', 0
          db 'keyboard controller sets at the end of', 0
          db 'POST. Ctrl+Alt+Grey +/- switch later.', 0, 0
s_speed:  db 'CPU Speed At Boot', 0
v_speed:  dw t_nochg, t_low, t_high
t_nochg:  db 'No Change', 0
t_low:    db 'Low', 0
t_high:   db 'High', 0
h_xl:     db 'Auto: no translation up to 504 MB.', 0
          db 'LBA: LBA-assist geometry, as newer PCs', 0
          db '(swap CF cards). Changes the geometry:', 0
          db 'repartition after changing. Next boot.', 0, 0
s_xl:     db 'Disk Translation', 0
v_xl:     dw t_auto2, t_lbaxl
t_lbaxl:  db 'LBA', 0
h_kbd:    db 'Not Installed: no keyboard error at boot', 0
          db '(no typematic and NumLock either)', 0, 0
v_hidshow: dw t_hidden, t_shown
t_hidden: db 'Hidden', 0
t_shown:  db 'Shown', 0
s_x_dflt: db 'Load BIOS Setup Defaults', 0
s_x_pwr:  db 'Load Power-On Defaults  ', 0
s_x_det:  db 'Auto-Detect Hard Disks  ', 0
s_x_save: db 'Save Changes and Exit   ', 0
s_x_quit: db 'Exit Without Saving     ', 0
s_su_cpu: db 'CPU Type', 0
s_su_clk: db 'CPU Clock', 0
s_su_fpu: db 'Math Unit', 0
s_su_chip: db 'Chipset', 0
s_su_base: db 'Base Memory', 0
s_su_ext: db 'Extended Memory', 0
s_su_tot: db 'Total Memory', 0
s_su_core: db 'BIOS Core', 0
s_su_ext2: db 'Extension', 0
s_su_hdc: db 'Hard Disk C:', 0
s_su_hdd: db 'Hard Disk D:', 0
s_su_boot: db 'Boot Sequence', 0
s_su_num: db 'Boot NumLock', 0
s_su_vid: db 'Video Display', 0
s_phys:   db 0xC3, ' Physical', 0
s_dosg:   db 0xC0, ' DOS', 0
s_present: db 'Present', 0
s_chipshort: db 'Headland G2', 0
s_core:   db 'Award 3.03', 0
s_extver: db 'Auva ext ', VERSION_STR, 0
s_sumfoot: db 'Large disks up to 8.4 GB (ECHS)', 0
s_diag:   db '38h-3Bh ', 0
v_diag:   dw t_dg1, t_dg2, t_dg3, t_dg3
t_dg1:    db 'OK', 0
t_dg2:    db 'RR', 0
t_dg3:    db 'BAD', 0
s_off:    db 'Off', 0
s_on:     db 'On', 0
s_brk_auto: db 0

v_floppy: dw f_none, f_360, f_12, f_720, f_144
f_none:   db 'Not Installed', 0
f_360:    db '360 KB, 5', 0xAC, '"', 0
f_12:     db '1.2 MB, 5', 0xAC, '"', 0
f_720:    db '720 KB, 3', 0xAB, '"', 0
f_144:    db '1.44 MB, 3', 0xAB, '"', 0
v_video:  dw vd_ega, vd_c40, vd_c80, vd_mono
vd_ega:   db 'VGA/PGA/EGA', 0
vd_c40:   db 'CGA 40', 0
vd_c80:   db 'CGA 80', 0
vd_mono:  db 'Monochrome', 0
v_boot:   dw t_ac, t_ca, t_c, t_a
t_ac:     db 'A:, C:', 0
t_ca:     db 'C:, A:', 0
t_c:      db 'C: Only', 0
t_a:      db 'A: Only', 0
v_disen:  dw t_dis, t_ena
v_endis:  dw t_ena, t_dis
t_dis:    db 'Disabled', 0
t_ena:    db 'Enabled', 0
v_offon:  dw t_off2, t_on2
t_off2:   db 'Off', 0
t_on2:    db 'On', 0
v_fullq:  dw t_full, t_quick
t_full:   db 'Full', 0
t_quick:  db 'Quick', 0
v_post:   dw t_summ, t_text
t_summ:   db 'Summary', 0
t_text:   db 'Text', 0
v_delay:  dw t_250, t_500, t_750, t_1000
t_250:    db '250', 0
t_500:    db '500', 0
t_750:    db '750', 0
t_1000:   db '1000', 0
v_rate:   dw t_109, t_6, t_8, t_10, t_12, t_15, t_20, t_24, t_30
t_109:    db '10.9', 0
t_6:      db '6', 0
t_8:      db '8', 0
t_10:     db '10', 0
t_12:     db '12', 0
t_15:     db '15', 0
t_20:     db '20', 0
t_24:     db '24', 0
t_30:     db '30', 0
v_halt:   dw hl_all, hl_none, hl_nokb, hl_nodk, hl_nokd
m_halt:   db 0, 1, 2, 4, 6
hl_all:   db 'All', 0
hl_none:  db 'None', 0
hl_nokb:  db 'No Kbd', 0
hl_nodk:  db 'No Disk', 0
hl_nokd:  db 'No K/D', 0
