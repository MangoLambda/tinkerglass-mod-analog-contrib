// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../view/fm_cvbs_demod.c"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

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
    CHECK(d2.fm8_phase == d1.ph_prev);
    /* every state field before the FM8 accumulator is identical */
    CHECK(memcmp(&d1, &d2, offsetof(fm_cvbs_demod_t, fm8_phase)) == 0);

    if (fails) { printf("%d check(s) failed\n", fails); return 1; }
    printf("fm8: all checks passed\n");
    return 0;
}
