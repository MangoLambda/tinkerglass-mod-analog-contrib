// SPDX-License-Identifier: AGPL-3.0-or-later
// Offline A/B comparison for 15.36 MSPS BBD1 recordings. No radio or display code.
#include "../view/fm_cvbs_demod.c"
#include "drift_candidate.h"
#include <stdio.h>
#include <sys/mman.h>
#include <sys/stat.h>

static fm_cvbs_demod_t dec;
static dropout_t filter;
static drift_history_t history;
typedef struct { uint64_t runs, pixels, extra, missing; unsigned fields, scored; } score_t;

static void score_field(score_t *s) {
    if (++s->fields <= 20) return; // allow the filter to learn and sync to settle
    s->scored++;
    for (int y = 5; y < dec.out_h - 5; y++) {
        int last = 0;
        for (int x = 0; x < CVBS_OUT_W; x++) {
            const int u = dec.out_y[y-1][x], v = dec.out_y[y+1][x];
            const int bad = abs(u-v) < 12 && abs(dec.out_y[y][x] - (u+v)/2) > 30;
            s->runs += bad && !last;
            s->pixels += bad;
            last = bad;
        }
    }
}

static void feed(score_t *s, const uint8_t *data, size_t len, int mode) {
    uint8_t buf[DROPOUT_PIECE_MAX];
    while (len) {
        unsigned n = len > sizeof buf ? sizeof buf : (unsigned)len;
        memcpy(buf, data, n);
        if (mode) {
            dropout_piece(&filter, buf, n, dec.hsync_locked ? dec.out_h : 0, dec.p_est);
            if (mode == 2) s->extra += drift_candidate(&history, &filter, buf, n, dec.p_est);
        }
        if (fm_cvbs_process_fm8(&dec, buf, n)) score_field(s);
        data += n;
        len -= n;
    }
}

static int replay(const uint8_t *data, size_t len, int mode) {
    static const char *const label[] = { "off", "fixed", "candidate" };
    score_t s = {0};
    fm_cvbs_init(&dec, DROPOUT_RATE, 1);
    dec.despike = CVBS_CLICK_IMPULSES;
    dec.steady_black = dec.flywheel = 1;
    dropout_begin(&filter, 1, 1, mode);
    // BBD1 marks missing samples by runs of either extreme. Scan before splitting
    // into decoder pieces so a run spanning a piece boundary is still one gap.
    size_t start = 0;
    for (size_t i = 0; i < len;) {
        if (data[i] != 0x7f && data[i] != 0x80) { i++; continue; }
        size_t j = i + 1;
        while (j < len && (data[j] == 0x7f || data[j] == 0x80)) j++;
        if (j - i >= 256) {
            feed(&s, data + start, i - start, mode);
            s.missing += j-i;
            for (size_t left = j-i; left;) {
                unsigned n = left > DROPOUT_RATE ? DROPOUT_RATE : (unsigned)left;
                fm_cvbs_skip(&dec, n);
                left -= n;
            }
            dropout_begin(&filter, 1, 1, mode);
            start = j;
        }
        i = j;
    }
    feed(&s, data + start, len - start, mode);
    if (!s.scored || !dec.line_ctr) {
        fprintf(stderr, "Insufficient decoded fields for comparison\n");
        return 1;
    }
    printf("  %-10s %7u %10.2f %10.2f %8.2f%% %12llu %12llu\n", label[mode], s.scored,
           (double)s.runs / s.scored, (double)s.pixels / s.scored,
           100.0 * dec.hsync_on_time / dec.line_ctr, (unsigned long long)s.missing, (unsigned long long)s.extra);
    return 0;
}

static uint32_t le32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}

static int compare(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return 1; }
    struct stat st;
    uint8_t h[40];
    if (fstat(fileno(f), &st) || !S_ISREG(st.st_mode) || fread(h, 1, sizeof h, f) != sizeof h ||
        memcmp(h, "BBD1", 4) || le32(h+4) != 1) {
        fprintf(stderr, "%s: expected a BBD1 version 1 recording\n", path);
        fclose(f);
        return 1;
    }
    uint64_t bytes = le32(h+8) | ((uint64_t)le32(h+12) << 32);
    uint64_t offset = sizeof h + 24ull * le32(h+24);
    if (!bytes || offset > (uint64_t)st.st_size || bytes != (uint64_t)st.st_size - offset ||
        (uint64_t)st.st_size > SIZE_MAX) {
        fprintf(stderr, "%s: inconsistent BBD1 length or event count\n", path);
        fclose(f);
        return 1;
    }
    size_t len = (size_t)st.st_size;
    void *map = mmap(NULL, len, PROT_READ, MAP_PRIVATE, fileno(f), 0);
    fclose(f);
    if (map == MAP_FAILED) { perror(path); return 1; }
    puts(path);
    puts("  filter      fields       runs     pixels   on time     gap bytes    extra FM8");
    int rc = 0;
    for (int mode = 0; mode < 3; mode++) rc |= replay((const uint8_t *)map + offset, (size_t)bytes, mode);
    munmap(map, len);
    return rc;
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    int rc = 0;
    for (int i = 1; i < argc; i++) rc |= compare(argv[i]);
    return rc;
}
