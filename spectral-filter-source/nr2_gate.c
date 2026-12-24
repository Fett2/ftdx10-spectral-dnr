/*  nr2_gate.c - applies the filter to each audio block in the radio.
 *
 *  Sets the mix and gain for the DNR level, blends the filtered signal with
 *  the delayed original, and guards against clipping.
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

#include "nr2_dsp.h"
#include <stdint.h>

/* Placed in its own section by the linker. */
#pragma CODE_SECTION(nr2_gate, ".gate")

/* Start-up values for this module's own data, produced by the TI linker. */
extern unsigned long __cinit__;

/* Clip guard ceiling, guard release per block, and level ramp in blocks. */
#define C_CEIL   0.99f
#define G_ALPHA  0.077f
#define RAMP_CALLS 5

/* State shared with the code that calls this function:
 *   armed  1 once the filter may run
 *   gap    1 if blocks were skipped since the last call
 *   last, seen  bookkeeping owned by the caller */
typedef struct {
    volatile int armed;
    volatile int gap;
    volatile int last;
    volatile int seen;
} Nr2Ctl;
#pragma DATA_SECTION(nr2_ctl, ".const")
Nr2Ctl nr2_ctl = { 0, 0, 0, 0 };

/* Per DNR level (index 1 to 15; 0 unused): g_w is how much of the filtered
 * signal is mixed in, g_G is make-up gain. */
static const float g_w[16] = {
    0.0f, 0.400000006f, 0.496428579f, 0.592857122f, 0.689285696f,
    0.757142842f, 0.810714304f, 0.842857182f, 0.870000005f, 0.896190464f,
    0.924047589f, 0.943047583f, 0.957571387f, 0.971714258f, 0.985857129f,
    1.0f
};
static const float g_G[16] = {
    0.0f, 0.562341332f, 0.635460973f, 0.723315001f, 0.829587102f,
    0.932026505f, 1.02067387f, 1.0826956f, 1.13568795f, 1.18898404f,
    1.25237334f, 1.29922521f, 1.33686876f, 1.36699486f, 1.39770913f,
    1.42889392f
};

/* Filter state, delayed dry signal, work buffers, ramp and guard state. */
static Nr2Dsp  s_nr;
static float   s_dry[128];
static unsigned s_rp;
static float   s_d48[48];
static float   s_x[48], s_y[48];
static int     s_inited;
static int     s_lvl = -1;
static float   s_w, s_G;
static float   s_w0, s_G0, s_wT, s_GT;
static int     s_rk;
static float   s_guard = 1.0f;

/* The only memory run_cinit() may write: this module's own data. */
#ifdef _TMS320C6X
extern const unsigned char __nr2_far_lo[], __nr2_far_hi[];
extern const unsigned char __nr2_cst_lo[], __nr2_cst_hi[];
#define WIND_FAR_LO ((uintptr_t)__nr2_far_lo)
#define WIND_FAR_HI ((uintptr_t)__nr2_far_hi)
#define WIND_CST_LO ((uintptr_t)__nr2_cst_lo)
#define WIND_CST_HI ((uintptr_t)__nr2_cst_hi)
#else
#define WIND_FAR_LO ((uintptr_t)0u)
#define WIND_FAR_HI ((uintptr_t)0xFFFFFFFFu)
#define WIND_CST_LO ((uintptr_t)0u)
#define WIND_CST_HI ((uintptr_t)0xFFFFFFFFu)
#endif

#define CINIT_MAX_REC 0x100000u

/* 1 if a start-up record stays inside this module's own data. */
static int cinit_dst_ok(unsigned long dst, unsigned long n)
{
    unsigned long e;
    if (n == 0 || n > CINIT_MAX_REC) return 0;
    e = dst + n;
    if (e < dst) return 0;
    if (dst >= WIND_FAR_LO && e <= WIND_FAR_HI) return 1;
    if (dst >= WIND_CST_LO && e <= WIND_CST_HI) return 1;
    return 0;
}

/* Copy this module's start-up values into place, once. Each record is
 * { size, destination, data } and the table ends with size 0. Returns 0 if
 * a record is malformed or out of range. */
static int run_cinit(void)
{

    const uintptr_t *p = (const uintptr_t *)&__cinit__;
    unsigned long n;
    int guard = 512;
    while ((n = *p) != 0 && guard-- > 0) {
        volatile uint32_t *d = (volatile uint32_t *)(unsigned long)p[1];
        const uintptr_t *src = p + 2;
        unsigned long i, nw = n >> 2;
        if (n & 3u) return 0;
        if (!cinit_dst_ok((unsigned long)p[1], n)) return 0;
        for (i = 0; i < nw; i++) d[i] = src[i];
        {
            uintptr_t q = (uintptr_t)(src + nw);
            p = (const uintptr_t *)((q + 7u) & ~(uintptr_t)7u);
        }
    }
    return n == 0;
}

