/* dsp_link.cmd - linker configuration for the spectral filter image.
 *
 * Part of the FTDX10 Spectral DNR project.
 * Copyright (C) 2026 the FTDX10 Spectral DNR project contributors.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This is the file the build writes next to the objects before linking
 * (see BUILD.md; the build generates it from these constants). The image
 * is placed in the free MLRAM window, and never above the reserved
 * canary word:
 *
 *   TAIL_BASE = 0x11832B00   first free address after Yaesu's image
 *   CANARY    = 0x1183FFC0   reserved - the image must stay below this
 *
 * The ___nr2_* location-counter symbols bound the two windows the boot
 * initialiser may write (see BUILD.md, step 5): the linker resolves them
 * at the final link, and the build asserts each symbol equals the map
 * run address (hi equals run address + size) and that every cinit record
 * lies inside one of the two windows.
 */
MEMORY {
  MLRAM(RWIX) : origin=0x11832B00, length=0x0000D4C0   /* CANARY - TAIL_BASE */
}
SECTIONS {
  .text   : > MLRAM
  .gate   : > MLRAM
  .const  : { ___nr2_cst_lo = .; *(.const) ___nr2_cst_hi = .; } > MLRAM
  .switch : > MLRAM
  .args   : > MLRAM
  .pinit  : > MLRAM
  .far    : { ___nr2_far_lo = .; *(.far) ___nr2_far_hi = .; } > MLRAM
  .stack  : > MLRAM
  .cinit  : > MLRAM
}
