#!/usr/bin/env python3
"""tests.py -- emulator tests of the Auva 286 BIOS extension.

    python3 emu/tests.py              all tests (several minutes each)
    python3 emu/tests.py post setup   only these

Needs NASM (for the test boot sector and XT.COM) and pip install unicorn.
The emulator runs the real ROM image from the reset vector; see harness.py.

Copyright (c) 2026 Yoghoo -- MIT License (see LICENSE).
"""
import os, subprocess, sys, tempfile, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from harness import *            # noqa: E402,F401

TMP = tempfile.mkdtemp(prefix='auva286_')


def nasm(src):
    out = os.path.join(TMP, os.path.basename(src)[:-4] + '.bin')
    subprocess.run(['nasm', '-f', 'bin', '-o', out, os.path.join(HERE, src)], check=True)
    return open(out, 'rb').read()


def check(cond, what):
    print('   %s  %s' % ('ok  ' if cond else 'FAIL', what))
    return bool(cond)


# ----------------------------------------------------------------- tests
def t_post():
    """POST to INT 19h: summary screen, IDE detection, translation."""
    p = mk()
    r = p.run(max_ms=9000)
    s = p.text()
    return all([check(r == 'int19', 'POST reaches INT 19h'),
                check('Auva 286 extension' in s, 'POST screen with the extension'),
                check('IDE: SanDisk SDCFX-8192' in s, 'C: detected by IDENTIFY'),
                check('DOS 972/255/63' in s, 'C: translated (LBA-assist) above 504 MB'),
                check('IDE: SanDisk SDCFJ-1024' in s, 'D: detected')])


def t_setup():
    """DEL opens the setup; a change is saved and read back after a reboot."""
    p = to_setup()
    ok = check('Award 286 BIOS Setup' in p.text(), 'DEL opens the setup')
    keys(p, tap(0x4D) + tap(0x4D) + tap(0x1C))          # Advanced, open
    keys(p, tap(0x51))                                   # PgDn: Typematic programming
    keys(p, tap(0x44), run_ms=1000)                      # F10
    keys(p, tap(0x15), run_ms=1500)                      # Y
    c = p.cmos
    ok &= check(c[0x39] & 0x80, 'option changed in CMOS 39h')
    ok &= check(c[0x38] ^ c[0x39] ^ c[0x3B] ^ c[0x3F] ^ 0xA5 == c[0x3A], 'check byte 3Ah valid')
    saved = {i: c[i] for i in range(0x0E, 0x40)}
    q = to_setup(extra=saved)
    keys(q, tap(0x4D) + tap(0x4D) + tap(0x1C))
    ok &= check('Typematic Rate Programming : Enabled' in q.text(), 'value kept after a reboot')
    return ok


def t_multisector(opt2):
    """INT 13h: 3 different sectors in one write, 40 sectors in one read."""
    p = mk(extra=options(opt2=opt2), floppies=0x24)
    p.ides[0].maxmult = 16                               # the drive can do 16 sectors per block
    p.ides[0].sectors[0] = nasm('bs3.asm')
    p.stop_at_int19 = False
    p.run(max_ms=9000)
    d = p.ides[0]
    lin = 0x1FFF0
    rd_ok = all(p.mu.mem_read(lin + 512 * i, 1)[0] == (i & 0xFF) for i in range(1, 40) if i not in (4, 5, 6))
    mult = [x for x in d.log if isinstance(x, tuple) and x[0] == 'multiple']
    ok = all([check(word(p, 0x5FE) == 0xBEEF, 'boot sector ran'),
              check([d.sectors[k][0] for k in (4, 5, 6)] == [0x11, 0x22, 0x33], '3 different sectors written'),
              check(rd_ok, '40-sector read returns the right data')])
    if opt2 & 0x04:
        ok &= check(mult and 0xC6 in d.log, 'block mode: SET MULTIPLE and READ/WRITE MULTIPLE used')
    else:
        ok &= check(not mult, 'block mode off: single-sector commands')
    return ok