/* Clear all state. "cold" starts at the level's own mix and gain; otherwise
 * fade in from silence so that no old audio is heard. */
static void reprime(int lvl, int cold)
{

    int i;
    nr2d_init(&s_nr, 128, 12000);
    s_nr.gate = 7;
    for (i = 0; i < 128; i++) s_dry[i] = 0.0f;
    for (i = 0; i < 48; i++)  s_d48[i] = 0.0f;
    s_rp = 0;
    s_guard = 1.0f;
    if (cold) {
        s_w = s_wT = g_w[lvl];
        s_G = s_GT = g_G[lvl];
        s_rk = 0;
    } else {
        s_w = s_G = s_w0 = s_G0 = 0.0f;
        s_wT = g_w[lvl]; s_GT = g_G[lvl];
        s_rk = RAMP_CALLS;
    }
    s_lvl = lvl;
}

/* Process one block of 48 samples in place. buf is full scale at +/-1.0,
 * lvl is the DNR level (1 to 15), mode must be 0 or 1 (SSB). */
void nr2_gate(float *buf, int lvl, int mode)
{
    int i;
    float p, t, v;

    if (s_inited != 0x4E120001) {

        if (s_inited == 0x4E120002) {

            nr2_ctl.armed = 0;
            for (i = 0; i < 48; i++) buf[i] = 0.0f;
            return;
        }
        int a = nr2_ctl.armed, g = nr2_ctl.gap, l = nr2_ctl.last;
        int ok = run_cinit();
        nr2_ctl.armed = a; nr2_ctl.gap = g; nr2_ctl.last = l;
        if (!ok) {
            s_inited = 0x4E120002;
            nr2_ctl.armed = 0;
            for (i = 0; i < 48; i++) buf[i] = 0.0f;
            return;
        }
        s_inited = 0x4E120001;
    }

    /* Should not happen: output silence rather than stale audio. */
    if (nr2_ctl.armed != 1 || lvl < 1 || lvl > 15 || (unsigned)mode > 1u) {

        for (i = 0; i < 48; i++) buf[i] = 0.0f;
        return;
    }
    if (nr2_ctl.gap) {
        nr2_ctl.gap = 0;
        reprime(lvl, s_lvl < 0);
    } else if (lvl != s_lvl) {
        s_w0 = s_w; s_G0 = s_G;
        s_wT = g_w[lvl]; s_GT = g_G[lvl];
        s_rk = RAMP_CALLS;
        s_lvl = lvl;
    }
    /* Ramp mix and gain over a few blocks after a level change. */
    if (s_rk > 0) {
        s_w += (s_wT - s_w0) * (1.0f / RAMP_CALLS);
        s_G += (s_GT - s_G0) * (1.0f / RAMP_CALLS);
        if (--s_rk == 0) { s_w = s_wT; s_G = s_GT; }
    }

    for (i = 0; i < 48; i++) {
        unsigned r = s_rp + (unsigned)i;
        s_d48[i] = s_dry[r & 127u];
        s_dry[r & 127u] = buf[i];
        s_x[i] = buf[i] * 32768.0f;
    }
    s_rp = (s_rp + 48u) & 127u;
    nr2d_process(&s_nr, s_x, s_y, 48);

    /* Mix filtered and delayed dry signal, and find the peak. */
    p = 0.0f;
    for (i = 0; i < 48; i++) {
        v = s_G * (s_w * (s_y[i] / 32768.0f) + (1.0f - s_w) * s_d48[i]);
        buf[i] = v;
        { float a = v < 0 ? -v : v; if (a > p) p = a; }
    }
    /* Also true for NaN: go silent and start again from a clean state. */
    if (!(p <= 1e9f)) {

        reprime(lvl, 0);
        for (i = 0; i < 48; i++) buf[i] = 0.0f;
        return;
    }

    /* Clip guard: reduce at once, release slowly. */
    t = p > 0.0f ? C_CEIL / p : 1.0f;
    if (t > 1.0f) t = 1.0f;
    if (t < s_guard) s_guard = t;
    else             s_guard += (t - s_guard) * G_ALPHA;
    for (i = 0; i < 48; i++) buf[i] *= s_guard;
}
