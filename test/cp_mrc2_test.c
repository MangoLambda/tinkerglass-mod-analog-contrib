// SPDX-License-Identifier: GPL-3.0-or-later
/* The N3's two antennas into 8-bit I/Q (hook/cp_mrc2.h): what the combining gains, what the offset's steps, a weak and a
 * loud signal and a dead antenna cost. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../hook/cp_mrc2.h"

#define N     (15360 * 8)
#define LINE  976
#define TWO_PI 6.283185307179586
static uint32_t rs;
static double uni(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs / 4294967296.0; }
static double gauss(void) { double s = -6.0; for (int i = 0; i < 12; i++) s += uni(); return s; }
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint32_t two[N * 2];
static uint8_t out[N * 2];
static double truth[N];

/* Antenna a: `h[a]` times the signal turned by `turn`, an offset that steps as the receiver's does, noise `nse` */
static void signal_make(double level0, double level1, double turn, double nse, double step, int pulses)
{
    const double h[2] = { level0, level1 };
    double ph = 1.0, sx[2] = { 0, 0 }, sy[2] = { 0, 0 };
    rs = 4242u;
    for (int k = 0; k < N; k++) {
        const int ms = k % 15360;
        if (ms == 32 || ms == 4685)
            for (int a = 0; a < 2; a++) { const double t = uni() * TWO_PI; sx[a] = step * cos(t); sy[a] = step * sin(t); }
        const int x = k % LINE;
        ph += (x < 72 ? -0.5 : 0.25 * sin(k * 0.011) + 0.1) * 1.0;
        truth[k] = ph;
        for (int a = 0; a < 2; a++) {
            double i = 20 + sx[a] + h[a] * cos(ph + a * turn) + nse * gauss(), q = -15 + sy[a] + h[a] * sin(ph + a * turn) + nse * gauss();
            if (pulses && ms < 32) { i = 6 * h[a]; q = 5 * h[a]; }
            two[2 * k + a] = (uint32_t)(uint16_t)(int16_t)lround(i) | (uint32_t)(uint16_t)(int16_t)lround(q) << 16;
        }
    }
}

/* rms error of the phase steps, in turns / 256: what the picture is made of */
static double steps_rms(int pulses, unsigned span)
{
    static cp_mrc2_t m;
    memset(&m, 0x55, sizeof m);
    cp_mrc2_reset(&m);
    for (unsigned at = 0; at < N; at += span) cp_mrc2_run(&m, two + 2 * at, N - at < span ? N - at : span, 1536, out + 2 * at);
    double s = 0, was = 0; unsigned n = 0;
    for (unsigned k = 0; k < N; k++) {
        const double e = remainder(atan2((int8_t)out[2 * k + 1], (int8_t)out[2 * k]) - truth[k], TWO_PI), d = remainder(e - was, TWO_PI);
        was = e;
        if (k < 8192 || (pulses && k % 15360 < 40)) continue;
        s += d * d; n++;
    }
    return sqrt(s / n) * 256 / TWO_PI;
}

int main(void)
{
    /* steps of the phase of a signal in white noise: sqrt(2) nse / level, over sqrt(2) for two equal antennas */
    const double lsb = 256 / TWO_PI;
    signal_make(600, 600, 2.1, 30, 0, 0);
    const double both = steps_rms(0, 8176), ideal = 30.0 / 600 * lsb;
    printf("two equal: %.3f, ideal %.3f\n", both, ideal);
    CHECK(both < ideal * 1.06, "combining loses %.2f dB", 20 * log10(both / ideal));
    const double odd = steps_rms(0, 5003);
    CHECK(fabs(odd - both) < 0.05 * both, "frames of an odd length: %.3f for %.3f", odd, both);

    signal_make(600, 0, 0, 30, 0, 0);
    const double alone = steps_rms(0, 8176);
    signal_make(0, 600, 0, 30, 0, 0);
    const double other = steps_rms(0, 8176);
    printf("one dead: %.3f %.3f, ideal %.3f\n", alone, other, ideal * sqrt(2));
    CHECK(alone < ideal * sqrt(2) * 1.08 && other < ideal * sqrt(2) * 1.08, "a dead antenna costs: %.3f %.3f", alone, other);

    signal_make(16, 16, 1.0, 1.5, 0, 0);
    const double weak = steps_rms(0, 8176), weak_ideal = hypot(1.5, 0.289) / 16 * lsb;
    printf("weak: %.3f, ideal %.3f\n", weak, weak_ideal);
    CHECK(weak < weak_ideal * 1.12, "a weak signal loses %.2f dB", 20 * log10(weak / weak_ideal));

    signal_make(9000, 9000, 1.0, 450, 0, 0);
    const double loud = steps_rms(0, 8176);
    printf("loud: %.3f\n", loud);
    CHECK(loud < ideal * 1.06, "a loud signal: %.3f", loud);

    signal_make(600, 400, 2.1, 30, 120, 1);
    const double stepped = steps_rms(1, 8176), unequal = sqrt(2) * 30 / hypot(600, 400) * lsb;
    printf("offset steps and pulses: %.3f, without %.3f\n", stepped, unequal);
    CHECK(stepped < unequal * 1.06, "offset steps cost %.2f dB", 20 * log10(stepped / unequal));

    /* the peak and what reaches the top, without the blanking pulses */
    static cp_mrc2_t g;
    cp_mrc2_reset(&g);
    uint32_t pk = 0;
    for (unsigned at = 0; at + 8176 <= N; at += 8176) pk = cp_mrc2_run(&g, two + 2 * at, 8176, 700, out);
    CHECK(pk > 600 && pk < 900 && g.full > 0 && g.full < g.looked / 4, "peak %u, %u of %u", pk, g.full, g.looked);

    /* nothing wraps at full scale, whatever the weights were before */
    signal_make(10, 10, 0, 1, 0, 0);
    static cp_mrc2_t m;
    cp_mrc2_reset(&m);
    cp_mrc2_run(&m, two, 8176, 1536, out);
    for (int a = 0; a < 2; a++) CHECK(abs(m.wr[a]) + abs(m.wi[a]) <= (int)CP2_SUM, "weights %d %d", m.wr[a], m.wi[a]);
    CHECK(abs(m.wr[0]) + abs(m.wi[0]) + abs(m.wr[1]) + abs(m.wi[1]) <= (int)CP2_SUM + 4, "weights too big");
    cp_mrc2_ctx_t c = { .w = { cp2_pair(m.wr[0], -m.wi[0]), cp2_pair(m.wi[0], m.wr[0]), cp2_pair(m.wr[1], -m.wi[1]), cp2_pair(m.wi[1], m.wr[1]) }, .b = { 2048, 2048 } };
    const uint32_t full[2] = { 0x7fff7fffu, 0x7fff7fffu };
    cp_mrc2_block(full, out, out + 2, &c);
    const double want = 32767.0 * (m.wr[0] - m.wi[0] + m.wr[1] - m.wi[1]);
    CHECK((int8_t)out[0] == (want > 0 ? 127 : -128), "wrapped: %d for %.0f", (int8_t)out[0], want);
    return fails != 0;
}
