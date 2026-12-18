// SPDX-License-Identifier: AGPL-3.0-or-later
/*
 * cp_mrc2.h: the Goggles N3's two antennas, 16-bit I/Q, combined into the 8-bit I/Q the Goggles 3's four give (cp_mrc4.h),
 * so everything after the radio is the same. Integers only: runs on the Sparrow2 CP and in test/cp_mrc2_test.c.
 *
 * Other than there the receiver's offset steps twice a millisecond (n3_dc.h), and the samples are 16 bits: a weak signal
 * is a few dozen steps, so the weights also bring the sum to the same level in the 8 bits whatever the gain.
 */
#ifndef TG_ANALOG_CP_MRC2_H
#define TG_ANALOG_CP_MRC2_H

#include "n3_dc.h"

#define CP2_BLOCK 4096u         /* samples with weights of their own, as CP_W_BLOCK */
#define CP2_STEP  64u           /* the weights come from every 64th sample */
#define CP2_SHIFT 12
#define CP2_SUM   32000u        /* sum of a row's |W| at most: the sum of products with the offset's stays in 32 bits */
#define CP2_LEVEL 229585u       /* 88 of 127, << CP2_SHIFT, over 1.57: a circle's radius by its mean_abs (dcf.h) */

/* Once a block or less: small, the image has 6912 bytes */
#ifdef __clang__
#define CP2_SMALL __attribute__((noinline, minsize))
#else
#define CP2_SMALL __attribute__((noinline))
#endif

typedef struct {
    struct n3_dc dc;
    int64_t p[2], cr, ci;               /* smoothed power; antenna 1 times the conjugate of antenna 0 */
    int32_t ref, have;
    int32_t wr[2], wi[2];
    uint32_t peak, full, looked;        /* a run's raw samples, for the gain: the biggest |I| or |Q|, how many reach `top` */
    uint32_t top;
    uint32_t seg[N3_DC_SEGS][3];
} cp_mrc2_t;

static CP2_SMALL void cp_mrc2_reset(cp_mrc2_t *m)
{
    volatile uint32_t *const z = (volatile uint32_t *)(void *)m;        /* no memset in the image */
    for (uint32_t i = 0u; i < sizeof *m / 4u; i++) z[i] = 0u;
    n3_dc_reset(&m->dc);
}

static inline int32_t cp2_i(uint32_t w) { return (int16_t)(w & 0xffffu); }
static inline int32_t cp2_q(uint32_t w) { return (int16_t)(w >> 16); }
static inline uint32_t cp2_abs(int32_t v) { return (uint32_t)(v < 0 ? -v : v); }
static inline uint32_t cp2_pair(int32_t lo, int32_t hi) { return ((uint32_t)lo & 0xffffu) | (uint32_t)hi << 16; }

