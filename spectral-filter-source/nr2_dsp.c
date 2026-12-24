/*  nr2_dsp.c - single-precision spectral noise reduction core.
 *  See nr2_dsp.h. Written in C89 for the TI C6000 compiler.
 *  "engine" in the comments means the AetherSDR SpectralNR engine.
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

#include <math.h>
#include <string.h>
#include <float.h>
#include "nr2_dsp.h"
#include "nr2_gamma_2db.h"     /* kNr2Gamma2dB[2][25][25], 2 dB grid */

#define NR2D_GRID   25          /* points per axis at 2 dB step     */
#define NR2D_GMAXDB 40.0f       /* engine GammaMax                  */
#define NR2D_PI     3.14159265358979323846

/* CGT v7.3 C89 RTS has no lround(); positive-argument half-up only. */
static int nr2d_lround(double x) { return (int)(x + 0.5); }

/* engine hopScaledSmoothing(): tau referenced to 8 kHz / hop 128 */
static float hop_scaled(double ref, int H, int fs)
{
    double tau = -128.0 / 8000.0 / log(ref);
    return (float)exp(-(double)H / ((double)fs * tau));
}

/* engine gammaTableLookup() on the 2 dB grid (decTable(full,2,48)):
 * axes are 10*log10(v/0.001) over [0,60] dB, clamped; grid index = dB/2.
 * all axis math is float32 (log10f, reciprocal multiply) —
 * the double log10 + divd this replaces ran twice per bin per frame.
 * Engine reference does this in double; the loss shifts grid weights by
 * <1e-6 and output SNR by ~0 (measured). */
static float gtab(int plane, float gamma, float xi)
{
    const float kMin = 0.001f;
    float lo, hi;
    float gDb, xDb, gg, xg, gf, xf;
    int gl, xl, gh, xh;
    gDb = gamma <= kMin ? 0.0f : gamma >= 1000.0f ? 60.0f
        : 10.0f * log10f(gamma * (1.0f / kMin));
    xDb = xi <= kMin ? 0.0f : xi >= 1000.0f ? 60.0f
        : 10.0f * log10f(xi * (1.0f / kMin));
    gg = gDb * 0.5f; xg = xDb * 0.5f;
    gl = (int)gg; if (gl > NR2D_GRID - 1) gl = NR2D_GRID - 1; if (gl < 0) gl = 0;
    xl = (int)xg; if (xl > NR2D_GRID - 1) xl = NR2D_GRID - 1; if (xl < 0) xl = 0;
    gh = gl + 1 < NR2D_GRID ? gl + 1 : gl;
    xh = xl + 1 < NR2D_GRID ? xl + 1 : xl;
    gf = gg - (float)gl; if (gf > 1.0f) gf = 1.0f;
    xf = xg - (float)xl; if (xf > 1.0f) xf = 1.0f;
    lo = (1.0f - gf) * kNr2Gamma2dB[plane][xl][gl] + gf * kNr2Gamma2dB[plane][xl][gh];
    hi = (1.0f - gf) * kNr2Gamma2dB[plane][xh][gl] + gf * kNr2Gamma2dB[plane][xh][gh];
    return (1.0f - xf) * lo + xf * hi;
}

/* in-place radix-2; twRe/twIm hold e^{-2 pi i k / N}, k < N/2.
 * inv: sign-flip on the twiddle, caller scales by 1/N. */
