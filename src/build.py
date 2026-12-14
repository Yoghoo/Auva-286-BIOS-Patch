#!/usr/bin/env python3
"""build.py -- build the Auva 286 BIOS extension into the original Award BIOS.

    python3 src/build.py                                  (defaults below)
    python3 src/build.py ORIG_LOW.BIN ORIG_HIGH.BIN OUTDIR

LOW = the EVEN chip (low bytes), HIGH = the ODD chip (high bytes), 32 KB
each.  Defaults: original/AUVA286_AWARD303_ORIGINAL_LOW_EVEN.BIN,
original/AUVA286_AWARD303_ORIGINAL_HIGH_ODD.BIN and build/.

Needs Python 3 and NASM (2.x) on the PATH.  Writes to OUTDIR:
  AUVA286_BUxx_LOW_EVEN_27C512.BIN    for the even (low byte) socket
  AUVA286_BUxx_HIGH_ODD_27C512.BIN    for the odd (high byte) socket
  bios_cpu_image.bin                  the 64 KB image as the CPU sees it
The 27C512 images hold the 32 KB chip image twice (both halves).

Copyright (c) 2026 Yoghoo -- MIT License, see LICENSE.
"""
import hashlib, os, re, struct, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.dirname(HERE)
if len(sys.argv) >= 4:
    low, high, out = sys.argv[1:4]
else:
    low = os.path.join(TOP, 'original', 'AUVA286_AWARD303_ORIGINAL_LOW_EVEN.BIN')
    high = os.path.join(TOP, 'original', 'AUVA286_AWARD303_ORIGINAL_HIGH_ODD.BIN')
    out = os.path.join(TOP, 'build')
L, H = open(low, 'rb').read(), open(high, 'rb').read()
assert len(L) == len(H) == 0x8000
orig = bytes(b for pair in zip(L, H) for b in pair)
assert orig[0xFFF0:0xFFF5] == bytes.fromhex('ea5be000f0'), 'swapped chips?'
assert b'286 Modular BIOS Version 3.03' in orig, 'not the expected BIOS'
assert orig[:0x8000] == orig[0x8000:], 'lower half is not a copy of the upper half'
MD5_ORIG = hashlib.md5(orig).hexdigest()
assert MD5_ORIG == '29333b2c9e49b20760a965d8db0a4441', 'not the expected original dumps (see original/README.md)'

def nasm(src, *extra):
    subprocess.run(['nasm', '-f', 'bin', '-I', HERE + '/', '-o', src[:-4] + '.bin',
                    '-l', src[:-4] + '.lst', src] + list(extra), check=True, cwd=HERE)
    return open(os.path.join(HERE, src[:-4] + '.bin'), 'rb').read()

ext = nasm('ext.asm')
up = nasm('upper.asm')
# sections of upper.asm from the map file
m = open(os.path.join(HERE, 'upper.map')).read()
secs = []
for line in m.split('Sections (detailed)')[0].splitlines():
    mm = re.match(r'\s*([0-9A-F]+)\s+([0-9A-F]+)\s+([0-9A-F]+)\s+([0-9A-F]{8})\s+progbits\s+(\S+)\s*$', line)
    if mm and int(mm.group(4), 16):
        secs.append((mm.group(5), int(mm.group(2), 16), int(mm.group(4), 16)))
assert secs, 'no sections in map'

# the original bytes at every patch site
EXPECT = {0x89E9: 'b08ee670', 0x8B7E: 'e421eb00', 0x8C82: '80fc3b75f7', 0x8C8A: 'ba0100e8bc02', 0x985F: 'e461eb00eb00', 0xC600: 'c70672003412e9b7ba', 0x8D5C: '32e4cd10', 0x8D81: 'c606160400',
          0x8F30: '51531e', 0x8FBD: '53b00d', 0x908C: 'e460fecb',
          0x90BB: 'e460e89338744eeb35', 0x90F9: 'be4ff1b0be', 0x93B1: 'b08ae670', 0x9BF0: 'b8aaff',
          0xA127: 'b8ffff', 0xA419: '5053b4', 0xA469: 'b000e81d05b001e81805',
          0xC3E3: '2e807c011b751e', 0xE6F2: 'e993a6'}
rom = bytearray(orig)
for name, start, length in secs:
    if name == 'free':
        assert 0xDD15 <= start and start + length <= 0xDFFC, 'free block too large'
        assert set(orig[start:start + length]) == {0}, 'free block not empty'
    else:
        e = bytes.fromhex(EXPECT[start])
        assert orig[start:start + len(e)] == e, 'unexpected bytes at %04X' % start
        assert length <= len(e), (name, length)
    rom[start:start + length] = up[start:start + length]
    print('  %-6s %04X-%04X' % (name, start, start + length - 1))

# lower half: the extension, padded with FFh
assert len(ext) <= 0x8000
rom[0:0x8000] = ext + b'\xff' * (0x8000 - len(ext))
# Two checksums: POST step 09 (9277) byte sum of F000:8000-FFFF = 0, end of
# POST (86B6) word sum of F000:8000-FFEF = 0. Balanced with the words at
# DFFC and DFFE (free).
def wsum(r): return sum(struct.unpack_from('<%dH' % 0x3FF8, r, 0x8000)) & 0xFFFF
def bsum(r): return sum(r[0x8000:0x10000]) & 0xFF
rom[0xDFFC:0xE000] = bytes(4)
struct.pack_into('<H', rom, 0xDFFE, (-wsum(rom)) & 0xFFFF)
# FFFF (after the model byte; outside the word sum) balances the byte sum,
# as in the original
rom[0xFFFF] = 0
rom[0xFFFF] = (-bsum(rom)) & 0xFF
assert wsum(rom) == 0 and bsum(rom) == 0
assert set(orig[0xDFFC:0xE000]) == {0}
# the two copyright strings Award sums (86CB, 86DE) are untouched
for o in (0xE060, 0xE0C0):
    n = rom[o] + 1
    assert sum(rom[o + 1:o + 1 + n]) & 0xFF == 0 and rom[o:o + 1 + n] == orig[o:o + 1 + n]
os.makedirs(out, exist_ok=True)
open(os.path.join(out, 'bios_cpu_image.bin'), 'wb').write(rom)
even, odd = bytes(rom[0::2]), bytes(rom[1::2])
name = 'AUVA286_BU' + re.search(r"VERSION_STR '([\d.]+)'", open(os.path.join(HERE, 'common.inc')).read()).group(1).replace('.', '')
files = {name + '_LOW_EVEN_27C512.BIN': even * 2, name + '_HIGH_ODD_27C512.BIN': odd * 2}
for f, d in files.items():
    open(os.path.join(out, f), 'wb').write(d)
    print('  %-36s %s' % (f, hashlib.md5(d).hexdigest()))
print('ext %d bytes, original MD5 %s, new %s' % (len(ext), MD5_ORIG, hashlib.md5(rom).hexdigest()))
