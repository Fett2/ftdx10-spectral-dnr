/*  nr2_dsp.h - single-precision spectral noise reduction core.
 *
 *  Fixed memory, no allocation. A port of the AetherSDR SpectralNR engine
 *  with these parts kept:
 *    - MMSE noise tracker
 *    - decision-directed a-priori SNR and Gamma gain, on a 2 dB table
 *    - artifact-elimination gain filter
 *    - asymmetric gain smoothing
 *    - non-stationary noise estimator and receiver-AGC common-mode detector
 *    - 1 second start-up ramp
 *    - sqrt-Hann analysis and synthesis windows with overlap-add
 *  Left out: OSMS noise tracker, comfort-noise stage, stereo, FFTW.
 *
 *  Used at 12 kHz with a 128-point FFT and a hop of 64 samples.
 *  Input and output are floats scaled to the 16-bit range (x 32768).
 *
 *  Portions derived from WDSP (emnr.c):
 *    Copyright (C) 2015, 2025 Warren Pratt, NR0V
 *    https://github.com/TAPR/OpenHPSDR-wdsp
 *  and from the AetherSDR adaptation of it (SpectralNR.h, SpectralNR.cpp):
 *    Copyright (C) 2024-2026 AetherSDR Contributors
 *  Modified in December 2026 for the FTDX10 Spectral DNR project.
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef NR2_DSP_H
#define NR2_DSP_H

#ifdef __cplusplus
extern "C" {
#endif

#define NR2D_MAX_N 128                    /* frame (FFT) size   */
#define NR2D_MAX_M (NR2D_MAX_N / 2 + 1)   /* bins               */
#define NR2D_RING  (2 * NR2D_MAX_N)       /* in/out ring length */

typedef struct {
    /* configuration (set before/while running, like the engine setters) */
    float gs;          /* gain smooth (open), app default 0.95  */
    float gmax;        /* gain ceiling, app default 1.0         */
    float gfloor;      /* gain floor, app default 0.0           */
    float q;           /* P(speech present), default 0.2        */
    int   ae;          /* artifact-elimination filter, default 1 */

    /* derived per-geometry constants (init) */
    int   N, H, M, fs;
    float aPow, aPbar, gainAlpha, decSmooth;
    int   rampFrames;
    int   aeMaxR;      /* AE radius cap, precomputed (no per-frame div) */

    /* twiddle + window tables (init) */
    float win[NR2D_MAX_N];
    float twRe[NR2D_MAX_N / 2];           /* e^{-2 pi i k / N}   */
    float twIm[NR2D_MAX_N / 2];
    unsigned char brev[NR2D_MAX_N];       /* bit-reversal index  */

    /* streaming state */
    int   inW, inR, acc, outW, outR;
    float inRing[NR2D_RING], outRing[NR2D_RING], frame[NR2D_MAX_N];
    float re[NR2D_MAX_N], im[NR2D_MAX_N];
    float lamY[NR2D_MAX_M], noise[NR2D_MAX_M], pbar[NR2D_MAX_M];
    float mmse[NR2D_MAX_M];             /* MMSE recursion state; noise[] is
                                         * the engine's selected m_noisePsd
                                         * (fusion + CM overlay), re-derived
                                         * every frame from mmse[] */
    float prevMask[NR2D_MAX_M], prevGamma[NR2D_MAX_M];
    float mask[NR2D_MAX_M], smask[NR2D_MAX_M];
    float pre[NR2D_MAX_M + 1], aem[NR2D_MAX_M];
    int   frameCount;
    float wet;

    /* ---- stage 2: NSTAT estimator + receiver-AGC common mode.
     * Mirrors engine members, in order: m_nstatPower/PowerMin/
     * SpeechProbability/TonalProbability/TonalIndicator/NoisePsd,
     * m_commonWantedProtected, m_commonReferencePsd, m_commonNoiseLike,
     * m_residualReferencePsd/GainRatio/Valid, the scalars and the flags. */
    float nsPow[NR2D_MAX_M], nsMin[NR2D_MAX_M], nsPbar[NR2D_MAX_M];
    float nsNoise[NR2D_MAX_M], nsTonP[NR2D_MAX_M];
    unsigned char nsTon[NR2D_MAX_M];
    unsigned char cmProt[NR2D_MAX_M], cmNoise[NR2D_MAX_M];
    float cmRef[NR2D_MAX_M];
    float rsPsd[NR2D_MAX_M], rsGain[NR2D_MAX_M];
    unsigned char rsValid[NR2D_MAX_M];
    float nsEta, nsGamma, nsBeta, nsAplD, nsAplP, nsTonA, nsTonR;
    float cmRefA, cmScaleA, rsA;
    float cmLvl, cmSLog, cmApplied, cmReturn, cmDetected;
    int   nsLowBin, nsMidBin;
    int   cmFirst, cmLast, cmRadius;
    int   cmRefInit, cmLvlInit, cmReacq, cmSilence;
    int   gate;        /* step gate: bit0 applyCM, bit1 residual
                        * caps, bit2 NSTAT fusion. 7 = shipped config;
                        * the PC harnesses use the other values. */
} Nr2Dsp;

/* N must be a power of two, 64..NR2D_MAX_D; overlap is fixed at 2.
 * Returns 0 on success, -1 on bad geometry. */
int  nr2d_init(Nr2Dsp *s, int N, int fs);

/* Transient reset: rings/positions/estimator seeds like the engine's
 * resetTransient()+resetNoiseEstimate() pair (call across TX/RX). */
void nr2d_reset(Nr2Dsp *s);

/* One audio callback.  n may be any size; calls with n <= hop are
 * frame-identical to calls at hop.  Input/output in int16-scaled
 * floats (K = 32768 convention). */
void nr2d_process(Nr2Dsp *s, const float *in, float *out, int n);

#ifdef __cplusplus
}
#endif
#endif /* NR2_DSP_H */
