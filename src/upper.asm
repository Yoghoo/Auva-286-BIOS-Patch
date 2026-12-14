; Auva 286 BIOS extension -- Copyright (c) 2026 Yoghoo -- MIT License (see LICENSE)
; upper.asm -- patches to the Award 286 Modular BIOS 3.03 (10/20/87), upper half
; F000:8000-FFFF.  Assembled to a 64 KB image; build.py copies only the
; sections below into the original ROM (and checks the original bytes first).
;
; The extension (ext.asm) lives in the lower half F000:0000-7FFF, which the
; original BIOS does not use (it holds a copy of the upper half).  Every hook
; that needs it checks its signature first, so a board that does not map the
; lower half boots as before (plus one message line).

        cpu     286
        bits    16

%include "common.inc"
[map all upper.map]

; ---------------------------------------------------------------- free space
; F000:DD15-DFFB is free (00h after the RET at DD14). Start at DD20.
section free start=0xDD20 vstart=0xDD20

; ZF=1 if the extension in the lower half is present
ext_ok:
        cmp     word [cs:EXT_SIG], SIG_A
        jne     .r
        cmp     word [cs:EXT_SIG+2], SIG_B
.r:     ret

; AL = CMOS 3Bh (0 if the check byte is wrong)
opt2_get:
        push    cx
        call    opt_core
        mov     al, cl
        pop     cx
        ret

; AX = options (AL = CMOS 38h, AH = 39h), 0 if the check byte is wrong.
; Ports only (works in protected mode too). NMI stays masked (80h).
opt_get:
        push    cx
        call    opt_core
        pop     cx
        ret

; AX = 38h/39h, CL = 3Bh, all 0 if the check byte is wrong (CH lost)
opt_core:
        call    opt_core1
        je      .r
        call    opt_core1               ; a second read before using defaults
        je      .r
        xor     ax, ax
        xor     cl, cl
.r:     ret
opt_core1:
        push    bx
        mov     al, 0x80 | CM_OPT
        call    crd
        mov     bl, al
        mov     al, 0x80 | CM_TYP
        call    crd
        mov     bh, al
        mov     al, 0x80 | CM_OPT2
        call    crd
        mov     cl, al
        mov     al, 0x80 | CM_OPT3
        call    crd
        xor     bl, al                  ; BL = 38h ^ 3Fh for the check
        mov     al, 0x80 | CM_CHK
        call    crd
        xor     al, bl
        xor     al, bh
        xor     al, cl
        cmp     al, CHK_XOR
        pushf
        mov     al, 0x80 | CM_OPT3      ; BL back to 38h
        call    crd
        xor     bl, al
        popf
        mov     ax, bx
        pop     bx
        ret
crd:    out     0x70, al
        IODELAY
        in      al, 0x71
        ret

; 89E9: the hard disk part of POST. With the extension: its own IDE code,
; then on to the option ROM scan (8B6F). Without: Award's code.
up_hd:
        call    ext_ok
        jne     .old
        call    EXT_HD
        jmp     0x8B6F
.old:   push    si
        mov     si, msg_noext
        call    0x8F30                  ; Award: print length-prefixed string
        pop     si
        mov     al, 0x8E                ; the two instructions replaced
        out     0x70, al
        jmp     0x89ED

; 8B7E: after the option ROM scan C800-DFFF
up_romdone:
        call    ext_ok
        jne     .r
        call    EXT_ROMDONE
.r:     in      al, 0x21                ; replaced
        ret

; 8D81: just before INT 19h
up_pre: mov     byte [0x416], 0         ; replaced
        call    ext_ok
        jne     .r
        call    EXT_PRE
.r:     ret

; E6F2 (INT 19h entry)
up_int19:
        call    ext_ok
        jne     .old
        jmp     EXT_INT19
.old:   jmp     0x8D88

; 8F30: Award's string print. The extension may draw its own POST screen.
up_print:
        call    ext_ok
        jne     .old
        call    EXT_PRINT
        jnc     .old
        ret
.old:   push    cx                      ; replaced
        push    bx
        push    ds
        jmp     0x8F33