static void fft_inplace(const Nr2Dsp *s, float *re, float *im, int inv)
{
    int n = s->N;
    int i, j, len, step, ii, jj, k;
    float t, wr, wi, ur, ui, vr, vi, tr, ti;
    for (i = 0; i < n; i++) {
        j = s->brev[i];
        if (j > i) {
            t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }
    /* n is a power of two, so n/len is a shift chain: carrying `step`
     * halves the loop bound (== n/len) removes the per-stage integer
     * divide (no per-frame RTS calls in the frame path). */
    for (len = 2, step = n / 2; len <= n; len <<= 1, step >>= 1) {
        for (ii = 0; ii < n; ii += len) {
            for (jj = 0; jj < len / 2; jj++) {
                k = jj * step;
                wr = s->twRe[k];
                wi = inv ? -s->twIm[k] : s->twIm[k];
                ur = re[ii + jj]; ui = im[ii + jj];
                vr = re[ii + jj + len / 2]; vi = im[ii + jj + len / 2];
                tr = vr * wr - vi * wi;
                ti = vr * wi + vi * wr;
                re[ii + jj] = ur + tr;
                im[ii + jj] = ui + ti;
                re[ii + jj + len / 2] = ur - tr;
                im[ii + jj + len / 2] = ui - ti;
            }
        }
    }
}

/* ── stage 2: NSTAT + common-mode.  Every loop below mirrors a
 *  named SpectralNR.cpp function; single precision replaces the engine's
 *  double accumulators (no per-frame double math). ─────────────────────────────── */

/* engine scaledSmoothing(ref, 256, 20100, hop, fs) — init only */
static float nsscaled(double ref, int H, int fs)
{
    double tau = -256.0 / 20100.0 / log(ref);
    return (float)exp(-(double)H / ((double)fs * tau));
}

/* engine isCommonWantedLike() */
static int cm_wanted_like(const Nr2Dsp *s, int k)
{
    const float eps = FLT_MIN;
    float nn = s->nsNoise[k] > eps ? s->nsNoise[k] : eps;
    int sust = (s->cmProt[k] && s->nsTonP[k] >= 0.10f)
            || (s->cmReacq && s->nsPbar[k] >= 0.90f);
    return sust && s->nsPow[k] > 2.0f * nn && s->lamY[k] > 10.0f * nn;
}

/* engine scalePowerHistory(): port keeps MMSE noise + the NSTAT history
 * (the OSMS/smoothPsd/pMin/p2Bar/actMin* arrays are not in the keep-set).
 * Engine m_pBar/OSMS probabilities are scaled here; the port's pbar is
 * m_mmsePbar, which the engine deliberately does NOT scale. */
static void scale_power(Nr2Dsp *s, float ratio, const unsigned char *mask)
{
    const int M = s->M;
    float r2;
    int k;
    if (ratio < 0.125f) ratio = 0.125f;
    if (ratio > 8.0f) ratio = 8.0f;
    r2 = ratio * ratio;
    for (k = 0; k < M; k++) {
        if (mask && mask[k] == 0) continue;
        if (s->noise[k]   < 1e29f) s->noise[k]   *= ratio;
        if (s->mmse[k]    < 1e29f) s->mmse[k]    *= ratio;
        if (s->nsPow[k]   < 1e29f) s->nsPow[k]   *= ratio;
        if (s->nsMin[k]   < 1e29f) s->nsMin[k]   *= ratio;
        if (s->nsNoise[k] < 1e29f) s->nsNoise[k] *= ratio;
        (void)r2;   /* second-moment arrays (p2Bar) are not in the keep-set */
    }
}

/* engine estimateNoiseNstat() — method-2 estimator, kept warm every frame
 * like the engine does even while MMSE is the selected floor */
static void estimate_nstat(Nr2Dsp *s)
{
    const int M = s->M;
    const float eps = FLT_MIN;
    const float corr = (1.0f - s->nsGamma) / (1.0f - s->nsBeta);
    int k, j, first, last, cnt, lobe, gone;
    int carrierHeld = 0, hasAmbig = 0, hasUnres = 0;
    float sum, mean, a, ratio, thr, inst, wp, smth, old, nn, instR, cwExcess;

    for (k = 0; k < M; k++) {           /* tonal indicator, radius 4 */
        first = k - 4 > 0 ? k - 4 : 0;
        last = k + 4 < M - 1 ? k + 4 : M - 1;
        sum = 0.0f; cnt = 0;
        for (j = first; j <= last; j++)
            if (j != k) { sum += s->lamY[j]; cnt++; }
        mean = sum / (float)(cnt > 1 ? cnt : 1);
        s->nsTon[k] = (s->lamY[k] > 6.0f * (mean > eps ? mean : eps)) ? 1 : 0;
    }
    for (k = 0; k < M; k++) {           /* lobe radius 1 + protect interlock */
        first = k - 1 > 0 ? k - 1 : 0;
        last = k + 1 < M - 1 ? k + 1 : M - 1;
        lobe = 0;
        for (j = first; j <= last; j++)
            if (s->nsTon[j]) { lobe = 1; break; }
        a = lobe ? s->nsTonA : s->nsTonR;
        s->nsTonP[k] = a * s->nsTonP[k] + (1.0f - a) * (lobe ? 1.0f : 0.0f);
        if (s->cmReacq && s->nsTonP[k] >= 0.50f) {
            s->cmProt[k] = 1; s->cmNoise[k] = 0;
        } else if (s->cmProt[k] && s->nsTonP[k] < 0.10f) {
            s->cmProt[k] = 0;
        }
    }
    for (k = 0; k < M; k++) {
        old = s->nsPow[k];
        s->nsPow[k] = s->nsEta * old + (1.0f - s->nsEta) * s->lamY[k];
        if (s->nsMin[k] < s->nsPow[k])
            s->nsMin[k] = s->nsGamma * s->nsMin[k]
                        + corr * (s->nsPow[k] - s->nsBeta * old);
        else
            s->nsMin[k] = s->nsPow[k];
        ratio = s->nsPow[k] / (s->nsMin[k] > eps ? s->nsMin[k] : eps);
        thr = k <= s->nsLowBin ? 2.0f : (k <= s->nsMidBin ? 2.0f : 5.0f);
        inst = s->lamY[k] / (s->nsNoise[k] > eps ? s->nsNoise[k] : eps);
        cwExcess = (float)(!s->cmSilence || s->cmNoise[k] || inst > 5.0f);
        {
            float ind = (ratio > thr && cwExcess > 0.0f) ? 1.0f : 0.0f;
            s->nsPbar[k] = s->nsAplP * s->nsPbar[k]
                         + (1.0f - s->nsAplP) * ind;
            wp = s->nsPbar[k];
            if (s->cmReacq || s->cmProt[k])
                if (s->nsTonP[k] > wp) wp = s->nsTonP[k];
            smth = s->nsAplD + (1.0f - s->nsAplD) * wp;
            s->nsNoise[k] = smth * s->nsNoise[k] + (1.0f - smth) * s->lamY[k];
        }
    }
    if (s->cmSilence) {                 /* silence-recovery resolution block */
        for (k = 0; k < M; k++) {
            if (s->cmNoise[k]) continue;
            if (s->cmProt[k] && s->nsTonP[k] >= 0.50f) carrierHeld = 1;
            else hasAmbig = 1;
        }
        if (carrierHeld && hasAmbig) carrierHeld = 0;
        for (k = 0; k < M; k++) {
            nn = s->nsNoise[k] > eps ? s->nsNoise[k] : eps;
            instR = s->lamY[k] / nn;
            if (carrierHeld && s->cmNoise[k] && cm_wanted_like(s, k)) {
                s->cmNoise[k] = 0; hasUnres = 1; continue;
            }
            if (s->cmNoise[k]) continue;
            gone = !s->cmProt[k] && s->nsTonP[k] < 0.10f
                && s->nsPbar[k] < 0.20f && instR <= 5.0f;
            if (gone) {
                s->cmNoise[k] = 1;
            } else if (!s->cmProt[k] || s->nsTonP[k] < 0.50f) {
                hasUnres = 1;
            }
        }
        if (!hasUnres && !s->cmReacq) s->cmSilence = 0;
    }
}

/* engine detectCommonModeScale() — receiver-AGC common-mode scale detector */
static void detect_common(Nr2Dsp *s)
{
    const int M = s->M;
    const int f0 = s->cmFirst, f1 = s->cmLast, rad = s->cmRadius;
    const float eps = FLT_MIN;
    const float kMinR = 1.0f / 1024.0f, kMaxR = 1024.0f;
    int k, j, first, last;
    int comparable = 0, coherent = 0, commonMode, ordinary;
    int fineRise = 0, histRise = 0, activeB = 0, statB = 0;
    float peakRef = 0.0f, actFloor, lrSum = 0.0f, lr2Sum = 0.0f;
    float curComp = 0.0f, curPow, refPow, mean, var, scale, r;
    const float cohW = 1.10f;
    float corr, w, inst, peakTrk = 0.0f, actBinFloor, ref, refUp;
    int needS, needC, coherentFrame, statOk, cohOk;

    if (!s->cmSilence) memset(s->cmNoise, 0, (size_t)M);
    if (!s->cmRefInit) {
        memcpy(s->cmRef, s->lamY, (size_t)M * sizeof(float));
        s->cmRefInit = 1;
        return;
    }
    for (k = f0; k <= f1; k++) {        /* reference activity floor */
        first = k - rad > f0 ? k - rad : f0;
        last  = k + rad < f1 ? k + rad : f1;
        refPow = 0.0f;
        for (j = first; j <= last; j++) refPow += s->cmRef[j];
        if (refPow > peakRef) peakRef = refPow;
    }
    actFloor = 0.01f * peakRef;
    if (actFloor < eps) actFloor = eps;

    for (k = f0; k <= f1; k++) {        /* comparable-bin log-ratio stats */
        first = k - rad > f0 ? k - rad : f0;
        last  = k + rad < f1 ? k + rad : f1;
        curPow = 0.0f; refPow = 0.0f;
        for (j = first; j <= last; j++) {
            curPow += s->lamY[j];
            refPow += s->cmRef[j];
        }
        if (refPow < actFloor) continue;
        r = curPow / refPow;
        if (r < kMinR) r = kMinR; if (r > kMaxR) r = kMaxR;
        r = logf(r);
        lrSum += r; lr2Sum += r * r; curComp += curPow;
        comparable++;
    }

    if (s->frameCount < s->rampFrames) {    /* startup calibration branch */
        if (curComp > eps) {
            if (!s->cmLvlInit) { s->cmLvl = curComp; s->cmLvlInit = 1; }
            else {
                w = 1.0f / (float)(s->frameCount + 1);
                s->cmLvl += w * (curComp - s->cmLvl);
            }
        }
        for (k = 0; k < M; k++)
            s->cmRef[k] = s->cmRefA * s->cmRef[k]
                        + (1.0f - s->cmRefA) * s->lamY[k];
        return;
    }
    if (comparable == 0) {                  /* exact silence */
        for (k = 0; k < M; k++)
            s->cmRef[k] = s->cmRefA * s->cmRef[k]
                        + (1.0f - s->cmRefA) * s->lamY[k];
        s->cmReacq = 1; s->cmSilence = 1;
        s->cmLvlInit = 0; s->cmLvl = 0.0f; s->cmSLog = 0.0f;
        s->cmApplied = 1.0f; s->cmReturn = 1.0f; s->cmDetected = 1.0f;
        return;
    }

    mean = lrSum / (float)comparable;
    var = lr2Sum / (float)comparable - mean * mean;
    if (var < 0.0f) var = 0.0f;
    scale = expf(mean);

    for (k = f0; k <= f1; k++) {            /* coherence count */
        first = k - rad > f0 ? k - rad : f0;
        last  = k + rad < f1 ? k + rad : f1;
        curPow = 0.0f; refPow = 0.0f;
        for (j = first; j <= last; j++) {
            curPow += s->lamY[j];
            refPow += s->cmRef[j];
        }
        if (refPow < actFloor) continue;
        r = curPow / refPow;
        if (r < kMinR) r = kMinR; if (r > kMaxR) r = kMaxR;
        r = logf(r);
        if (fabsf(r - mean) <= cohW) coherent++;
    }

    if (s->cmReacq) {                       /* stationary-reference test */
        for (k = f0; k <= f1; k++) {
            if (s->cmProt[k] && s->nsTonP[k] >= 0.50f) continue;
            if (s->nsPow[k] > peakTrk) peakTrk = s->nsPow[k];
        }
        actBinFloor = 0.01f * peakTrk;
        for (k = f0; k <= f1; k++) {
            if (s->cmProt[k] && s->nsTonP[k] >= 0.50f) continue;
            if (s->nsPow[k] < actBinFloor) continue;
            activeB++;
            if (s->nsPow[k] <= 2.0f * (s->nsNoise[k] > eps
                                       ? s->nsNoise[k] : eps)) statB++;
        }
        needS = (int)ceilf(0.70f * (float)activeB);
        needC = (int)ceilf(0.55f * (float)comparable);
        statOk = activeB > 0 && statB >= needS;
        cohOk = coherent >= needC && sqrtf(var) <= cohW
             && scale > 0.92f && scale < 1.08f;
        if (statOk && cohOk) s->cmReacq = 0;
    }

    needC = (int)ceilf(0.55f * (float)comparable);
    coherentFrame = coherent >= needC && sqrtf(var) <= cohW;
    ordinary = !s->cmReacq && !s->cmSilence;
    commonMode = coherentFrame && (scale >= 1.08f || scale <= 0.92f);

    if (commonMode) {
        s->cmDetected = scale;
        if (scale < 0.50f) s->cmReturn = scale;
        else if (scale > 1.0f) s->cmReturn = 1.0f;
        corr = scale / s->cmApplied;
        if (corr < 0.80f) corr = 0.80f;
        if (corr > 1.25f) corr = 1.25f;
        if (s->cmReacq) {
            for (k = 0; k < M; k++)
                s->cmNoise[k] = cm_wanted_like(s, k) ? 0 : 1;
            scale_power(s, corr, s->cmNoise);
        } else {
            scale_power(s, corr, 0);
        }
        s->cmApplied *= corr;
    } else if (scale > 0.92f && scale < 1.08f && coherentFrame) {
        if (ordinary) {                     /* fine-scale level statistic */
            if (!s->cmLvlInit) {
                s->cmLvl = curComp > eps ? curComp : eps;
                s->cmSLog = 0.0f; s->cmLvlInit = 1;
            }
            inst = curComp / (s->cmLvl > eps ? s->cmLvl : eps);
            if (inst < kMinR) inst = kMinR;
            if (inst > kMaxR) inst = kMaxR;
            s->cmSLog = s->cmScaleA * s->cmSLog
                      + (1.0f - s->cmScaleA) * logf(inst);
            s->cmDetected = expf(s->cmSLog);
            fineRise = inst > 1.0471f;      /* engine 0.2 dB threshold */
            if (s->cmReturn < 0.50f && inst >= 0.90f) {
                r = 1.0f / (s->cmReturn > eps ? s->cmReturn : eps);
                if (r > s->cmDetected) s->cmDetected = r;
                histRise = 1;
            }
        } else {
            s->cmDetected = 1.0f;
        }
        refUp = (fineRise && s->cmDetected > 1.0f) ? s->cmDetected : 1.0f;
        for (k = 0; k < M; k++) {           /* bounded reference update */
            ref = s->cmRef[k] > eps ? s->cmRef[k] : eps;
            r = s->lamY[k] / refUp;
            if (r < 0.25f * ref) r = 0.25f * ref;
            if (r > 4.0f * ref) r = 4.0f * ref;
            s->cmRef[k] = s->cmRefA * ref + (1.0f - s->cmRefA) * r;
        }
        s->cmApplied = s->cmRefA * s->cmApplied + (1.0f - s->cmRefA);
        if (histRise)
            s->cmReturn = s->cmRefA * s->cmReturn + (1.0f - s->cmRefA);
        fineRise = fineRise || histRise;
    } else {
        s->cmDetected = 1.0f;
    }

    if ((!commonMode || scale <= 1.0f) && !fineRise) return;
    memset(s->cmNoise, 1, (size_t)M);       /* wanted-shape exclusion */
    for (k = 0; k < M; k++) {
        first = k - rad > 0 ? k - rad : 0;
        last  = k + rad < M - 1 ? k + rad : M - 1;
        curPow = 0.0f; refPow = 0.0f;
        for (j = first; j <= last; j++) {
            curPow += s->lamY[j];
            refPow += s->cmRef[j];
        }
        r = curPow / (refPow > eps ? refPow : eps);
        if (r < eps) r = eps;
        r = logf(r);
        if (fabsf(r - mean) > cohW) s->cmNoise[k] = 0;
    }
}

/* engine applyCommonModeNoiseEstimate() */
static void apply_common(Nr2Dsp *s)
{
    const int M = s->M;
    const float eps = FLT_MIN;
    float cnp, gg;
    int k;
    if (!(s->gate & 1) || s->cmDetected <= 1.0f) return;
    for (k = 0; k < M; k++) {
        if (s->cmNoise[k] == 0) continue;
        cnp = s->cmRef[k] * s->cmDetected;
        if (cnp < eps) cnp = eps;
        if (s->nsPbar[k] >= 0.90f && s->nsPow[k] > 1.10f * cnp
            && s->lamY[k] > 5.5f * cnp) {
            s->cmNoise[k] = 0;
            continue;
        }
        if (s->noise[k] < cnp) s->noise[k] = cnp;
        gg = s->lamY[k] / s->noise[k];
        s->prevGamma[k] = gg > NR2D_GMAXDB ? NR2D_GMAXDB : gg;
        s->prevMask[k] = 0.0f;
    }
}

/* engine updateResidualReference(): startup-seeded or late-seeded bins keep
 * the pre-AGC-step residual target (PSD + gain ratio) for the cap below. */
static void residual_ref(Nr2Dsp *s, float gainMax, int afterCap)
{
    const int M = s->M;
    const float eps = FLT_MIN;
    int k, startup, late;
    float src, gr, npsd, out;
    for (k = 0; k < M; k++) {
        startup = s->frameCount < s->rampFrames && !afterCap;
        late = s->frameCount >= s->rampFrames && afterCap && !s->rsValid[k];
        if (!startup && !late) continue;
        src = late ? s->smask[k] : s->mask[k];
        gr = gainMax > eps ? src / gainMax : 0.0f;
        if (gr < 0.0f) gr = 0.0f;
        if (gr > 1.0f) gr = 1.0f;
        if (late) s->rsGain[k] = gr;
        else s->rsGain[k] = s->rsA * s->rsGain[k]
                          + (1.0f - s->rsA) * gr;
        npsd = s->noise[k] > eps ? s->noise[k] : eps;
        out = src * src * npsd;
        if (out > eps) { s->rsPsd[k] = npsd; s->rsValid[k] = 1; }
    }
}

static void process_frame(Nr2Dsp *s)
{
    const int N = s->N, M = s->M;
    const float eps = FLT_MIN;
    const float e1 = 31.622776601683793f, r1 = e1 / (1.0f + e1);
    int k, i, maxR, r, lr, tt;
    float sg, sp, en, q, softOdds, lD, g, gm1, e, ep, ts, num, G, fl, sm;
    float invN;

    memcpy(s->re, s->frame, (size_t)N * sizeof(float));
    memset(s->im, 0, (size_t)N * sizeof(float));
    fft_inplace(s, s->re, s->im, 0);
    for (k = 0; k < M; k++)                          /* lambdaY */
        s->lamY[k] = s->re[k] * s->re[k] + s->im[k] * s->im[k];

    /* engine updateMaskFromCurrentFrame() order (load-bearing):
     * detect -> estimateNoise -> applyCommon -> gain -> AE -> residual ->
     * caps -> smoothing -> residual(afterCap) -> ramp */
    detect_common(s);

    /* estimateNoiseMmse(): kEpsH1 = 15 dB, LambdaDs update. The recursion
     * state is mmse[]; noise[] is the SELECTED floor, re-derived below. */
    for (k = 0; k < M; k++) {
        sg = s->mmse[k] > eps ? s->mmse[k] : eps;
        sp = 1.0f / (1.0f + (1.0f + e1) * expf(-r1 * s->lamY[k] / sg));
        s->pbar[k] = s->aPbar * s->pbar[k] + (1.0f - s->aPbar) * sp;
        if (s->pbar[k] > 0.99f) sp = sp < 0.99f ? sp : 0.99f;
        en = (1.0f - sp) * s->lamY[k] + sp * sg;
        s->mmse[k] = s->aPow * sg + (1.0f - s->aPow) * en;
    }

    /* engine estimateNoise(): NSTAT kept warm; npe method 1 selects the
     * MMSE floor (noise[k] = max(mmse[k], EpsFloor), engine 1412-1442)
     * and fuses NSTAT evidence while the common-mode detector is
     * re-acquiring or a bin is protected. */
    estimate_nstat(s);
    for (k = 0; k < M; k++) {
        float sel = s->mmse[k] > eps ? s->mmse[k] : eps;
        if ((s->gate & 4) && (s->cmReacq || s->cmProt[k])) {
            float nn = s->nsNoise[k] > eps ? s->nsNoise[k] : eps;
            float rt = s->nsPow[k] / nn;
            if (cm_wanted_like(s, k)) {
                float conf = (rt - 2.0f) * (1.0f / 3.0f);
                float pf;
                if (conf < 0.0f) conf = 0.0f;
                if (conf > 1.0f) conf = 1.0f;
                pf = nn < sel ? nn : sel;
                sel = (1.0f - conf) * sel + conf * pf;
            } else if (s->cmReacq && rt <= 2.0f) {
                if (nn > sel) sel = nn;
            }
        }
        s->noise[k] = sel;
    }
    apply_common(s);

    /* computeGainGamma(): DD a-priori SNR + 2 dB table + soft weight.
     * q is clamped to [1e-6, 1-1e-6] exactly as the engine's setter path. */
    q = s->q; if (q < 1e-6f) q = 1e-6f; if (q > 1.0f - 1e-6f) q = 1.0f - 1e-6f;
    softOdds = ((1.0f - q) / q) / 4.0f;              /* /(0.8/0.2) prior */
    for (k = 0; k < M; k++) {
        lD = s->noise[k] > eps ? s->noise[k] : eps;
        g = s->lamY[k] / lD; if (g > NR2D_GMAXDB) g = NR2D_GMAXDB;
        gm1 = g - 1.0f > eps ? g - 1.0f : eps;       /* engine: max(gamma-1, eps) */
        e = s->gainAlpha * s->prevMask[k] * s->prevMask[k] * s->prevGamma[k]
          + (1.0f - s->gainAlpha) * gm1;
        ep = e / (1.0f - q);
        ts = gtab(1, g, ep);
        num = softOdds * ts;
        G = gtab(0, g, e) * (num / (1.0f - ts + num));
        if (G > s->gmax) G = s->gmax;
        if (!(G >= 0.0f) || G > 1e30f) G = 0.01f;   /* NaN/overflow guard, no isfinite() in C89 RTS */
        s->mask[k] = G; s->prevGamma[k] = g; s->prevMask[k] = G;
    }

    /* applyAeFilter(): energy-ratio bandwidth, prefix-sum box mean.
     * float accumulators; maxR precomputed at init so no
     * divide/lround runs per frame; the ratio zeta keeps ~5e-6 rel
     * accuracy, far from the 1/maxR radius-quantisation step. */
    if (s->ae) {
        float preE = 0.0f, postE = 0.0f, zeta;
        for (k = 0; k < M; k++) {
            preE += s->lamY[k];
            postE += s->mask[k] * s->mask[k] * s->lamY[k];
        }
        if (preE > 0.0f) {
            zeta = postE / preE;
            if (zeta < 0.0f) zeta = 0.0f;
            if (zeta > 1.0f) zeta = 1.0f;
            maxR = s->aeMaxR;
            r = zeta >= 0.75f ? 0
              : (int)(maxR * (1.0f - zeta * (1.0f / 0.75f)) + 0.5f);
            if (r) {
                s->pre[0] = 0.0f;
                for (k = 0; k < M; k++) s->pre[k + 1] = s->pre[k] + s->mask[k];
                for (k = 0; k < M; k++) {
                    lr = r < k ? r : k;
                    tt = M - 1 - k; if (tt < lr) lr = tt;
                    s->aem[k] = (s->pre[k + lr + 1] - s->pre[k - lr])
                              / (float)(2 * lr + 1);
                }
                memcpy(s->mask, s->aem, (size_t)M * sizeof(float));
            }
        }
    }

    /* gain floor/ceiling with the common-mode residual cap:
     * noise-like bins get the pre-AGC-step residual target as their
     * per-bin ceiling, so estimator rescaling cannot pass louder static. */
    fl = s->gfloor < 0.0f ? 0.0f : s->gfloor;
    if (fl > s->gmax) fl = s->gmax;
    residual_ref(s, s->gmax, 0);
    for (k = 0; k < M; k++) {
        float fMin = fl, fMax = s->gmax;
        if ((s->gate & 2) && s->cmNoise[k]) {
            float npsd = s->noise[k], rg, rPsd, head, capV, tmp;
            float refS = s->cmRef[k] * s->cmDetected;
            if (refS > npsd) npsd = refS;
            if (npsd < eps) npsd = eps;
            rg = s->rsGain[k] * s->gmax;
            if (rg < fl) rg = fl;
            if (rg > s->gmax) rg = s->gmax;
            rPsd = rg * rg * s->rsPsd[k];
            if (rPsd < eps) rPsd = eps;
            head = s->cmSilence ? 1.0f : 0.70710678f;  /* -3 dB */
            tmp = rPsd / npsd;
            if (tmp < 0.0f) tmp = 0.0f;
            if (tmp > 1.0f) tmp = 1.0f;
            capV = head * sqrtf(tmp);
            fMin = fl < capV ? fl : capV;
            tmp = fMin > capV ? fMin : capV;
            fMax = s->gmax < tmp ? s->gmax : tmp;
            if (s->prevMask[k] > capV) s->prevMask[k] = capV;
        }
        if (s->mask[k] < fMin) s->mask[k] = fMin;
        if (s->mask[k] > fMax) s->mask[k] = fMax;
    }

    /* asymmetric temporal smoothing: open at gs, close at decSmooth,
     * fast-close (0.0) in common-mode noise-like bins */
    for (k = 0; k < M; k++) {
        sm = s->gs;
        if (s->mask[k] < s->smask[k])
            sm = s->cmNoise[k] ? 0.0f
               : (s->gs < s->decSmooth ? s->gs : s->decSmooth);
        s->smask[k] = sm * s->smask[k] + (1.0f - sm) * s->mask[k];
    }
    residual_ref(s, s->gmax, 1);

    /* 1 s startup wet ramp */
    s->frameCount++;
    s->wet = s->frameCount >= s->rampFrames ? 1.0f
           : (float)s->frameCount / (float)s->rampFrames;

    /* synthesizeCurrentFrequencyBinsWithMask(): wet blend, Hermitian
     * mirror, inverse transform, 1/N scale */
    invN = 1.0f / (float)N;
    for (k = 0; k < M; k++) {
        float g2 = s->wet * s->smask[k] + (1.0f - s->wet);
        s->re[k] *= g2;
        s->im[k] *= g2;
        if (k > 0 && k < N - k) {
            s->re[N - k] =  s->re[k];
            s->im[N - k] = -s->im[k];
        }
    }
    fft_inplace(s, s->re, s->im, 1);
    for (i = 0; i < N; i++) s->frame[i] = s->re[i] * invN;
}

int nr2d_init(Nr2Dsp *s, int N, int fs)
{
    int i, k, bits, j, b, rf;
    double th;
    if (N < 64 || N > NR2D_MAX_N || (N & (N - 1)) || fs <= 0) return -1;
    s->N = N; s->H = N / 2; s->M = N / 2 + 1; s->fs = fs;
    s->gs = 0.95f; s->gmax = 1.0f; s->gfloor = 0.0f; s->q = 0.2f; s->ae = 1;
    s->gate = 7;                          /* shipped config */
    s->aPow      = hop_scaled(0.8,   s->H, fs);
    s->aPbar     = hop_scaled(0.9,   s->H, fs);
    s->gainAlpha = hop_scaled(0.985, s->H, fs);
    s->decSmooth = hop_scaled(0.5,   s->H, fs);
    rf = nr2d_lround((double)fs / (double)s->H);
    s->rampFrames = rf < 1 ? 1 : rf;
    /* AE radius cap: lround(235/(fs/N)) as the engine, hoisted out of
     * the frame loop (no double divide per frame). */
    rf = nr2d_lround(235.0 * (double)N / (double)fs);
    s->aeMaxR = rf < 1 ? 1 : rf;
    /* stage-2 constants (engine configureGeometry, hop-scaled like 36A) */
    s->nsEta    = nsscaled(0.7,   s->H, fs);
    s->nsGamma  = nsscaled(0.998, s->H, fs);
    s->nsBeta   = nsscaled(0.8,   s->H, fs);
    s->nsAplD   = nsscaled(0.85,  s->H, fs);
    s->nsAplP   = nsscaled(0.2,   s->H, fs);
    s->nsTonA   = (float)exp(-(double)s->H / (0.25 * (double)fs));
    s->nsTonR   = (float)exp(-(double)s->H / (0.05 * (double)fs));
    s->nsLowBin = (int)(1000.0 / (fs / 2.0) * (double)s->M);
    s->nsMidBin = (int)(3000.0 / (fs / 2.0) * (double)s->M);
    s->cmRefA   = (float)exp(-(double)s->H / (2.0 * (double)fs));
    s->cmScaleA = (float)exp(-(double)s->H / (0.10 * (double)fs));
    /* engine: exp(log(0.85^93.75)/rampFrames) — reference-gain retention */
    s->rsA      = (float)exp(log(pow(0.85, 93.75))
                             / (double)s->rampFrames);
    rf = (int)ceil(200.0 * (double)N / (double)fs);
    s->cmFirst = rf < 1 ? 1 : rf;
    rf = (int)floor(4000.0 * (double)N / (double)fs);
    s->cmLast = rf < s->M - 1 ? rf : s->M - 1;
    rf = nr2d_lround(100.0 * (double)N / (double)fs);
    s->cmRadius = rf < 1 ? 1 : rf;
    for (i = 0; i < N; i++)
        s->win[i] = sqrtf(0.5f * (1.0f - cosf(2.0f * (float)NR2D_PI * i / N)));
    for (k = 0; k < N / 2; k++) {
        th = -2.0 * NR2D_PI * k / N;
        s->twRe[k] = (float)cos(th); s->twIm[k] = (float)sin(th);
    }
    bits = 0; while ((1 << bits) < N) bits++;
    for (i = 0; i < N; i++) {
        j = 0;
        for (b = 0; b < bits; b++) if (i & (1 << b)) j |= 1 << (bits - 1 - b);
        s->brev[i] = (unsigned char)j;
    }
    nr2d_reset(s);
    return 0;
}

void nr2d_reset(Nr2Dsp *s)
{
    int k;
    memset(s->inRing, 0, sizeof s->inRing);
    memset(s->outRing, 0, sizeof s->outRing);
    memset(s->frame, 0, sizeof s->frame);
    s->inW = s->inR = s->acc = s->outR = 0;
    s->outW = s->N;                       /* one-frame latency padding */
    for (k = 0; k < s->M; k++) {          /* engine reset seeds */
        s->noise[k] = 1.0f;              /* engine resetNoiseEstimate initNoise */
        s->mmse[k] = 0.5f; s->pbar[k] = 0.5f;
        s->prevMask[k] = 1.0f; s->prevGamma[k] = 1.0f;
        s->mask[k] = 1.0f; s->smask[k] = 1.0f; s->aem[k] = 1.0f;
        s->pre[k] = 0.0f;
        /* stage 2 (engine resetTransient CM flush + resetNoiseEstimate
         * nstat seeds): NSTAT all zero, CM refs zero, residual gain 1 */
        s->nsPow[k] = 0.0f; s->nsMin[k] = 0.0f; s->nsPbar[k] = 0.0f;
        s->nsNoise[k] = 0.0f; s->nsTonP[k] = 0.0f; s->nsTon[k] = 0;
        s->cmProt[k] = 0; s->cmNoise[k] = 0; s->cmRef[k] = 0.0f;
        s->rsPsd[k] = 0.0f; s->rsGain[k] = 1.0f; s->rsValid[k] = 0;
    }
    s->pre[s->M] = 0.0f;
    s->cmRefInit = 0; s->cmLvlInit = 0; s->cmReacq = 0; s->cmSilence = 0;
    s->cmLvl = 0.0f; s->cmSLog = 0.0f;
    s->cmApplied = 1.0f; s->cmReturn = 1.0f; s->cmDetected = 1.0f;
    s->frameCount = 0; s->wet = 0.0f;
}

void nr2d_process(Nr2Dsp *s, const float *in, float *out, int n)
{
    const int ring = 2 * s->N;
    int i, p;
    for (i = 0; i < n; i++) {
        s->inRing[s->inW] = in[i];
        if (++s->inW == ring) s->inW = 0;
    }
    s->acc += n;
    while (s->acc >= s->N) {
        for (i = 0; i < s->N; i++) {
            p = s->inR + i; if (p >= ring) p -= ring;
            s->frame[i] = s->win[i] * s->inRing[p];
        }
        s->inR += s->H; if (s->inR >= ring) s->inR -= ring;
        s->acc -= s->H;
        process_frame(s);
        for (i = 0; i < s->N; i++) {
            p = s->outW + i; if (p >= ring) p -= ring;
            s->outRing[p] += s->win[i] * s->frame[i];
        }
        s->outW += s->H; if (s->outW >= ring) s->outW -= ring;
    }
    for (i = 0; i < n; i++) {
        out[i] = s->outRing[s->outR];
        s->outRing[s->outR] = 0.0f;
        if (++s->outR == ring) s->outR = 0;
    }
}
