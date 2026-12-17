// SPDX-License-Identifier: AGPL-3.0-or-later
/* Exercise the viewer's queue without starting any device threads. */
#define main analog_view_main
#include "../view/view.c"
#undef main

int main(void) {
    block_t *b = &C.b[0];
    b->n = 1024;
    b->ant = 1;
    b->fm8 = 1;
    uint8_t fm[1024], phase[1024];
    uint8_t angle = 0;
    for (int i = 0; i < b->n; i++) {
        fm[i] = (uint8_t)(i % 5 ? -8 : 93);
        angle = (uint8_t)(angle + fm[i]);
        phase[i] = angle;
    }
    memcpy(b->ph, fm, sizeof fm);
    block_done(b, 123);
    if (C.wr != 1 || b->t_us != 123 || memcmp(b->ph, fm, sizeof fm)) {
        fprintf(stderr, "FM8 bytes changed during phase cleanup\n");
        return 1;
    }
    noise(b->ph, b->n, b->fm8);
    if (V.steps != sizeof fm || !V.jumps || V.jumps != noise_steps(phase, b->n)) {
        fprintf(stderr, "FM8 noise counters differ from equivalent phase samples\n");
        return 1;
    }
    V.steps = V.jumps = 0;
    memset(fm, -12, sizeof fm);
    noise(fm, sizeof fm, 1);
    if (V.steps != sizeof fm || V.jumps) return 1;
    block_t *next = &C.b[1];
    next->n = sizeof phase;
    next->ant = 2;
    memcpy(next->ph, phase, sizeof phase);
    block_done(next, 124);
    if (C.wr != 2 || C.count != 1 || memcmp(next->ph, phase, sizeof phase)) {
        fprintf(stderr, "phase input inherited FM8 state\n");
        return 1;
    }
    return 0;
}
uint64_t now_us(void) { return 123; }