/* The weights of a block whose segments are in m->seg */
static CP2_SMALL void cp_mrc2_weights(cp_mrc2_t *m, const uint32_t *src, uint32_t ns)
{
    int64_t p0 = 0, p1 = 0, cr = 0, ci = 0;
    const uint32_t far0 = (m->dc.ma[0] * 7u >> 1) + 16u, far1 = (m->dc.ma[1] * 7u >> 1) + 16u;
    uint32_t off = 0u, k = 0u;
    for (uint32_t j = 0u; j < ns; j++) {
        const uint32_t end = off + m->seg[j][0], a = m->seg[j][1], b = m->seg[j][2];
        for (; k < end; k += CP2_STEP) {
            const int32_t ai = cp2_i(src[2u * k]) - cp2_i(a), aq = cp2_q(src[2u * k]) - cp2_q(a);
            const int32_t bi = cp2_i(src[2u * k + 1u]) - cp2_i(b), bq = cp2_q(src[2u * k + 1u]) - cp2_q(b);
            /* the receiver's blanking pulses (dcf.h) say nothing about the antennas */
            if (cp2_abs(ai) + cp2_abs(aq) > far0 || cp2_abs(bi) + cp2_abs(bq) > far1) continue;
            const uint32_t raw[4] = { cp2_abs(cp2_i(src[2u * k])), cp2_abs(cp2_q(src[2u * k])), cp2_abs(cp2_i(src[2u * k + 1u])), cp2_abs(cp2_q(src[2u * k + 1u])) };
            for (int j4 = 0; j4 < 4; j4++) { if (raw[j4] > m->peak) m->peak = raw[j4]; m->full += raw[j4] >= m->top; }
            m->looked += 4u;
            p0 += (int64_t)ai * ai + (int64_t)aq * aq;
            p1 += (int64_t)bi * bi + (int64_t)bq * bq;
            cr += (int64_t)bi * ai + (int64_t)bq * aq;
            ci += (int64_t)bq * ai - (int64_t)bi * aq;
        }
        off = end;
    }
    if (!m->have) {
        m->p[0] = p0; m->p[1] = p1; m->cr = cr; m->ci = ci;
        m->have = 1;
    } else {
        m->p[0] += (p0 - m->p[0]) >> 2; m->p[1] += (p1 - m->p[1]) >> 2;
        m->cr += (cr - m->cr) >> 2; m->ci += (ci - m->ci) >> 2;
    }
    if (m->p[!m->ref] > 2 * m->p[m->ref]) m->ref = !m->ref;

    /* the reference by its power, the other turned to it */
    const int r = m->ref, o = !r;
    const int64_t wi = r ? m->ci : -m->ci;
    int64_t top = m->p[r], t = m->cr < 0 ? -m->cr : m->cr;
    if (t > top) top = t;
    t = wi < 0 ? -wi : wi;
    if (t > top) top = t;
    const uint32_t bits = dcf_bits(top), sh = bits > 14u ? bits - 14u : 0u;
    m->wr[r] = (int32_t)dcf_asr(m->p[r], sh); m->wi[r] = 0;
    m->wr[o] = (int32_t)dcf_asr(m->cr, sh);   m->wi[o] = (int32_t)dcf_asr(wi, sh);
    if (m->wr[r] <= 0) { m->wr[r] = 1; m->wr[o] = m->wi[o] = 0; }

    /* ... and both so that the sum fills the bytes */
    const uint32_t s0 = cp2_abs(m->wr[0]) + cp2_abs(m->wi[0]), s1 = cp2_abs(m->wr[1]) + cp2_abs(m->wi[1]);
    const uint32_t ma0 = m->dc.ma[0] > 0x7fffu ? 0x7fffu : m->dc.ma[0], ma1 = m->dc.ma[1] > 0x7fffu ? 0x7fffu : m->dc.ma[1];
    uint32_t s = s0 * ma0 + s1 * ma1, down = CP2_SHIFT;
    if (s == 0u) s = 1u;
    while (s >= 65536u) { s >>= 1; down++; }
    while (s < 32768u && down > 0u) { s <<= 1; down--; }
    uint32_t g = (CP2_LEVEL << CP2_SHIFT) / s;
    if (down < 17u) {
        const uint32_t most = (CP2_SUM << down) / (s0 + s1);
        if (g > most) g = most;
    }
    const int32_t half = down ? 1 << (down - 1u) : 0;
    for (int a = 0; a < 2; a++) {
        m->wr[a] = (m->wr[a] * (int32_t)g + half) >> down;
        m->wi[a] = (m->wi[a] * (int32_t)g + half) >> down;
    }
}

typedef struct { uint32_t w[4]; int32_t b[2]; } cp_mrc2_ctx_t;  /* antenna 0 into I and Q, antenna 1 into I and Q; what is added */

#if defined(__ARM_FEATURE_DSP) && __ARM_FEATURE_DSP
#define CP_MRC2_SAMPLE                                                                      \
    "ldrd    r9, r10, [r0], #8\n\t"                                                         \
    "smlad   r11, r9,  r3, r7\n\t"                                                         \
    "smlad   r12, r9,  r4, r8\n\t"                                                         \
    "smlad   r11, r10, r5, r11\n\t"                                                        \
    "smlad   r12, r10, r6, r12\n\t"                                                        \
    "ssat    r11, #8, r11, asr #12\n\t"                                                    \
    "ssat    r12, #8, r12, asr #12\n\t"                                                    \
    "bfi     r11, r12, #8, #8\n\t"                                                         \
    "strh    r11, [r1], #2\n\t"

