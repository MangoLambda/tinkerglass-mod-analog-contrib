// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../view/fm_cvbs_demod.c"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

/* At an internal block boundary the click filters still need the first sample of
 * the next block. Compare a full viewer piece and fragments, including gaps
 * with a partially buffered group. Feed exactly the same phase trajectory. */
static void compare_stream(int filter, int invert)
{
    static fm_cvbs_demod_t phase, delta;
    static const unsigned sizes[] = {2048, 1, 15, 16, 17, 255, 256, 257, 997, 0, 2047, 4096};
    uint8_t ph[4096], fm[4096];
    fm_cvbs_init(&phase, 15360000u, 1);
    fm_cvbs_init(&delta, 15360000u, 1);
    phase.despike = delta.despike = filter;
    phase.invert_fm = delta.invert_fm = invert;
    uint32_t rng = 1234;
    for (unsigned call = 0; call < 360; call++) {
        const unsigned n = sizes[call % (sizeof sizes / sizeof *sizes)];
        if (call % 24 == 2) {
            unsigned missed = call == 2 ? 81 : 1700;
            CHECK(fm_cvbs_skip(&phase, missed) == fm_cvbs_skip(&delta, missed));
        }
        uint8_t last = phase.ph_pend_n ? phase.ph_pend[phase.ph_pend_n - 1] : phase.ph_prev;
        for (unsigned i = 0; i < n; i++) {
            rng = rng * 1664525u + 1013904223u;
            fm[i] = (uint8_t)(rng >> 24);
            ph[i] = (last = (uint8_t)(last + fm[i]));
        }
        const int a = fm_cvbs_process_phase8(&phase, ph, n);
        const int b = fm_cvbs_process_fm8(&delta, fm, n);
        CHECK(a == b);
        if (memcmp(&phase, &delta, sizeof phase)) {
            printf("FAIL filter=%d invert=%d call=%u size=%u pending=%d\n",
                   filter, invert, call, n, phase.ph_pend_n);
            fails++;
            return;
        }
    }
}

int main(void)
{
    static fm_cvbs_demod_t d1, d2;
    static uint8_t ph[4096], fm[4096];
    fm_cvbs_init(&d1, 15360000u, 1);
    fm_cvbs_init(&d2, 15360000u, 1);
    /* phase waveform: a drifting sawtooth-like angle; FM bytes are its first difference */
    uint8_t prev = 0;
    for (int i = 0; i < 4096; i++) {
        const double t = (double)i / 15360000.0;
        const double a = 2.0 * 3.141592653589793 * (900000.0 * t + 1000.0 * t * t);
        ph[i] = (uint8_t)(int)lrint(a / (2.0 * 3.141592653589793) * 256.0);
        fm[i] = (uint8_t)(ph[i] - prev);
        prev = ph[i];
    }
    int fields1 = 0, fields2 = 0;
    for (int off = 0; off < 4096; off += 256) {
        const int n = (4096 - off) < 256 ? (4096 - off) : 256;
        fields1 += fm_cvbs_process_phase8(&d1, ph + off, (uint32_t)n);
        fields2 += fm_cvbs_process_fm8(&d2, fm + off, (uint32_t)n);
        CHECK(fields1 == fields2);
    }
    CHECK(memcmp(&d1, &d2, sizeof d1) == 0);

    for (int filter = CVBS_CLICK_OFF; filter <= CVBS_CLICK_IMPULSES; filter++)
        for (int invert = 0; invert <= 1; invert++) compare_stream(filter, invert);
    if (fails) { printf("%d check(s) failed\n", fails); return 1; }
    printf("fm8: all checks passed\n");
    return 0;
}
