#!/usr/bin/env python3
"""harness.py -- run the patched Auva 286 BIOS in the emulator.

    python3 emu/harness.py                 POST to INT 19h, print the screen
    python3 emu/harness.py setup           open the setup (DEL), print it
    python3 emu/harness.py shots           write screenshots to docs/screenshots

The ROM is build/bios_cpu_image.bin (run src/build.py first) or, if that
does not exist, binary/AUVA286_BU*_CPU_IMAGE_64K.BIN.

Needs: pip install unicorn pillow (pillow only for screenshots).

Copyright (c) 2026 Yoghoo -- MIT License (see LICENSE).
"""
import glob, os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.dirname(HERE)
sys.path.insert(0, HERE)
from post_emu import *          # noqa: E402,F401  (Post, make_cmos, award_hacks, unicorn names)


def rom_path():
    p = os.path.join(TOP, 'build', 'bios_cpu_image.bin')
    if os.path.exists(p):
        return p
    found = sorted(glob.glob(os.path.join(TOP, 'binary', 'AUVA286_BU*_CPU_IMAGE_64K.BIN')))
    if not found:
        sys.exit('no ROM image: run python3 src/build.py first')
    return found[-1]


# CMOS option bytes of the extension (see src/common.inc): 38h, 39h, 3Bh, 3Fh
# and the check byte 3Ah = 38h ^ 39h ^ 3Bh ^ 3Fh ^ A5h
def options(opt=0x40, typ=0x00, opt2=0x00, opt3=0x00):
    """opt 40h = no floppy seek at boot (faster in the emulator)."""
    return {0x38: opt, 0x39: typ, 0x3B: opt2, 0x3F: opt3,
            0x3A: opt ^ typ ^ opt2 ^ opt3 ^ 0xA5}


def mk(drive=(15506, 16, 63), slave=(1986, 16, 63), extra=None, floppies=0x40, rom=None,
       model='SanDisk SDCFX-8192', slave_model='SanDisk SDCFJ-1024'):
    """A machine: 640 KB + 3 MB, VGA, IDE master/slave (C, H, S) or None."""
    romb = open(rom or rom_path(), 'rb').read()
    p = Post(romb, drive=drive, drive_model=model, slave=slave, slave_model=slave_model,
             cmos=make_cmos(drive=None, ext_kb=3072, floppies=floppies,
                            extra=options() if extra is None else extra))
    award_hacks(p)
    p.shots = {}
    return p


def shot_at(p, addr, path=None):
    """Screen text (and a PNG if path) the first time linear address addr runs."""
    done = []

    def h(uc, a, s, u):
        if not done:
            done.append(1)
            if path:
                p.png(path)
            p.shots[addr] = p.text()
    p.mu.hook_add(UC_HOOK_CODE, h, begin=addr, end=addr)


def raw(p, t_ms, codes, gap=40):
    """Queue scan codes (make/break) starting at virtual time t_ms."""
    t = int(t_ms * 1e6)
    for c in codes:
        p.key_at.append((t, c))
        t += gap * 1_000_000
    p.key_at.sort()


def tap(sc):
    return [sc, sc | 0x80]


def keys(p, codes, run_ms=1500):
    raw(p, p.t / 1e6 + 30, codes)
    p.run(max_ms=run_ms, chunk=50)


def to_setup(extra=None, **kw):
    """POST with DEL pressed near its end: returns the machine in the setup."""
    p = mk(extra=extra, **kw)
    p.stop_at_int19 = False
    done = []

    def inj(uc, a, sz, ud):
        if not done:
            done.append(1)
            p.key_at = [(p.t, 0x53), (p.t + 5_000_000, 0xD3)]
    p.mu.hook_add(UC_HOOK_CODE, inj, begin=0xF8D7C, end=0xF8D7C)
    p.run(max_ms=3900)
    p.run(max_ms=4000, chunk=50)
    return p


def word(p, a):
    return struct.unpack('<H', p.mu.mem_read(a, 2))[0]


def screenshots():
    out = os.path.join(TOP, 'docs', 'screenshots')
    os.makedirs(out, exist_ok=True)
    p = mk(slave=None, extra=options(opt=0x60))          # D: Not Installed
    shot_at(p, 0xF89E9, os.path.join(out, 'post_detecting.png'))
    shot_at(p, 0xF8D86, os.path.join(out, 'post.png'))
    p.run(max_ms=9000)
    p = to_setup()
    p.png(os.path.join(out, 'setup_summary.png'))
    for name in ('standard', 'advanced', 'tools', 'exit'):
        keys(p, tap(0x4D), run_ms=2000)                  # Right: next tab
        if name in ('standard', 'advanced'):
            keys(p, tap(0x1C), run_ms=1500)              # Enter: open the page
        p.png(os.path.join(out, 'setup_%s.png' % name))
        if name in ('standard', 'advanced'):
            keys(p, tap(0x01), run_ms=1500)              # Esc: back to the tab bar
    # the F11 boot menu
    p = mk()
    p.stop_at_int19 = False
    done = []

    def inj(uc, a, sz, ud):
        if not done:
            done.append(1)
            p.key_at = [(p.t, 0x57), (p.t + 5_000_000, 0xD7)]
    p.mu.hook_add(UC_HOOK_CODE, inj, begin=0xF8D7C, end=0xF8D7C)
    p.run(max_ms=3900)
    p.run(max_ms=3000, chunk=50)
    p.png(os.path.join(out, 'bootmenu.png'))
    print('screenshots in', out)


if __name__ == '__main__':
    what = sys.argv[1] if len(sys.argv) > 1 else 'post'
    if what == 'setup':
        print(to_setup().text())
    elif what == 'shots':
        screenshots()
    else:
        p = mk()
        r = p.run(max_ms=9000)
        print('stop:', r, 'virtual %.2f s' % (p.t / 1e9))
        print(p.text())
