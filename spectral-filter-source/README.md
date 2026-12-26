# Spectral filter source code

This is the source code of the **SPECTRAL** noise reduction filter in DSP **V01-52**, the DSP file in versions 1 and 2 of this project (`FTDX10_IFDSP_V0152.SFL`).

**There is no Yaesu code here.** The files do hold a few memory addresses in Yaesu's DSP firmware, because the filter has to be connected to it. To build the finished DSP file you also need Yaesu's own `FTDX10_IFDSP_V0120.SFL` and TI's compiler. If you only want the file, use the [browser patcher](https://fett2.github.io/ftdx10-spectral-dnr/).

| File | What it is |
|---|---|
| `nr2_dsp.c`, `nr2_dsp.h` | The noise reduction filter |
| `nr2_gamma_2db.h` | The gain tables it uses |
| `nr2_gate.c` | Applies the filter to each block of audio: strength for DNR levels 1 to 15, mixing with the original signal, and the clip guard |
| `nr2_disp.asm` | The small routine that switches between this filter and Yaesu's DNR |
| `nr2_anchor.c`, `dsp_link.cmd` | Link files that place the filter in memory |
| `build_image.py`, `BUILD.md` | The build script, and what each step does |
| `LICENSE` | GNU General Public License, version 3 |

The names use "NR2" because that is what SDR software calls this family of filter.

## How it works

The filter runs on 12 kHz audio, using a 128-point FFT every 64 samples:

1. Split the audio into frequency bands.
2. Estimate the noise in each band, and how likely the band is to contain speech.
3. Work out a gain for each band and smooth it over time and between neighbouring bands.
4. Apply the gains and turn the bands back into audio.

`nr2_gate.c` then mixes the result with the original audio. DNR level 1 mixes in 40% of the filtered signal and level 15 mixes in 100%.

## Building

`nr2_dsp.c` is plain C and also compiles on a PC, so you can try the filter on recordings:

```
gcc -std=c99 -O2 -c nr2_dsp.c
```

Call `nr2d_init(&state, 128, 12000)` once, then `nr2d_process()` for each block. Input and output are floats in the 16-bit range, so multiply audio at +/-1.0 by 32768 first and divide afterwards.

For the radio, the files were compiled with TI's C6000 compiler, version 7.3.4:

```
cl6x -mv6740 --mem_model:data=far --mem_model:const=far --fp_mode=strict -O3
```

To rebuild the whole DSP file, run this in this folder. [BUILD.md](BUILD.md) explains each step:

```
python3 build_image.py --input FTDX10_IFDSP_V0120.SFL --toolchain <folder with cl6x> --work <scratch folder> --out rebuilt.SFL
```

The script accepts only that exact Yaesu file, and succeeds only if the result is identical to the released V01-52. TI's compiler doesn't always give the same output, so it may need more than one attempt.

## What is not included

- Yaesu's firmware.
- TI's compiler and its runtime library (`rts6740.lib`), which are under TI's own licence, not the GPL.
- The changes to the MAIN and DISPLAY firmware. They are not part of the filter. The browser patcher's data in [`docs`](../docs) carries them.

The code is the same as in the released build. Only comments were changed for publication: licence notices were completed, and working notes and descriptions of Yaesu's firmware were removed.

## Credits and licence

- **WDSP** (`emnr.c`), copyright 2015, 2025 Warren Pratt, NR0V: https://github.com/TAPR/OpenHPSDR-wdsp
- **AetherSDR** (`SpectralNR`), copyright 2024-2026 AetherSDR Contributors, adapted from WDSP
- The desktop version of the same engine is in [ssb-noise-filter](https://github.com/Fett2/ssb-noise-filter)

These files are free software under the **GNU General Public License, version 3 or later**. See [LICENSE](LICENSE). There is no warranty.
