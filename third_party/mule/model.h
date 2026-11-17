/* Adaptive multi-symbol models (PROPOSAL-A §7): 15-bit CDFs adapted after every symbol, AV1 style.
 * The same code drives the encoder's cost estimates, the rANS coder (P3) and the decoder. */
#ifndef MULE_MODEL_H
#define MULE_MODEL_H

#include <stdint.h>

#define MULE_PROB_BITS 15
#define MULE_PROB_ONE  (1u << MULE_PROB_BITS)
#define MULE_MAX_SYMS  16
#define MULE_MIN_FREQ  4                 /* every symbol keeps at least this frequency */

typedef struct {
    uint16_t cdf[MULE_MAX_SYMS + 1];    /* cdf[i] = P(sym < i) * 2^15 before the floor */
    uint8_t n;                           /* symbols */
    uint8_t count;                       /* symbols seen, saturates at 32 (adaptation rate) */
} mule_model;

void mule_model_init(mule_model *m, int n);
/* Start (cumulative) and frequency of `sym` as coded: the CDF with MULE_MIN_FREQ per symbol */
void mule_model_range(const mule_model *m, int sym, uint32_t *start, uint32_t *freq);
void mule_model_update(mule_model *m, int sym);
/* the symbol whose coded range holds slot (decoder), its start and frequency; -1 if none */
int mule_model_find(const mule_model *m, uint32_t slot, uint32_t *start, uint32_t *freq);
void mule_model_set_rates(int base, int t1, int t2, int big);   /* experiments only */

/* Cost in bits of a symbol stream coded with adaptive models: models[ctx[i]] codes sym[i];
 * every model is reset to its initial state (uniform) at the positions listed in resets (sorted).
 * nctx models of nsyms symbols. */
double mule_stream_cost(int nsyms, int nctx, const int32_t *ctx, const int32_t *sym, int64_t len,
                        const int64_t *resets, int64_t nresets);
/* Same, the models starting (and restarting at each reset) from trained CDFs:
 * init[c * (nsyms + 1) + i], i = 0..nsyms (init NULL: uniform). */
double mule_stream_cost_init(int nsyms, int nctx, const int32_t *ctx, const int32_t *sym,
                             int64_t len, const int64_t *resets, int64_t nresets,
                             const uint16_t *init);
void mule_model_init_cdf(mule_model *m, int n, const uint16_t *cdf);

#endif
