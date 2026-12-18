// SPDX-License-Identifier: AGPL-3.0-or-later
/* View-side packets for the N3 CP offload AP commands (N3CP_CMD_JOB / N3CP_CMD_STATUS). */
#ifndef ANALOG_VIEW_N3CP_H
#define ANALOG_VIEW_N3CP_H

#include <stddef.h>
#include <stdint.h>
#include "../hook/n3cp_ap.h"

typedef struct { uint32_t magic, cmd, a[4]; } n3cp_req_t;
typedef struct { uint32_t magic, cmd, status, len; } n3cp_rsp_t;
typedef struct {
    uint32_t done_seq, out_nbytes, out_mean_abs, out_mrc_diag;
    uint32_t last_cycles, status, cycles, tag;
} n3cp_job_res_t;

/** Request buffer for a CP job: 24-byte req_t followed by n_samps (28 bytes). Returns 28. */
static inline size_t n3cp_build_job(uint8_t buf[28], uint32_t op, uint32_t flags, uint32_t src, uint32_t dst, uint32_t n_samps)
{
    const n3cp_req_t q = { N3CP_REQ_MAGIC, N3CP_CMD_JOB, { op, flags, src, dst } };
    uint8_t *p = buf;
    const uint8_t *s = (const uint8_t *)&q;
    for (size_t i = 0; i < sizeof q; i++) p[i] = s[i];
    for (size_t i = 0; i < 4; i++) p[sizeof q + i] = (uint8_t)(n_samps >> (8 * i));
    return sizeof q + 4;
}

/** Parse a job response header and its 8-word result payload from a contiguous buffer. */
static inline int n3cp_parse_job_rsp(const uint8_t *buf, size_t len, n3cp_job_res_t *out)
{
    if (len < sizeof(n3cp_rsp_t) + 8u * 4u) return -1;
    n3cp_rsp_t r;
    uint8_t *rp = (uint8_t *)&r;
    for (size_t i = 0; i < sizeof r; i++) rp[i] = buf[i];
    if (r.magic != N3CP_REQ_MAGIC || r.cmd != N3CP_CMD_JOB) return -1;
    const uint32_t *w = (const uint32_t *)(const void *)(buf + sizeof r);
    out->done_seq = w[0]; out->out_nbytes = w[1]; out->out_mean_abs = w[2]; out->out_mrc_diag = w[3];
    out->last_cycles = w[4]; out->status = w[5]; out->cycles = w[6]; out->tag = w[7];
    return r.status == 0u ? 0 : -1;
}

#endif /* ANALOG_VIEW_N3CP_H */
