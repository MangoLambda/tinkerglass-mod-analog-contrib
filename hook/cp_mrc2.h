// SPDX-License-Identifier: AGPL-3.0-or-later
/*
 * cp_mrc2.h: the Goggles N3's two antennas, 16-bit I/Q, combined into the 8-bit I/Q the Goggles 3's four give (cp_mrc4.h),
 * so everything after the radio is the same. Integers only: runs on the Sparrow2 CP and in test/cp_mrc2_test.c.
 *
 * The samples are 16 bits: a weak signal is a few dozen steps, so the weights also bring the sum to the same level in the 8
 * bits whatever the gain. What the radio's own correction leaves of the offset is taken out on the goggles, as there.
 */
#ifndef TG_ANALOG_CP_MRC2_H
#define TG_ANALOG_CP_MRC2_H

#include <stdint.h>

#define CP2_BLOCK 4096u         /* samples with weights of their own, as CP_W_BLOCK */
#define CP2_STEP  64u           /* the weights come from every 64th sample */
#define CP2_SHIFT 12
#define CP2_SUM   32000u        /* sum of a row's |W| at most: the sum of products stays in 32 bits */
#define CP2_LEVEL 229585u       /* 88 of 127, << CP2_SHIFT, over 1.57: a circle's radius by the mean of (|I| + |Q|) / 2 */

/* Once a block or less: small, the image has 6912 bytes */
#ifdef __clang__
#define CP2_SMALL __attribute__((noinline, minsize))
#else
#define CP2_SMALL __attribute__((noinline))
#endif

typedef struct {
    int64_t p[2], cr, ci;               /* smoothed power; antenna 1 times the conjugate of antenna 0 */
    uint32_t ma[2];                     /* smoothed: 64 times the mean of |I| + |Q| */
    int32_t ref, have;
    int32_t wr[2], wi[2];
    uint32_t peak, full, looked;        /* a run's raw samples, for the gain: the biggest |I| or |Q|, how many reach `top` */
    uint32_t top;
} cp_mrc2_t;

static CP2_SMALL void cp_mrc2_reset(cp_mrc2_t *m)
{
    volatile uint32_t *const z = (volatile uint32_t *)(void *)m;        /* no memset in the image */
    for (uint32_t i = 0u; i < sizeof *m / 4u; i++) z[i] = 0u;
}

static inline int32_t cp2_i(uint32_t w) { return (int16_t)(w & 0xffffu); }
static inline int32_t cp2_q(uint32_t w) { return (int16_t)(w >> 16); }
static inline uint32_t cp2_abs(int32_t v) { return (uint32_t)(v < 0 ? -v : v); }
static inline uint32_t cp2_bits(uint64_t v) { return v ? 64u - (uint32_t)__builtin_clzll(v) : 0u; }
/* v >> s where that fits 32 bits; the image has no library for the 64-bit one */
static inline int32_t cp2_asr(int64_t v, uint32_t s)
{
    const uint32_t lo = (uint32_t)v;
    const int32_t hi = (int32_t)((uint64_t)v >> 32);
    return s >= 32u ? hi >> (s - 32u) : s ? (int32_t)(lo >> s | (uint32_t)hi << (32u - s)) : (int32_t)lo;
}
static inline uint32_t cp2_pair(int32_t lo, int32_t hi) { return ((uint32_t)lo & 0xffffu) | (uint32_t)hi << 16; }

/* The weights of a block of n samples */
static CP2_SMALL void cp_mrc2_weights(cp_mrc2_t *m, const uint32_t *src, uint32_t n)
{
    int64_t p0 = 0, p1 = 0, cr = 0, ci = 0;
    uint32_t sum[2] = { 0u, 0u }, seen = 0u;
    for (uint32_t k = 0u; k < n; k += CP2_STEP, seen++) {
        const int32_t ai = cp2_i(src[2u * k]), aq = cp2_q(src[2u * k]), bi = cp2_i(src[2u * k + 1u]), bq = cp2_q(src[2u * k + 1u]);
        const uint32_t raw[4] = { cp2_abs(ai), cp2_abs(aq), cp2_abs(bi), cp2_abs(bq) };
        for (int j = 0; j < 4; j++) { if (raw[j] > m->peak) m->peak = raw[j]; m->full += raw[j] >= m->top; sum[j >> 1] += raw[j]; }
        p0 += (int64_t)ai * ai + (int64_t)aq * aq;
        p1 += (int64_t)bi * bi + (int64_t)bq * bq;
        cr += (int64_t)bi * ai + (int64_t)bq * aq;
        ci += (int64_t)bq * ai - (int64_t)bi * aq;
    }
    m->looked += 4u * seen;
    for (int a = 0; a < 2; a++) {
        const uint32_t now = sum[a] * 64u / seen;
        m->ma[a] = m->have ? (3u * m->ma[a] + now) >> 2 : now;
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
    const uint32_t bits = cp2_bits((uint64_t)top), sh = bits > 14u ? bits - 14u : 0u;
    m->wr[r] = cp2_asr(m->p[r], sh); m->wi[r] = 0;
    m->wr[o] = cp2_asr(m->cr, sh);   m->wi[o] = cp2_asr(wi, sh);
    if (m->wr[r] <= 0) { m->wr[r] = 1; m->wr[o] = m->wi[o] = 0; }

    /* ... and both so that the sum fills the bytes */
    const uint32_t s0 = cp2_abs(m->wr[0]) + cp2_abs(m->wi[0]), s1 = cp2_abs(m->wr[1]) + cp2_abs(m->wi[1]);
    const uint32_t ma0 = m->ma[0] >> 7, ma1 = m->ma[1] >> 7;    /* 15 bits at most */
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

typedef struct { uint32_t w[4]; int32_t b[2]; } cp_mrc2_ctx_t;  /* antenna 0 into I and Q, antenna 1 into I and Q; what is added: half a step */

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
 * peak; m->full of m->looked components reached `top`. */
static inline uint32_t cp_mrc2_run(cp_mrc2_t *m, const uint32_t *src, uint32_t n, uint32_t top, uint8_t *dst)
{
    m->peak = m->full = m->looked = 0u;
    m->top = top;
    for (uint32_t at = 0u; at < n; at += CP2_BLOCK) {
        const uint32_t len = n - at < CP2_BLOCK ? n - at : CP2_BLOCK;
        cp_mrc2_weights(m, src + 2u * at, len);
        const cp_mrc2_ctx_t c = { .w = { cp2_pair(m->wr[0], -m->wi[0]), cp2_pair(m->wi[0], m->wr[0]),
                                         cp2_pair(m->wr[1], -m->wi[1]), cp2_pair(m->wi[1], m->wr[1]) },
                                  .b = { 1 << (CP2_SHIFT - 1), 1 << (CP2_SHIFT - 1) } };
        cp_mrc2_block(src + 2u * at, dst + 2u * at, dst + 2u * (at + len), &c);
    }
    return m->peak;
}

#endif /* TG_ANALOG_CP_MRC2_H */
