// SPDX-License-Identifier: AGPL-3.0-or-later
#define main replay_main
#include "video_replay.c"
#undef main
#include <assert.h>

int main(int argc, char **argv) {
    if (argc > 1) return replay_main(argc, argv);
    drift_history_t history = {0};
    const unsigned ms = DROPOUT_RATE / 1000u;
    phase_votes_t votes = {0};
    assert(!recurring(&votes, ms-4));
    assert(!recurring(&votes, ms-1));             // one event, one vote
    assert(!recurring(&votes, ms+1));
    assert(!recurring(&votes, 2*ms+ms/2));       // unrelated phase
    assert(recurring(&votes, 2*ms+ms-2));
    assert(!recurring(&votes, 20*ms));           // old votes expire
    static dropout_t s;
    uint8_t block[256], original[256];
    for (int h = 240; h <= 288; h += 48) {
        memset(&history, 0, sizeof history);
        dropout_begin(&s, 1, 1, 1);
        for (int i = 0; i < 24; i++) {
            memset(block, -50, sizeof block);
            dropout_piece(&s, block, sizeof block, h, 980);
        }
        // A single strong edge can be real detail. So can colour on repeated lines.
        memset(block, -50, sizeof block);
        memset(block + 31, 10, 140);
        memcpy(original, block, sizeof block);
        assert(!drift_candidate(&history, &s, block, sizeof block, 980));
        assert(!memcmp(block, original, sizeof block));
        for (unsigned i = 0; i < sizeof block; i++) block[i] = (uint8_t)(i % 5 ? -30 : -112);
        memcpy(original, block, sizeof block);
        const unsigned pos = (unsigned)s.doc.pos - sizeof block;
        for (unsigned i = 0; i < sizeof block; i++) s.ring[pos+i-980] = block[i];
        assert(!drift_candidate(&history, &s, block, sizeof block, 980));
        assert(!memcmp(block, original, sizeof block));
        memset(s.ring + pos - 980, -50, sizeof block);
        // An isolated patch of detail is not evidence of periodic damage.
        assert(!drift_candidate(&history, &s, block, sizeof block, 980));
        assert(!memcmp(block, original, sizeof block));
        for (int i = 0; i < 2; i++) {
            for (unsigned j = 0; j < ms; j += sizeof block) {
                memset(block, -50, sizeof block);
                dropout_piece(&s, block, sizeof block, h, 980);
            }
            memcpy(block, original, sizeof block);
            if (!i) assert(!drift_candidate(&history, &s, block, sizeof block, 980));
        }
        static dropout_t saved;
        memcpy(&saved, &s, sizeof s);
        assert(drift_candidate(&history, &s, block, sizeof block, 980) >= 128);
        assert(!memcmp(&s, &saved, sizeof s));
        for (unsigned i = 0; i < sizeof block; i++)
            assert(block[i] == original[i] || (int8_t)block[i] == -50);
    }
    return 0;
}
