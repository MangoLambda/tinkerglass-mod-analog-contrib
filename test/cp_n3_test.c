// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../hook/cp_offload_n3.h"
#include "../hook/cp_n3_dc.h"
#include <math.h>
#include <stdio.h>

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static void fill_circle(uint32_t *buf, uint32_t n, uint32_t stride, double oi, double oq, double r, double start, double span)
{
    for (uint32_t k = 0; k < n; k++) {
        const double a = start + span * (double)k / (double)n;
        const int32_t vi = (int32_t)lrint(oi + r * cos(a));
        const int32_t vq = (int32_t)lrint(oq + r * sin(a));
        buf[k * stride] = ((uint32_t)(uint16_t)(int16_t)vi) | ((uint32_t)(uint16_t)(int16_t)vq << 16);
        for (uint32_t s = 1; s < stride; s++) buf[k * stride + s] = 0;
    }
}

int main(void)
{
    static uint32_t buf[1024 * 2];
    int32_t dci = 0, dcq = 0;
    uint32_t ma = 0;
    // cold seed on a full circle around (40, -25), radius 600, stride 2
    fill_circle(buf, 512, 2, 40, -25, 600, 0, 6.283185307179586);
    uint32_t packed = n3cp_update_dc(buf, 2, 512, &dci, &dcq, &ma, 1);
    const int32_t hi = (int16_t)(packed & 0xffffu), hq = (int16_t)(packed >> 16);
    CHECK(hi >= 35 && hi <= 45);
    CHECK(hq >= -30 && hq <= -20);
    CHECK(ma >= 300 && ma <= 460);
    CHECK((dci >> 10) == hi && (dcq >> 10) == hq);

    // full circle around (200, 100): warm update moves 1/16 of the way
    const int32_t dci0 = dci;
    fill_circle(buf, 512, 2, 200, 100, 600, 0, 6.283185307179586);
    n3cp_update_dc(buf, 2, 512, &dci, &dcq, &ma, 0);
    CHECK(dci > dci0); // moved
    CHECK((dci >> 10) > hi && (dci >> 10) < 200);
    CHECK((dcq >> 10) > hq && (dcq >> 10) < 100);

    // short arc (span 20 deg): warm update leaves DC where it was
    const int32_t dci1 = dci, dcq1 = dcq;
    fill_circle(buf, 512, 2, 200, 100, 600, 0, 0.35);
    n3cp_update_dc(buf, 2, 512, &dci, &dcq, &ma, 0);
    CHECK(dci == dci1 && dcq == dcq1);

    // ABI constants and control block layout
    CHECK(CP_CTRL_MAGIC == 0x31485043u && CP_READY_MAGIC == 0x59445243u);
    CHECK(CP_OP_NOP == 0u && CP_OP_BENCH == 1u && CP_OP_DEMOD_15M == 2u && CP_OP_DEMOD_7M_BW == 3u && CP_OP_RESET_STATE == 4u);
    CHECK(CP_FLG_DUAL_MRC == (1u << 0) && CP_FLG_DUP2 == (1u << 1) && CP_FLG_SEED_DC == (1u << 6));
    CHECK(offsetof(cp_ctrl_t, cp_ready) == 0x00 && offsetof(cp_ctrl_t, done_seq) == 0x1c);
    CHECK(offsetof(cp_ctrl_t, magic) == 0x50 && offsetof(cp_ctrl_t, req_seq) == 0x54 && offsetof(cp_ctrl_t, op) == 0x58);
    CHECK(offsetof(cp_ctrl_t, src_addr) == 0x60 && offsetof(cp_ctrl_t, dst_addr) == 0x64 && offsetof(cp_ctrl_t, n_samps) == 0x68);
    CHECK(offsetof(cp_ctrl_t, active_hint) == 0x7c && offsetof(cp_ctrl_t, n_seg) == 0x80 && offsetof(cp_ctrl_t, seg) == 0x88);
    CHECK(sizeof(cp_ctrl_t) <= 0x1000);

    if (fails) { printf("%d check(s) failed\n", fails); return 1; }
    printf("cp_n3: all checks passed\n");
    return 0;
}
