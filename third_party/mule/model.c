#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "model.h"

void mule_model_init(mule_model *m, int n)
{
    memset(m, 0, sizeof *m);
    m->n = (uint8_t)n;
    for (int i = 0; i <= n; i++)
        m->cdf[i] = (uint16_t)((MULE_PROB_ONE * (uint32_t)i) / (uint32_t)n);
}

void mule_model_init_cdf(mule_model *m, int n, const uint16_t *cdf)
{
    memset(m, 0, sizeof *m);
    m->n = (uint8_t)n;
    memcpy(m->cdf, cdf, sizeof(uint16_t) * (size_t)(n + 1));
    m->count = 16;                      /* trained start: skip the fastest adaptation rate */
}

int mule_model_find(const mule_model *m, uint32_t slot, uint32_t *start, uint32_t *freq)
{
    const uint32_t span = MULE_PROB_ONE - (uint32_t)m->n * MULE_MIN_FREQ;
    uint32_t lo = 0;                            /* start of symbol 0: cdf[0] = 0 */
    for (int s = 0; s < m->n; s++) {
        uint32_t hi = s + 1 == m->n ? MULE_PROB_ONE
                    : ((uint32_t)m->cdf[s + 1] * span >> MULE_PROB_BITS) + (uint32_t)(s + 1) * MULE_MIN_FREQ;
        if (slot < hi) {
            *start = lo;
            *freq = hi - lo;
            return s;
        }
        lo = hi;
    }
    return -1;
}

void mule_model_range(const mule_model *m, int sym, uint32_t *start, uint32_t *freq)
{
    /* scale the adapted CDF into 2^15 - n*MIN and give each symbol MIN on top */
    const uint32_t span = MULE_PROB_ONE - (uint32_t)m->n * MULE_MIN_FREQ;
    uint32_t a = ((uint32_t)m->cdf[sym] * span >> MULE_PROB_BITS) + (uint32_t)sym * MULE_MIN_FREQ;
    uint32_t b = sym + 1 == m->n ? MULE_PROB_ONE
               : ((uint32_t)m->cdf[sym + 1] * span >> MULE_PROB_BITS) + (uint32_t)(sym + 1) * MULE_MIN_FREQ;
    *start = a;
    *freq = b - a;
}

/* adaptation schedule (experiments only: P4.2; the format uses 4, 15, 31, 1) */
static int rate_base = 4, rate_t1 = 15, rate_t2 = 31, rate_big = 1;

void mule_model_set_rates(int base, int t1, int t2, int big)
{
    rate_base = base;
    rate_t1 = t1;
    rate_t2 = t2;
    rate_big = big;
}

void mule_model_update(mule_model *m, int sym)
{
    /* rate 4 at first, then 5, then 6 (+1 for alphabets > 4): fast learning after a reset */
    int rate = rate_base + (m->count > rate_t1) + (m->count > rate_t2) + (m->n > 4) * rate_big;
    int i = 1;
    for (; i <= sym && i < m->n; i++)              /* two loops, no branch: the same CDF */
        m->cdf[i] -= (uint16_t)(m->cdf[i] >> rate);
    for (; i < m->n; i++)
        m->cdf[i] += (uint16_t)((MULE_PROB_ONE - m->cdf[i]) >> rate);
    if (m->count < 32)
        m->count++;
}

double mule_stream_cost(int nsyms, int nctx, const int32_t *ctx, const int32_t *sym, int64_t len,
                        const int64_t *resets, int64_t nresets)
{
    return mule_stream_cost_init(nsyms, nctx, ctx, sym, len, resets, nresets, NULL);
}

double mule_stream_cost_init(int nsyms, int nctx, const int32_t *ctx, const int32_t *sym,
                             int64_t len, const int64_t *resets, int64_t nresets,
                             const uint16_t *init)
{
    mule_model *ms = malloc(sizeof *ms * (size_t)nctx);
    if (!ms)
        return -1.0;
    double bits = 0.0;
    int64_t r = 0;
    for (int64_t i = 0; i < len; i++) {
        if (i == 0 || (r < nresets && resets[r] == i)) {
            for (int c = 0; c < nctx; c++) {
                if (init)
                    mule_model_init_cdf(&ms[c], nsyms, init + (size_t)c * (size_t)(nsyms + 1));
                else
                    mule_model_init(&ms[c], nsyms);
            }
            while (r < nresets && resets[r] <= i)
                r++;
        }
        uint32_t start, freq;
        mule_model *m = &ms[ctx[i]];
        mule_model_range(m, sym[i], &start, &freq);
        bits += MULE_PROB_BITS - log2((double)freq);
        mule_model_update(m, sym[i]);
    }
    free(ms);
    return bits;
}
