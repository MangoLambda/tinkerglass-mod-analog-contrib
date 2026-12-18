// SPDX-License-Identifier: AGPL-3.0-or-later
/* Viewer-side history for N3 FM8. Only the decoder thread owns this state. */
#ifndef ANALOG_DROPOUT_H
#define ANALOG_DROPOUT_H
#include "cvbs_doc.h"
#include <string.h>

#define DROPOUT_PIECE_MAX 2048u
#define DROPOUT_RATE (DOC_PERIOD_MAX * 1000u)

typedef struct {
    cvbs_doc_t doc;
    uint8_t ring[16384]; /* four PAL lines of history plus a decoder piece */
    uint32_t run;
    int height;          /* zero until locked */
} dropout_t;

/* A new stream or a gap invalidates the phase of the millisecond pulse train.
 * Invalidating the height is enough: the next locked piece starts at sample 0. */
static inline void dropout_begin(dropout_t *s, uint32_t run, int gap, int active)
{
    if (gap || !active || s->run != run) s->height = 0;
    s->run = run;
}

/* Samples are signed FM differences. Never feed concealed samples into signal
 * quality estimates. The input is a private decoder piece of at most 2048 bytes. */
static inline void dropout_piece(dropout_t *s, uint8_t *fm, unsigned n, int height, float period)
{
    if ((height != 240 && height != 288) || !(period >= 950 && period <= 1010) || n > DROPOUT_PIECE_MAX) {
        s->height = 0;
        return;
    }
    if (s->height != height) {
        cvbs_doc_reset(&s->doc, DROPOUT_RATE);
        s->height = height;
    }
    const unsigned mask = sizeof s->ring - 1;
    const unsigned off = (unsigned)s->doc.pos & mask;
    const unsigned first = n < sizeof s->ring - off ? n : (unsigned)sizeof s->ring - off;
    memcpy(s->ring + off, fm, first);
    if (n > first) memcpy(s->ring, fm + first, n - first);
    const uint64_t before = s->doc.patched;
    cvbs_doc_run(&s->doc, s->ring, mask, s->doc.pos + n, 0,
                 (uint32_t)(period * 256 + 0.5f), height == 288 ? 4 : 2);
    if (before != s->doc.patched) {
        memcpy(fm, s->ring + off, first);
        if (n > first) memcpy(fm + first, s->ring, n - first);
    }
}
#endif