; A419: Award's character print (memory counts)
up_char:
        call    ext_ok
        jne     .old
        call    EXT_CHAR
        jnc     .old
        ret
.old:   push    ax                      ; replaced
        push    bx
        mov     ah, 0x0E
        jmp     0xA41D

; 8FBD: CR/LF
up_crlf:
        call    ext_ok
        jne     .old
        call    EXT_CRLF
        jnc     .old
        ret
.old:   push    bx                      ; replaced
        mov     al, 0x0D
        jmp     0x8FC0

; 8D5C: the video mode set just before INT 19h would clear the POST screen
up_mode:
        call    ext_ok
        jne     .old
        call    EXT_MODE
        jc      .r
.old:   xor     ah, ah                  ; replaced
        int     0x10
.r:     ret

; A469: floppy drive detection (seeks every drive)
up_fseek:
        call    ext_ok
        jne     .old
        jmp     EXT_FSEEK
.old:   mov     al, 0
        call    0xA98B
        mov     al, 1
        jmp     0xA98B

; C3E3: Ctrl+Alt+Esc opens the setup. With the extension DEL does that.
up_cae:
        call    ext_ok
        je      .no
        cmp     byte [cs:si + 1], 0x1B  ; replaced
        jne     .no
        jmp     0xC3EA
.no:    jmp     0xC408

; DEL (53h) or F11 (57h) during POST: AL remembered at 0:04F0
set_del:
        push    ds
        push    bx
        xor     bx, bx
        mov     ds, bx
        mov     [DELFLAG], al
        pop     bx
        pop     ds
        ret
; ZF = AL is DEL or F11 (make code)
is_key: cmp     al, 0x53
        je      .r
        cmp     al, 0x57
.r:     ret

; 8C82: "press F1" prompt: F1 or DEL
up_f1:  cmp     ah, 0x3B                ; replaced
        je      .f1
        push    ax
        mov     al, ah
        call    is_key
        jne     .nk
        call    set_del
        pop     ax
        jmp     short .f1
.nk:    pop     ax
        jmp     short .key
.f1:    jmp     0x8C87
.key:   jmp     0x8C7E

; 908C: keyboard test, flushing the output buffer: note a DEL
up_kflush:
        in      al, 0x60                ; replaced
        call    is_key
        jne     .n
        call    set_del
.n:     dec     bl                      ; replaced (ZF for the JNE after)
        ret

; 90BB: keyboard test, after the reset: any further byte is a keyboard
; error. A DEL (make or break) is not.
up_kbt: in      al, 0x60                ; replaced
        call    0xC953
        je      .ok
        in      al, 0x60
        and     al, 0x7F
        call    is_key
        jne     .err
        call    set_del
.ok:    jmp     0x9110
.err:   jmp     0x90F9

; 9BF0 (base memory test) and A127 (extended memory test, protected mode):
; the first pattern. Quick: start with the last pass (0000h), so the memory
; is written and checked once instead of three times.
up_q1:  push    dx
        mov     dx, 0xFFAA
        call    opt_get
        test    ah, TYP_QBASE
        jmp     short qpat
up_q2:  push    dx
        mov     dx, 0xFFFF
        call    opt_get
        test    al, OPT_QEXT
qpat:   mov     ax, dx
        jz      .r
        xor     ax, ax
.r:     pop     dx
        ret

; 93B1: CMOS battery test waits up to 1 s for the RTC's update flag.
; Quick base memory test: skip the wait, keep the range check.
; POST steps 06-16h run without RAM (SS = CS): no CALL or PUSH here.
up_bat:
        mov     al, 0x80 | CM_OPT
        out     0x70, al
        IODELAY
        in      al, 0x71
        mov     bl, al
        mov     al, 0x80 | CM_TYP
        out     0x70, al
        IODELAY
        in      al, 0x71
        mov     bh, al
        xor     bl, al
        mov     al, 0x80 | CM_OPT2
        out     0x70, al
        IODELAY
        in      al, 0x71
        xor     bl, al
        mov     al, 0x80 | CM_OPT3
        out     0x70, al
        IODELAY
        in      al, 0x71
        xor     bl, al
        mov     al, 0x80 | CM_CHK
        out     0x70, al
        IODELAY
        in      al, 0x71
        xor     al, bl
        cmp     al, CHK_XOR
        jne     .wait
        test    bh, TYP_QBASE
        jnz     .skip
