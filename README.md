# Auva 286 BIOS extension

An extended BIOS for the **Auva Computer / Autocomputer 286** mainboard (Headland/G2 GC101/GC102 chipset, 80286 at
6/12 MHz). It keeps the original **Award 286 Modular BIOS 3.03 (10/20/87)** and adds an extension in the unused half
of the BIOS ROMs, plus small patches to the Award code. Current version: **1.9**.

![POST screen](docs/screenshots/post.png)

## What it adds

**Hard disks**
- Own INT 13h hard-disk code with **IDE auto-detection** (IDENTIFY) for C: and D:, besides the Award drive types and a
  user-defined type 47.
- **Large disks up to 8.4 GB** through geometry translation (ECHS / LBA-assist), with **LBA** addressing for drives
  that support it.
- **Disk Translation: Auto / LBA**. LBA uses the same LBA-assist geometry as newer PCs for every LBA drive, so a CF card
  can be moved between this machine and a newer PC.
- **INT 13h extensions** (EDD 1.1 fixed-disk subset: 41h-44h, 47h, 48h) for FreeDOS and MS-DOS 7.x.
- **IDE block mode** (READ/WRITE MULTIPLE), Disabled / Auto, with a fallback to single sectors.
- A message instead of a hang when boot code needs a 386 (e.g. FAT32/NTFS boot sectors or a newer MBR).

**Boot**
- A one-page **POST summary screen** (processor, measured clock, chipset, coprocessor, display, ports, option ROMs,
  memory bar, floppies, disks) in the style of MR BIOS.
- **DEL** opens the setup (replaces Ctrl+Alt+Esc); **F11** opens a **boot menu** (floppy A:/B:, hard disk C:-F:).
- **Boot sequence** A:,C: / C:,A: / C: only / A: only, and **Swap Floppy Drives**.
- Faster booting: **quick memory tests** (base and above 1 MB), **floppy seek at boot** off, **Boot Up Beeps**
  (Enabled / Start / End / Disabled), hidden option-ROM messages.
- **Keyboard**: typematic rate and delay, **Num Lock** at boot, **Keyboard Not Installed** (no keyboard error).
- **Memory parity check** on/off, **CPU Speed At Boot** (Award's speed select).
- Fixes: the RTC is kept in BCD/24 h mode; a short DEL/F11 window after a warm boot.

**Setup**
- Full-screen menu setup with the pages **Summary, Standard, Advanced, Tools, Exit**: date/time with a calendar,
  drives, display, keyboard, all options above, load defaults, auto-detect hard disks, save/exit. Writes to CMOS are
  verified.

**DOS tools** (`tools/`)
- `PROBE.COM` -- dumps the I/O ports and CMOS of a 286 board (looks for chipset registers).
- `MEMWS.COM` -- measures memory wait states (clocks per word).
- `HDSPEED.COM` -- shows LBA/CHS addressing, block mode, geometry and INT 13h extensions, and measures the read speed.

| | |
|---|---|
| ![Summary](docs/screenshots/setup_summary.png) | ![Standard](docs/screenshots/setup_standard.png) |
| ![Advanced](docs/screenshots/setup_advanced.png) | ![Boot menu](docs/screenshots/bootmenu.png) |

The screenshots come from the emulator (`emu/`); its "clock" values are meaningless.

## Files

| Path | Contents |
|---|---|
| `binary/` | Ready-to-burn images of version 1.9 (27C512) and the 64 KB CPU image |
| `original/` | Dumps of the original Award BIOS (see [original/README.md](original/README.md)) |
| `src/` | Sources (NASM) and `build.py` |
| `tools/` | The DOS tools, sources and .COM files |
| `emu/` | Unicorn-based emulator, test harness and tests |
| `docs/screenshots/` | Screenshots |

## Building

Requirements: **Python 3** and **NASM** 2.x.

```
python3 src/build.py
```

This reads the two original dumps in `original/`, assembles `src/ext.asm` (the extension) and `src/upper.asm` (the
patches to the Award code), checks the original bytes at every patch site, fixes both Award checksums and writes to
`build/`:

| File | Burn to |
|---|---|
| `AUVA286_BU19_LOW_EVEN_27C512.BIN` | the even (low byte) BIOS socket |
| `AUVA286_BU19_HIGH_ODD_27C512.BIN` | the odd (high byte) BIOS socket |
| `bios_cpu_image.bin` | not for burning: the 64 KB image as the CPU sees it |

The 27C512 images contain the 32 KB chip image twice. For 27C256 / 27256 EPROMs burn the first 32 KB of each file
(only 27C512 has been tested). A build of the unchanged sources is identical to the files in `binary/`
(CPU image MD5 `b52b70ed1b93e70f7ac152a5d5f5bcbf`).

Other dumps: `src/build.py ORIG_LOW.BIN ORIG_HIGH.BIN OUTDIR` (the build only accepts this exact Award 3.03 dump).

The DOS tools: `nasm -f bin -o PROBE.COM probe.asm` (likewise `memws.asm`, `hdspeed.asm`).

## Testing in the emulator

```
pip install unicorn pillow
python3 emu/tests.py              # POST, setup save/reload, INT 13h, block mode, EDD, warm boot, INT 06h
python3 emu/harness.py            # run the POST and print the screen
python3 emu/harness.py shots      # regenerate docs/screenshots
```

The emulator models just enough of a 286 AT board to run the whole POST from the reset vector, with IDE drives,
floppy controller, keyboard controller and RTC.

## How it works

- The original 64 KB image holds a copy of its upper half in the lower half. The extension (`ext.asm`, ~16 KB) replaces
  that copy at F000:0000-7FFF.
- `upper.asm` patches the Award code at fixed addresses (HD init, string/char output, keyboard test, memory test,
  floppy seek, Ctrl+Alt+Del, INT 19h, end of POST) to call into the extension; `build.py` lists the sites.
- Settings are stored in CMOS 38h-3Bh and 3Fh (check byte 3Ah) and the user type 47 in 1Bh-2Ch; CMOS 37h marks a warm
  boot. Award's own CMOS layout is unchanged.
- The hard-disk code takes 1 KB from the top of base memory for its data.

## License

The sources, scripts, tools and documentation are released under the [MIT License](LICENSE), copyright (c) 2026
Yoghoo. The Award BIOS code in `original/` and `binary/` remains the copyright of Award Software / Phoenix
Technologies; the emulator and the screenshot font have their own licenses -- see [THIRD_PARTY.md](THIRD_PARTY.md).

Inspired by [FOXII_286_BIOS_Patch](https://github.com/BitsUndBolts/FOXII_286_BIOS_Patch) (BUBios) by BitsUndBolts.

Use at your own risk; keep the original EPROMs.
