# Third-party material

## emu/post_emu.py -- FOXII_286_BIOS_Patch (MIT)

The emulator is adapted from `py/post_emu.py` of
[FOXII_286_BIOS_Patch](https://github.com/BitsUndBolts/FOXII_286_BIOS_Patch) by BitsUndBolts, itself adapted from their
SOYO BUBios project. Changes for this board: Award-specific skips (`award_hacks`), keyboard controller input
buffer, PIT channel 2 gate, IDE block-mode commands (C4h/C5h/C6h) and multi-sector string I/O.

```
MIT License

Copyright (c) 2026 BitsUndBolts

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## emu/vgafont.py -- The Ultimate Oldschool PC Font Pack (CC BY-SA 4.0)

The IBM VGA 9x16 glyphs used to render emulator screenshots come from
[The Ultimate Oldschool PC Font Pack](https://int10h.org/oldschool-pc-fonts/) by VileR, licensed under
[CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/) (taken via the FOXII project). The file stays under
that license.

## Award BIOS

See [original/README.md](original/README.md).

## Inspiration

The feature set and the look of the POST screen and setup follow the BUBios patches by BitsUndBolts
(FOXII_286_BIOS_Patch) and MR BIOS. No code from those BIOS patches is used in `src/`.
