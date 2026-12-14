# Original BIOS

Dumps of the two original ROMs of the Auva Computer / Autocomputer 286 board (Headland/G2 GC101/GC102 chipset):
**Award 286 Modular BIOS Version 3.03, 10/20/87**, two 27256 EPROMs (32 KB each).

| File | Chip | MD5 |
|---|---|---|
| `AUVA286_AWARD303_ORIGINAL_LOW_EVEN.BIN` | even / low byte | `f112006e75fd66d2098eaa51e3ce02e4` |
| `AUVA286_AWARD303_ORIGINAL_HIGH_ODD.BIN` | odd / high byte | `03bcfaed943a18b2c139628c0b65f91d` |

Interleaved (even, odd) they form the 64 KB image at F000:0000-FFFF (MD5 `29333b2c9e49b20760a965d8db0a4441`). Its lower
half is an unused copy of the upper half; the extension is placed there.

The Award BIOS code in these files and in `binary/` is copyright Award Software International, Inc. (now Phoenix
Technologies). It is **not** covered by this project's MIT license. The files are provided only to preserve and repair
this board and to build the patched BIOS; `src/build.py` checks that it is given exactly these dumps.
