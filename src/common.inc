; Auva 286 BIOS extension -- Copyright (c) 2026 Yoghoo -- MIT License (see LICENSE)
; common.inc -- shared between upper.asm (Award ROM patches) and ext.asm

%define VERSION_STR '1.9'

; the extension's header at F000:0000
EXT_SIG         equ     0x0000
SIG_A           equ     0x5542          ; 'BU'
SIG_B           equ     0xAABD          ; ~SIG_A
EXT_HD          equ     0x0010          ; near entry points (JMP NEAR each)
EXT_INT19       equ     0x0013
EXT_PRINT       equ     0x0016          ; Award string print (SI)  -> CF = done
EXT_CHAR        equ     0x0019          ; Award character print    -> CF = done
EXT_CRLF        equ     0x001C          ; Award CR/LF              -> CF = done
EXT_MODE        equ     0x001F          ; video mode set at the end of POST -> CF = skip
EXT_FSEEK       equ     0x0022          ; floppy drive detection (in A433)
EXT_PRE         equ     0x0025          ; end of POST, before INT 19h
EXT_ROMDONE     equ     0x0028          ; after the option ROM scan C800-DFFF

; CMOS bytes of the extension (not used by this BIOS)
CM_OPT          equ     0x38
CM_TYP          equ     0x39
CM_CHK          equ     0x3A            ; = OPT ^ TYP ^ OPT2 ^ OPT3 ^ CHK_XOR
CM_OPT3         equ     0x3F            ; more options (0 in older versions)
OPT3_LBAXL      equ     0x01
CM_WARM         equ     0x37            ; CMOS 37h = WARM_MAGIC after Ctrl+Alt+Del (Award clears 40:72
                                        ; and base memory before our code runs)
WARM_MAGIC      equ     0x57            ; Disk Translation: LBA (LBA-assist always)
CM_OPT2         equ     0x3B
CHK_XOR         equ     0xA5
CM_USER         equ     0x1B            ; user type 47: 1Bh-23h drive C:, 24h-2Ch drive D:
                                        ; (cyl lo, cyl hi, heads, wpcom lo, hi, ctrl,
                                        ;  landing lo, hi, sectors) -- as AMI

; CM_OPT bits (all 0 = the power-on defaults)
OPT_BOOT        equ     0x03            ; 0 A:,C:  1 C:,A:  2 C: only  3 A: only
OPT_QEXT        equ     0x04            ; above 1 MB memory test: one pass
OPT_NUML        equ     0x08            ; NumLock on at boot
OPT_NOAUTOC     equ     0x10            ; drive C: not auto-detected (setup type)
OPT_NOAUTOD     equ     0x20            ; drive D: not auto-detected (setup type)
OPT_NOSEEK      equ     0x40            ; no floppy drive seek at boot
OPT_NODELMSG    equ     0x80            ; no "Hit <DEL>" message
; CM_TYP
TYP_RATE        equ     0x0F            ; typematic rate index 0-8
TYP_DELAY       equ     0x30            ; typematic delay index XOR 1 (0 = 500 ms)
TYP_QBASE       equ     0x40            ; base memory test: one pass, no RTC wait
TYP_KBPROG      equ     0x80            ; typematic programming enabled
; CM_OPT2
OPT2_TEXT       equ     0x01            ; Award's text POST screen
OPT2_ROMMSG     equ     0x02            ; show what option ROMs print during their start
OPT2_BLOCK      equ     0x04            ; IDE block mode (READ/WRITE MULTIPLE)
OPT2_NOPARITY   equ     0x08            ; memory parity check off
OPT2_SWAPFD     equ     0x10            ; diskette drives A: and B: swapped
OPT2_NOKBD      equ     0x20            ; no keyboard: no keyboard error
OPT2_NOBEEP     equ     0x40            ; no beep at the end of a good POST
OPT2_NOBEEP0    equ     0x80            ; no beep at the start of POST (video ready)

; RAM (0:04F0, the inter-application area; used only before the boot)
DELFLAG         equ     0x04F0          ; 53h: DEL was pressed during POST

; time for the RTC/CMOS chip between index and data (as Award: 3 short jumps)
%macro IODELAY 0
        jmp     short $+2
        jmp     short $+2
        jmp     short $+2
%endmacro
