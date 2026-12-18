// SPDX-License-Identifier: AGPL-3.0-or-later
/* Known-reference FM8 stress test. No timing recovery in this test: give the
 * filters the exact line period so sync errors cannot masquerade as repairs. */
#include "drift_candidate.h"
#include <math.h>
#include <stdio.h>

#define MS (DROPOUT_RATE / 1000u)
#define DURATION 800u
static dropout_t state;

typedef struct {
    uint64_t error, clean_changed, damaged, improved, worsened;
} stats_t;

static void score(stats_t *s, int ref, int input, int out) {
    const int before = abs((int8_t)(input - ref)), after = abs((int8_t)(out - ref));
    s->error += after;
    s->clean_changed += before == 0 && after != 0;
    s->damaged += before != 0;
    s->improved += after < before;
    s->worsened += after > before;
}

/* Moving high-contrast bars over a grey field. Alternate fine detail, flat
 * lines and saturated chroma so one line sometimes differs from both above. */
static int sample(unsigned i, double period, int pal) {
    const unsigned line = (unsigned)(i / period);
    const double x = i - line * period;
    const unsigned field = (unsigned)(2.0 * i / (period * (pal ? 625 : 525)));
    const unsigned row = (unsigned)((i - 0.5 * field * period * (pal ? 625 : 525)) / period);
    if (x < 72) return -56;
    if (x < 162 || x > 950 || row < 20) return -22;
    const unsigned col = (unsigned)x + field * 9;
    if (row < 100) return ((col / 60) & 1) ? 45 : -20;
    if (row == 100) return col % 5 ? 58 : -22;
    if (row < 150 && row % 5 == 0) return (col % 5 < (row % 10 ? 2 : 1)) ? 58 : -22;
    if (row < 200 && row % 4 == 0) {
        const double phase = 6.283185307179586 * (pal ? 4433618.75 : 315e6 / 88) * i / DROPOUT_RATE;
        return 13 + (int)lround(27 * cos(phase) + (pal && (line & 1) ? -16 : 16) * sin(phase));
    }
    return 13;
}

/* Reproducible 116-sample click clusters with a wandering onset, and flat
 * 32-sample blanks. These fixtures are not models of the radio hardware. */
static int degrade(unsigned i, int clean, int mode) {
    const unsigned ms = i / MS, pos = i % MS;
    if (mode == 1 && pos >= 10438 && pos < 10470)
        return pos == 10438 || pos == 10469 ? -100 : 0;
    const unsigned start = 11000 + ((ms * 2654435761u) >> 22) % 800;
    if (mode == 2 && pos >= start && pos < start + 116)
        return (int8_t)(clean + ((pos-start) % 5 ? 20 : -62));
    return clean;
}

static int run(int pal, int mode, unsigned chunk) {
    const double period = DROPOUT_RATE / (pal ? 15625.0 : 15734.2657);
    drift_history_t history = {0};
    stats_t stats[3] = {{0}};
    uint8_t ref[DROPOUT_PIECE_MAX], raw[DROPOUT_PIECE_MAX], buf[DROPOUT_PIECE_MAX];
    dropout_begin(&state, 1, 1, 1);
    for (unsigned i = 0; i < DURATION * MS;) {
        unsigned n = DURATION * MS - i;
        if (n > chunk) n = chunk;
        for (unsigned j = 0; j < n; j++) {
            const int clean = sample(i+j, period, pal);
            ref[j] = (uint8_t)clean;
            raw[j] = (uint8_t)degrade(i+j, clean, mode);
        }
        memcpy(buf, raw, n);
        dropout_piece(&state, buf, n, pal ? 288 : 240, (float)period);
        for (unsigned j = 0; j < n; j++) {
            score(&stats[0], ref[j], raw[j], raw[j]);
            score(&stats[1], ref[j], raw[j], buf[j]);
        }
        drift_candidate(&history, &state, buf, n, (float)period);
        for (unsigned j = 0; j < n; j++) score(&stats[2], ref[j], raw[j], buf[j]);
        i += n;
    }
    const char *const modes[] = { "clean", "blank", "drift" };
    printf("%s %-5s %4u | error %llu -> %llu -> %llu | clean edits %llu -> %llu | helped %llu hurt %llu\n",
        pal ? "PAL " : "NTSC", modes[mode], chunk,
        (unsigned long long)stats[0].error, (unsigned long long)stats[1].error, (unsigned long long)stats[2].error,
        (unsigned long long)stats[1].clean_changed, (unsigned long long)stats[2].clean_changed,
        (unsigned long long)stats[2].improved, (unsigned long long)stats[2].worsened);
    // These are fixture budgets, not picture quality claims. Reject erasing
    // any clean detail, and reject trading large collateral damage for repairs.
    if (mode == 0) return stats[1].error != 0 || stats[2].error != 0;
    return stats[0].damaged == 0 || stats[2].error * 2 >= stats[0].error ||
           stats[2].clean_changed * 20 > stats[0].damaged ||
           stats[2].improved <= stats[2].worsened;
}

int main(void) {
    int fail = 0;
    for (int pal = 0; pal < 2; pal++)
        for (int mode = 0; mode < 3; mode++)
            for (int i = 0; i < 2; i++)
                fail |= run(pal, mode, i ? 997 : DROPOUT_PIECE_MAX);
    return fail;
}
