; Auva 286 BIOS extension -- Copyright (c) 2026 Yoghoo -- MIT License (see LICENSE)
; MEMWS.COM -- measures the memory wait states of a 286.
; 1. MHz: a loop of AAM instructions (16 clocks each on a 286, CPU only)
; 2. REP MOVSW 32 KB RAM -> RAM: 2 bus cycles per word.
;    0 wait states = 4 clocks per word, 1 wait state = 6 (plus a little refresh)
; 3. for comparison REP MOVSW from the BIOS ROM (F000:8000)
; Every measurement runs for 18 timer ticks (about 1 second).

        cpu     286
        bits    16
        org     0x100

N_AAM   equ     100

start:  cld
        mov     dx, s_head
        call    puts
        ; buffers: two 64K segments after the program
        mov     ax, cs
        add     ax, 0x1000
        mov     [srcseg], ax
        add     ax, 0x1000
        mov     [dstseg], ax

        mov     bx, r_aam
        call    measure
        mov     [c_aam], ax
        mov     bx, r_ram
        call    measure
        mov     [c_ram], ax
        mov     bx, r_rom
        call    measure
        mov     [c_rom], ax

        ; MHz*100 = c_aam * 1618 / 10000
        mov     ax, [c_aam]
        mov     cx, 1618
        mul     cx
        mov     cx, 10000
        div     cx
        push    ax
        mov     dx, s_mhz
        call    puts
        pop     ax
        call    dec2
        mov     dx, s_mhzu
        call    puts

        mov     dx, s_ram
        call    puts
        mov     ax, [c_ram]
        call    result
        mov     [cpw], ax
        mov     dx, s_rom
        call    puts
        mov     ax, [c_rom]
        call    result

        ; verdict from the RAM clocks per word (x100)
        mov     ax, [cpw]
        mov     dx, s_ws0
        cmp     ax, 520
        jb      .v
        mov     dx, s_ws1
        cmp     ax, 720
        jb      .v
        mov     dx, s_ws2
.v:     call    puts
        mov     ax, 0x4C00
        int     0x21

; AX = count for 16384-word copies -> prints "nnnn KB/s, c.cc clocks/word"
; returns AX = clocks/word * 100
result: push    ax
        ; KB/s = count * 3237 / 100
        mov     cx, 3237
        mul     cx
        mov     cx, 100
        div     cx
        call    dec16
        mov     dx, s_kbs
        call    puts
        pop     cx
        ; clocks/word*100 = c_aam*625 / (count*64)
        shl     cx, 6
        mov     ax, [c_aam]
        mov     bx, 625
        mul     bx
        div     cx
        push    ax
        call    dec2
        mov     dx, s_cpw
        call    puts
        pop     ax
        ret

; run routine BX as often as possible for 18 ticks; AX = number of runs
measure:
        push    es
        xor     ax, ax
        mov     es, ax
        mov     ax, [es:0x46C]
.w:     cmp     ax, [es:0x46C]          ; wait for the next tick
        je      .w
        mov     si, [es:0x46C]
        add     si, 18
        xor     di, di                  ; count
.l:     push    si
        push    di
        push    es
        call    bx
        pop     es
        pop     di
        pop     si
        inc     di
        mov     ax, [es:0x46C]
        sub     ax, si
        js      .l                      ; until tick >= start + 18
        mov     ax, di
        pop     es
        ret

r_aam:  times N_AAM aam
        ret
r_ram:  push    ds
        mov     ax, [srcseg]
        mov     es, ax
        mov     ax, [dstseg]
        mov     ds, ax
        xor     si, si
        xor     di, di
        mov     cx, 16384
        rep     movsw
        pop     ds
        ret
r_rom:  push    ds
        mov     ax, [dstseg]
        mov     es, ax
        mov     ax, 0xF000
        mov     ds, ax
        mov     si, 0x8000
        xor     di, di
        mov     cx, 16384
        rep     movsw
        pop     ds
        ret

; ------------------------------------------------- output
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
; AX/100 with two decimals
dec2:   push    ax
        xor     dx, dx
        mov     cx, 100
        div     cx
        call    dec16
        mov     al, '.'
        call    putc
        mov     ax, dx
        mov     cl, 10
        div     cl
        add     ax, 0x3030
        call    putc
        mov     al, ah
        call    putc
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

s_head: db      'MEMWS 1.0 - memory wait states of a 286 (about 3 seconds)', 13, 10, '$'
s_mhz:  db      13, 10, 'CPU clock      : $'
s_mhzu: db      ' MHz', 13, 10, '$'
s_ram:  db      'RAM -> RAM copy: $'
s_rom:  db      'ROM -> RAM copy: $'
s_kbs:  db      ' KB/s, $'
s_cpw:  db      ' clocks/word', 13, 10, '$'
s_ws0:  db      13, 10, 'RAM: 0 wait states (about 4 clocks/word)', 13, 10, '$'
s_ws1:  db      13, 10, 'RAM: 1 wait state (about 6 clocks/word)', 13, 10, '$'
s_ws2:  db      13, 10, 'RAM: 2 or more wait states', 13, 10, '$'

srcseg: dw      0
dstseg: dw      0
c_aam:  dw      0
c_ram:  dw      0
c_rom:  dw      0
cpw:    dw      0
