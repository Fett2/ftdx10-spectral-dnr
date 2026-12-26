/* nr2_anchor.c - link anchor for the spectral filter image.
 *
 * Part of the FTDX10 Spectral DNR project.
 * Copyright (C) 2026 the FTDX10 Spectral DNR project contributors.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Two jobs, both load-bearing for the build:
 *
 * 1) ENTRY. The build links with -e _main. Making main the entry point
 *    means the toolchain's ROM-model crt0 chain (boot.obj / args_main /
 *    exit / _lock / autoinit / cpy_tbl) is never pulled in. That chain
 *    matters because _c_int00 initialises the data page register
 *    (B14 / DP), which this image must never change. With this entry
 *    the linked image contains no B14 reference at all, which the build
 *    asserts.
 *
 * 2) CODE SURVIVAL. The linker silently drops code sections nothing
 *    references. main reads a constant pointer block to every entry
 *    point; the block is placed (it is reachable from the entry), its
 *    relocations force the defining sections to place, and the build
 *    script additionally re-asserts section sizes from the map and the
 *    COFF headers.
 *
 * NOTHING here ever executes: the only path into our image is the
 * patched call into nr2_disp. The entry stub and the pointer block are
 * inert image bytes.
 */

extern void nr2_gate(float *, int, int);
extern int  nr2d_init(void *, int, float);
extern int  nr2d_process(void *, const float *, float *, int);
extern void nr2_disp(void);        /* asm entry; referenced as data only */

/* volatile-qualified array of function pointers: survives -O3, lands in
 * the loaded .const record as real bytes. */
volatile void *const nr2_keep[4] = {
    (void *)nr2_gate, (void *)nr2d_init, (void *)nr2d_process, (void *)nr2_disp
};

int main(void)
{
    return nr2_keep[0] != 0;
}