def t_edd():
    """INT 13h extensions 41h/42h/43h/48h and Disk Translation Auto / LBA."""
    com = nasm('xt.asm')
    res = {}
    for name, opt3 in (('auto', 0), ('lba', 1)):
        p = mk(extra=options(opt3=opt3), drive=(489, 8, 32))
        p.ides[0].sectors[0] = b'\xeb\xfe' + bytes(508) + b'\x55\xaa'
        p.stop_at_int19 = False
        out, done = [], []

        def boot(uc, a, s, u):
            if done:
                return
            done.append(1)
            uc.mem_write(0x20100, com)
            uc.mem_write(0x21 * 4, struct.pack('<HH', 0x0700, 0))
            uc.mem_write(0x700, b'\xcf')
            for r in (UC_X86_REG_DS, UC_X86_REG_ES, UC_X86_REG_SS):
                uc.reg_write(r, 0x2000)
            uc.reg_write(UC_X86_REG_SP, 0xFFFE)
            uc.reg_write(UC_X86_REG_CS, 0x2000)
            uc.reg_write(UC_X86_REG_IP, 0x100)

        def dos(uc, a, s, u):           # INT 21h 02h / 09h / 4Ch
            ah = uc.reg_read(UC_X86_REG_AH)
            if ah == 9:
                x = uc.reg_read(UC_X86_REG_DS) * 16 + uc.reg_read(UC_X86_REG_DX)
                t = b''
                while uc.mem_read(x, 1)[0] != 36:
                    t += bytes(uc.mem_read(x, 1))
                    x += 1
                out.append(t.decode('latin1'))
            elif ah == 2:
                out.append(chr(uc.reg_read(UC_X86_REG_DL)))
            elif ah == 0x4C:
                if '<exit>' not in out:
                    out.append('<exit>')
                uc.emu_stop()
        p.mu.hook_add(UC_HOOK_CODE, boot, begin=0x7C00, end=0x7C00)
        p.mu.hook_add(UC_HOOK_CODE, dos, begin=0x700, end=0x700)
        p.run(max_ms=60000, until=lambda s: '<exit>' in out)
        res[name] = ''.join(out)
    def geo(s):                 # 08h: CX DX -> heads, sectors per track
        cx, dx = (int(v, 16) for v in s.split('08h CX DX: ')[1].split()[:2])
        return (dx >> 8) + 1, cx & 0x3F
    a, l = res['auto'], res['lba']
    return all([check(geo(a) == (8, 32), 'Auto: physical geometry 8 heads / 32 sectors'),
                check(geo(l) == (16, 63), 'LBA: LBA-assist geometry 16 heads / 63 sectors'),
                check('AA55 00010' in l, '41h: extensions present (BX AA55h, CX 1, CF 0)'),
                check(l.count('data same') == 2 and a.count('data same') == 2,
                      '43h write, 42h and 02h read back the same data')])


def t_warmdel():
    """Ctrl+Alt+Del (Ctrl/Alt release lost), then DEL in the extra second."""
    p = mk()
    p.stop_at_int19 = False
    p.run(max_ms=9000)                                   # no boot sector: waits
    p.key_at = [(p.t + 10_000_000 + i * 20_000_000, k) for i, k in enumerate([0x1D, 0x38, 0x53, 0xD3])]
    n = [0]

    def at(uc, a, s, u):
        n[0] += 1
        if n[0] == 1:
            p.key_at = [(p.t + 300_000_000, 0x53), (p.t + 320_000_000, 0xD3)]
    p.mu.hook_add(UC_HOOK_CODE, at, begin=0xF8D81, end=0xF8D81)
    p.run(max_ms=6000, chunk=50)
    return check(n[0] >= 1 and 'Award 286 BIOS Setup' in p.text(), 'warm start, DEL 0.3 s after POST: setup')


def t_int6():
    """Invalid opcode (INT 06h) in boot code: a message instead of a hang."""
    p = mk()
    # PUSHF / CALL FAR [CS:0018h]: enters the INT 06h handler as the CPU would
    p.ides[0].sectors[0] = b'\x90\x9c\x2e\xff\x1e\x18\x00' + bytes(503) + b'\x55\xaa'
    p.stop_at_int19 = False
    p.run(max_ms=9000)
    return check('needs a 386 or newer CPU' in p.text(), 'message shown')


TESTS = {'post': t_post, 'setup': t_setup,
         'multisector': lambda: t_multisector(0x00), 'blockmode': lambda: t_multisector(0x04),
         'edd': t_edd, 'warmdel': t_warmdel, 'int6': t_int6}

if __name__ == '__main__':
    names = sys.argv[1:] or list(TESTS)
    print('ROM:', rom_path())
    failed = []
    for n in names:
        t0 = time.time()
        print('== %s' % n)
        if not TESTS[n]():
            failed.append(n)
        print('   (%.0f s)' % (time.time() - t0))
    print('FAILED: ' + ' '.join(failed) if failed else 'all passed')
    sys.exit(1 if failed else 0)