__attribute__((noinline, naked))
static void cp_mrc2_block(const uint32_t *src, uint8_t *dst, uint8_t *end, const cp_mrc2_ctx_t *c)
{
    __asm__ volatile(
        "push    {r4-r12, lr}\n\t"
        "ldmia   r3, {r3, r4, r5, r6, r7, r8}\n\t"
        "cmp     r1,  r2\n\t"
        "bhs     9f\n\t"
        "1:\n\t"
        "pld     [r0, #256]\n\t"
        CP_MRC2_SAMPLE
        "cmp     r1,  r2\n\t"
        "bhs     9f\n\t"
        CP_MRC2_SAMPLE
        "cmp     r1,  r2\n\t"
        "blo     1b\n\t"
        "9:\n\t"
        "pop     {r4-r12, pc}\n\t"
    );
}
#else
static inline uint8_t cp2_byte(int32_t y) { y >>= CP2_SHIFT; return (uint8_t)(y > 127 ? 127 : y < -128 ? -128 : y); }
static void cp_mrc2_block(const uint32_t *src, uint8_t *dst, uint8_t *end, const cp_mrc2_ctx_t *c)
{
    for (; dst < end; dst += 2, src += 2) {
        int32_t y[2] = { c->b[0], c->b[1] };
        for (int j = 0; j < 4; j++)
            y[j & 1] += cp2_i(src[j >> 1]) * cp2_i(c->w[j]) + cp2_q(src[j >> 1]) * cp2_q(c->w[j]);
        dst[0] = cp2_byte(y[0]); dst[1] = cp2_byte(y[1]);
    }
}
#endif

/* Combines n samples at `src` (8 bytes each, [a b]) into 2n bytes of [I Q] at `dst`. Returns the raw samples'
 * peak without the blanking pulses; m->full of m->looked components reached `top`. */
static inline uint32_t cp_mrc2_run(cp_mrc2_t *m, const uint32_t *src, uint32_t n, uint32_t top, uint8_t *dst)
{
    m->peak = m->full = m->looked = 0u;
    m->top = top;
    for (uint32_t at = 0u; at < n; at += CP2_BLOCK) {
        const uint32_t len = n - at < CP2_BLOCK ? n - at : CP2_BLOCK;
        uint32_t ma;
        const uint32_t *x = src + 2u * at;
        const uint32_t ns = n3_dc_frame(&m->dc, x, len, 2u, 1u, m->seg, &ma);
        cp_mrc2_weights(m, x, ns);
        cp_mrc2_ctx_t c = { .w = { cp2_pair(m->wr[0], -m->wi[0]), cp2_pair(m->wi[0], m->wr[0]),
                                   cp2_pair(m->wr[1], -m->wi[1]), cp2_pair(m->wi[1], m->wr[1]) } };
        for (uint32_t j = 0u; j < ns; j++) {
            const uint32_t l = m->seg[j][0], a = m->seg[j][1], b = m->seg[j][2];
            c.b[0] = (1 << (CP2_SHIFT - 1)) - cp2_i(a) * m->wr[0] + cp2_q(a) * m->wi[0] - cp2_i(b) * m->wr[1] + cp2_q(b) * m->wi[1];
            c.b[1] = (1 << (CP2_SHIFT - 1)) - cp2_i(a) * m->wi[0] - cp2_q(a) * m->wr[0] - cp2_i(b) * m->wi[1] - cp2_q(b) * m->wr[1];
            cp_mrc2_block(x, dst, dst + 2u * l, &c);
            x += 2u * l; dst += 2u * l;
        }
    }
    return m->peak;
}

#endif /* TG_ANALOG_CP_MRC2_H */
