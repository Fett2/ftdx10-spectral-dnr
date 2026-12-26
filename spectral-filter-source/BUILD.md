# Building the spectral filter image (DSP)

Part of the FTDX10 Spectral DNR project.
Copyright (C) 2026 the FTDX10 Spectral DNR project contributors.
SPDX-License-Identifier: GPL-3.0-or-later

This is the build of the filter image that the browser patcher carries.
All the sources are in this folder: `nr2_dsp.c` (the filter core),
`nr2_dsp.h`, `nr2_gate.c` (places `nr2_ctl` and the `.gate` section),
`nr2_gamma_2db.h` (the precomputed table), `nr2_disp.asm` (the DNR
dispatcher), `nr2_anchor.c` (the link anchor) and `dsp_link.cmd` (the
linker configuration). These are the sources the released V01-52 image
was built from.

You need the TI TMS320C6x codegen tools (`cl6x`, `asm6x`, `lnk6x`,
`dis6x`) and `rts6740.lib` - TI's runtime library. It is not included
here and is under TI's own licence, not the GPL. The released image was
built with codegen tools **version 7.3.4**; other versions may produce
different code.

## The quick way: `build_image.py`

`build_image.py` (this folder) runs steps 1-6 end to end, including the
pair-compilation gate, the two link passes, every assertion in steps
4-6, the container repack, and the acceptance check against the release
SHA-256 pinned in the script:

```
python3 build_image.py --input FTDX10_IFDSP_V0120.SFL \
    --toolchain <dir with cl6x ...> --work <scratch dir> --out rebuilt.SFL
```

`--src` (the sources) defaults to the script's own folder and `--link`
to `dsp_link.cmd` in it, so the command above is the whole thing. It
checks the input file's SHA-256 against the 202402
`FTDX10_IFDSP_V0120.SFL` before building anything, retries whole builds
(because of the codegen nondeterminism in step 1, `--attempts`, default
10), prints the section sizes and the dispatcher address of every
attempt, and prints the byte counts the linker placed out of
`rts6740.lib`. It exits 0 only when a build reproduces the pinned
release SHA-256; if no attempt matches it says so and exits non-zero.
Steps 1-6 below describe exactly what it does; the script re-implements
the container format on purpose so it runs standalone (the same format
the patcher's `../docs/sfl.js` implements).

## 1. Compile the C sources

For each of `nr2_dsp.c`, `nr2_gate.c`, `nr2_anchor.c`:

```
cl6x -mv6740 --mem_model:data=far --mem_model:const=far \
     --fp_mode=strict -O3 -I <the folder holding the sources> -c <src>
```

The sources include only headers from their own folder (`nr2_dsp.h`,
`nr2_gamma_2db.h`) plus the toolchain's own `<stdint.h>` (and friends);
one `-I` over the source folder is all that is needed - nothing outside
this folder is required to compile.

`--fp_mode=strict` matters: relaxed mode would compile in TI's
approximations and change filter behaviour.

`cl6x -O3` on this toolchain is not deterministic run to run: the same
command can pick between a small family of equivalent codegens (e.g.
`nr2_dsp` .text 0x47C0 vs 0x47E0). The build therefore compiles each
source as a PAIR - the shipped object (no `-k`) and an audit object plus
its compiler-intermediate `.asm` (`-k`) - and retries until the two full
`dis6x -v6740` listings (code bytes, relocations, symbols) are identical.
A mismatched pair is never shipped.

Two build gates run on the objects before linking: `dis6x` output must
contain no `B14` reference (the image must never change the data page
register), and section names must match the linker configuration
exactly.

## 2. Assemble the dispatcher

```
asm6x -mv6740 nr2_disp.asm -o nr2_disp.obj
```

`nr2_disp.asm` starts with placeholder immediates (`GATE_ADDR`,
`CTL_ADDR`); step 4 rewrites them and re-assembles.

## 3. Linker configuration

Write `dsp_link.cmd` as in this folder: all output sections are placed
into one RAM window (`MLRAM`, origin 0x11832B00, ending below the
reserved canary at 0x1183FFC0), in the order `.text .gate .const
.switch .args .pinit .far .stack .cinit`, with location-counter symbols
bounding the `.const` and `.far` windows.

## 4. Link twice

```
lnk6x -c -e _main -m mapA.txt -o nr2A.out \
      nr2_disp.obj nr2_gate.obj nr2_dsp.obj nr2_anchor.obj \
      -stack 0x400 -l rts6740.lib dsp_link.cmd
```

`-e _main` (the anchor's `main`) keeps the ROM-model crt0 chain out of
the image. Read from `mapA.txt`: the `.gate` run address and the symbols
`_nr2_disp`, `_nr2_ctl`; rewrite the two `.equ` lines in `nr2_disp.asm`
with them, re-assemble, and link again to `mapB.txt` / `nr2B.out`. Assert
that all section addresses/sizes and all three symbols are identical
between the two passes (if they moved, the immediates changed sizes and
the build must restart).

## 5. Extract the image

From `nr2B.out` take the COFF program headers (they are ground truth;
they must agree with the map exactly) for the sections
`.text .gate .far .const .cinit`. Sections whose contents are all zero
are still carried as real data bytes. The build additionally evaluates
the linker's window symbols (`___nr2_cst_lo/_hi`, `___nr2_far_lo/_hi`)
and refuses any initialiser record whose destination falls outside the
two windows.

## 6. Insert into the DSP file

The DSP `.SFL` payload (see `../docs/sfl.js` for the container format)
holds a stream of AIS records: each section record is
`[0x58535901][load address][length][data]` and the last record is the
jump-and-close record `[0x58535906][entry]`. The build:

1. appends the five new section records (`.text .gate .far .const
   .cinit`) directly before the jump-and-close record;
2. updates the payload's declared total length and the inner additive
   checksum (first two words of the payload; checksum = sum of the bytes
   after the header, little-endian, over the whole remaining payload);
3. re-obfuscates the payload (period-43 additive key), recomputes the
   CRC-32/ISO-HDLC of (encoded payload || salt) and rewrites the 64-byte
   tag line's size and checksum, keeping the first 0x200 bytes unchanged;
4. redirects the DNR call at load address 0x1180CEA8 to the dispatcher
   and sets the reported DSP version to V01-52.

The exact bytes produced by steps 1-4 are what the patch data in
`../docs/patches.js` stores as inserts (plus copies from the visitor's
own payload where the bytes happen to be identical there); reproducing
the release SHA-256 is the acceptance test.

## What this folder does NOT contain

- The TI compiler, assembler, linker, `dis6x` and `rts6740.lib`: TI's
  proprietary tools. Released image built with codegen tools v7.3.4;
  other versions may produce different bytes.
- The MAIN (menu/button) and DISPLAY (button picture) build scripts:
  not included. The patcher's patch data carries those changes;
  rebuilding the filter needs no toolchain beyond TI's for the DSP file.
- Any Yaesu firmware: you must download
  `FTDX10_Firmware_update_202402.zip` from Yaesu yourself; the patcher
  patches files you own on your own machine.

With TI's codegen tools v7.3.4, the sources in this folder and
`build_image.py` reproduce the released `FTDX10_IFDSP_V0152.SFL` byte
for byte - observed, not assumed: the rebuild's SHA-256 equalled the
release value. Because of the step 1 nondeterminism a whole-build retry
may be needed (default `--attempts 10`); when the SHA-256 matches the
release value, the rebuild is proven identical.