.wait:  mov     al, 0x8A                ; replaced
        out     0x70, al
        jmp     0x93B5
.skip:  jmp     0x93EC

; 90F9: the keyboard error: not with "Keyboard: Not Installed"
up_kbderr:
        call    opt2_get
        test    al, OPT2_NOKBD
        jz      .e
        jmp     0x9110
.e:     mov     si, 0xF14F              ; replaced
        mov     al, 0xBE
        jmp     0x90FE

; 8C8A: the short beep at the end of a POST without errors
up_beep:
        call    opt2_get
        test    al, OPT2_NOBEEP
        jnz     .r
        mov     dx, 1                   ; replaced
        call    0x8F4C
.r:     xor     dx, dx
        ret

; 985F: the beep at the start of POST (before the copyright lines)
up_beep0:
        call    opt2_get
        test    al, OPT2_NOBEEP0
        jnz     .r
        in      al, 0x61                ; replaced: speaker on, wait, off
        or      al, 3
        out     0x61, al
        mov     al, 3
        xor     cx, cx
.w:     loop    .w
        dec     al
        jnz     .w
        in      al, 0x61
        xor     al, 3
        out     0x61, al
.r:     ret

; C600: Ctrl+Alt+Del (DS = 40h). Also a mark for ext_pre: a warm start
; has no memory test, so POST gets a second for DEL / F11.
up_cad: mov     word [0x72], 0x1234     ; replaced
        mov     al, 0x80 | CM_WARM
        out     0x70, al
        IODELAY
        mov     al, WARM_MAGIC
        out     0x71, al
        jmp     0x80C0

msg_noext:
        db      .e - $ - 1
        db      13, 10, 'BIOS extension (F000:0000) not found', 13, 10
.e:

; ---------------------------------------------------------------- patch sites
section p_hd start=0x89E9 vstart=0x89E9
        jmp     up_hd
        nop

section p_rom start=0x8B7E vstart=0x8B7E
        call    up_romdone
        nop

section p_f1 start=0x8C82 vstart=0x8C82
        jmp     up_f1
        nop
        nop

section p_beep start=0x8C8A vstart=0x8C8A
        call    up_beep
        times 3 nop

section p_beep0 start=0x985F vstart=0x985F
        call    up_beep0
        jmp     0x988D

section p_mode start=0x8D5C vstart=0x8D5C
        call    up_mode
        nop

section p_pre start=0x8D81 vstart=0x8D81
        call    up_pre
        nop
        nop

section p_print start=0x8F30 vstart=0x8F30
        jmp     up_print

section p_crlf start=0x8FBD vstart=0x8FBD
        jmp     up_crlf

section p_kfl start=0x908C vstart=0x908C
        call    up_kflush
        nop

section p_kbt start=0x90BB vstart=0x90BB
        jmp     up_kbt
        times 6 nop

section p_kbe start=0x90F9 vstart=0x90F9
        jmp     up_kbderr
        nop
        nop

section p_bat start=0x93B1 vstart=0x93B1
        jmp     up_bat
        nop

section p_q1 start=0x9BF0 vstart=0x9BF0
        call    up_q1

section p_q2 start=0xA127 vstart=0xA127
        call    up_q2

section p_char start=0xA419 vstart=0xA419
        jmp     up_char

section p_fseek start=0xA469 vstart=0xA469
        call    up_fseek
        times 7 nop

section p_cae start=0xC3E3 vstart=0xC3E3
        jmp     up_cae
        times 4 nop

section p_cad start=0xC600 vstart=0xC600
        jmp     up_cad
        times 6 nop

section p_i19 start=0xE6F2 vstart=0xE6F2
        jmp     up_int19
