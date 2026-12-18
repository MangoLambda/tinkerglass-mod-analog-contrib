// SPDX-License-Identifier: AGPL-3.0-or-later
/* The N3's combining loop (hook/cp_mrc2.h, ARM assembly, the code that runs in the radio) against the same arithmetic in
 * plain C: odd lengths, the whole range of inputs and weights, nothing written past the end. Built for ARM without a C
 * library and run in qemu-arm: exit code 0 when every byte agrees. */
#include <stdint.h>
#include <stddef.h>
#include "../hook/cp_mrc2.h"

#if !defined(__ARM_FEATURE_DSP) || !__ARM_FEATURE_DSP
#error "this build has not got the assembly"
#endif

#define N 515
static uint32_t x = 88172645u;
static uint32_t rnd(void) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x; }
void *memset(void *d, int c, size_t n) { uint8_t *p = d; while (n--) *p++ = (uint8_t)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { uint8_t *p = d; const uint8_t *q = s; while (n--) *p++ = *q++; return d; }
static uint8_t byte(int32_t y) { y >>= CP2_SHIFT; return (uint8_t)(y > 127 ? 127 : y < -128 ? -128 : y); }
static int32_t small(uint32_t most) { return (int32_t)(rnd() % (2u * most + 1u)) - (int32_t)most; }
static void sys_exit(int code) { register int r0 __asm__("r0") = code; register int r7 __asm__("r7") = 1; __asm__ volatile("svc 0" :: "r"(r0), "r"(r7)); }
int main(void)
{
    static uint32_t ring[2 * N];
    static uint8_t out[2 * N + 8];
    uint32_t bad = 0;
    for (uint32_t t = 0; t < 3000u; t++) {
        const uint32_t n = rnd() % (N + 1u), shift = rnd() % 12u, at = 2u * (rnd() & 1u);
        for (int i = 0; i < 2 * N; i++) ring[i] = cp2_pair((int16_t)(rnd() >> 16) >> shift, (int16_t)(rnd() >> 16) >> shift);
        const int32_t wr[2] = { small(CP2_SUM / 4u), small(CP2_SUM / 4u) }, wi[2] = { small(CP2_SUM / 4u), small(CP2_SUM / 4u) };
        const cp_mrc2_ctx_t c = { .w = { cp2_pair(wr[0], -wi[0]), cp2_pair(wi[0], wr[0]), cp2_pair(wr[1], -wi[1]), cp2_pair(wi[1], wr[1]) },
                                  .b = { small(1u << 20), small(1u << 20) } };
        for (uint32_t i = 0; i < sizeof out; i++) out[i] = 0xa5;
        cp_mrc2_block(ring, out + at, out + at + 2u * n, &c);
        for (uint32_t k = 0; k < n; k++) {
            int32_t yi = c.b[0], yq = c.b[1];
            for (int a = 0; a < 2; a++) {
                const int32_t I = cp2_i(ring[2 * k + a]), Q = cp2_q(ring[2 * k + a]);
                yi += wr[a] * I - wi[a] * Q;
                yq += wr[a] * Q + wi[a] * I;
            }
            bad += out[at + 2 * k] != byte(yi) || out[at + 2 * k + 1] != byte(yq);
        }
        for (uint32_t i = at + 2 * n; i < sizeof out; i++) bad += out[i] != 0xa5;
        if (at) bad += out[0] != 0xa5 || out[1] != 0xa5;
    }
    return bad != 0;
}
void _start(void) { sys_exit(main()); for (;;) { } }
