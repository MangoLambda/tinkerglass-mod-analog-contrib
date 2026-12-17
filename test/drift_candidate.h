// SPDX-License-Identifier: AGPL-3.0-or-later
// Replay experiment only. Never write corrected samples back to the line history:
// one false match could otherwise repeat vertically through the rest of a field.
#ifndef ANALOG_DRIFT_CANDIDATE_H
#define ANALOG_DRIFT_CANDIDATE_H
#include "../view/dropout.h"
#include <stdlib.h>

static void replace_span(const dropout_t *s, uint8_t *out, unsigned count, uint64_t pos,
                         unsigned back, unsigned frac) {
    const unsigned mask = sizeof s->ring - 1;
    for (unsigned j = 0; j < count; j++) {
        const int a = (int8_t)s->ring[(pos+j-back) & mask];
        const int b = (int8_t)s->ring[(pos+j-back-1) & mask];
        out[j] = (uint8_t)((a * (int)(256-frac) + b * (int)frac + 128) >> 8);
    }
}

// Real detail can have the same spacing as a short run of phase clicks.
// Seek evidence at this part of the preceding millisecond periods. Multiple
// blocks from a single event still contribute just one vote.
#define VOTE_MS 8u
typedef struct {
    uint32_t recent[VOTE_MS];
    uint64_t epoch;
} phase_votes_t;

typedef struct {
    phase_votes_t clicks, blanks;
} drift_history_t;

static int recurring(phase_votes_t *h, uint64_t pos) {
    const unsigned period = DROPOUT_RATE / 1000u;
    const uint64_t epoch = pos / period;
    if (epoch < h->epoch || epoch - h->epoch >= VOTE_MS) {
        memset(h, 0, sizeof *h);
        h->epoch = epoch;
    }
    while (h->epoch < epoch) h->recent[++h->epoch % VOTE_MS] = 0;
    const unsigned bin = (unsigned)(pos % period) * 32u / period;
    const uint32_t bit = 1u << bin;
    // The last bin is adjacent to the first across the millisecond boundary.
    const uint32_t nearby = bit | (bit << 1) | (bit >> 1) | (bit << 31) | (bit >> 31);
    h->recent[epoch % VOTE_MS] |= bit;
    int votes = 0;
    for (unsigned i = 0; i < VOTE_MS; i++) votes += !!(nearby & h->recent[i]);
    return votes >= 3;
}

static unsigned drift_candidate(drift_history_t *history, const dropout_t *s, uint8_t *fm, unsigned n, float period) {
    if (!s->height || s->doc.pos == n) memset(history, 0, sizeof *history);
    if (!s->height || n > s->doc.pos) return 0;
    const unsigned line = (unsigned)(period + 0.5f);
    const unsigned delay = (unsigned)(period * (s->height == 288 ? 4 : 2) * 256 + 0.5f);
    const unsigned back = delay >> 8, frac = delay & 255;
    const unsigned mask = sizeof s->ring - 1;
    unsigned changed = 0;
    for (unsigned k = 0; k + 16 <= n; k += 16) {
        const uint64_t pos = s->doc.pos - n + k;
        if (pos < back + 2) continue;
        // In the December 16 recordings the phase clicks recur every 4–5 samples.
        // Require a train of edges, then corroborate it against two preceding lines.
        unsigned edges = 0, prev = 0, spaced = 0;
        for (unsigned j = 1; j < 16; j++) {
            const int delta = (int8_t)(fm[k+j] - fm[k+j-1]);
            if (abs(delta) <= 32) continue;
            if (prev && j - prev >= 4 && j - prev <= 6) spaced++;
            if (delta < 0) prev = j;
            edges++;
        }
        if (edges < 4 || !spaced) continue;
        // Adjacent dark samples can be genuine stripes. Only count isolated
        // downward clicks amongst samples sitting above the reference line.
        unsigned hits = 0, agree = 0, high = 0, low = 0;
        for (unsigned j = 0; j < 16; j++) {
            const int a = (int8_t)fm[k+j];
            const int b = (int8_t)s->ring[(pos+j-line) & mask];
            const int c = (int8_t)s->ring[(pos+j-2*line) & mask];
            if (abs(b-c) > 10) continue;
            agree++;
            const int delta = (int8_t)(a-b);
            high += delta > 10 && delta < 36;
            if (delta < -44 && j > 0 && j < 15) {
                const int left = (int8_t)(fm[k+j-1] - b);
                const int right = (int8_t)(fm[k+j+1] - b);
                low += left > -10 && right > -10;
            }
            hits += abs(delta) > 20;
        }
        if (agree < 12 || hits < 3 || high < 5 || low < 2) continue;
        if (!recurring(&history->clicks, pos)) continue;
        replace_span(s, fm+k, 16, pos, back, frac);
        changed += 16;
    }
    // Busy pictures can keep the fixed filter from learning a window.
    // Only treat a flat zero run as blanking when both boundary spikes
    // are visible in this piece. Never extend across missing samples.
    for (unsigned i = 1; i + 26 < n; i++) {
        if (fm[i] || abs((int8_t)fm[i-1]) < 64) continue;
        unsigned end = i + 1;
        while (end < n && !fm[end]) end++;
        const uint64_t pos = s->doc.pos - n + i - 1;
        if (end < n && end-i >= 26 && end-i <= 34 &&
            abs((int8_t)fm[end]) >= 64 && pos >= back + 2 && recurring(&history->blanks, pos)) {
            const unsigned width = end-i+2;
            replace_span(s, fm+i-1, width, pos, back, frac);
            changed += width;
        }
        i = end;
    }
    return changed;
}
#endif
