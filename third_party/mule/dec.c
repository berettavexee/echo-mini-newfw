/* MULE decoder. spec/FORMAT.md is normative; every decision is read from the stream, all state
 * derives from decoded integers. Two builds of this file:
 *   - floating point (default): mule_dec_*, float output, the PC reference;
 *   - fixed point (-DMULE_FIXED, core/decfx.c): mule_decfx_*, int16 output, no floating point
 *     and no libm (for core B, a Cortex-M3): coefficients in Q24, IMDCT through an n/4-point
 *     complex FFT (the structure of the firmware's HIFIACC path), tables from core/fx_tables.h.
 * The stream syntax (rANS, models, TCQ, contexts) is shared; only reconstruction and synthesis
 * differ. */
#include <stdlib.h>
#include <string.h>
#include "mule.h"

#ifdef MULE_FIXED
#include "fx_tables.h"
#define API(x) mule_decfx_##x
typedef int32_t coef_t;         /* Q24: 1.0 = 2^24 */
typedef int32_t acc_t;
typedef int16_t sample_t;
typedef mule_decfx dec_t;
#else
#include <math.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define API(x) mule_dec_##x
typedef double coef_t;
typedef double acc_t;
typedef float sample_t;
typedef mule_dec dec_t;
#endif

#define ACC_LEN (MULE_SHORT_OFF + 128 * (MULE_N_SUB - 1) + MULE_N_SHORT)   /* 1600 */

static const int EDGES[MULE_NB + 2] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 20, 24, 28,
                                       34, 40, 48, 60, 78, 100, 116, 128};
static const int ALPHAS[4] = {0, 16, 26, 31};
static const int64_t POW4[4] = {256, 304, 362, 431};

struct API(state) {
    int channels, pre_skip;
    uint32_t rate;
    mule_models ms;
    int qprev[2][MULE_NB], aprev[2][MULE_NB];
    uint16_t ylong[2][MULE_F];      /* previous long frame's index u, saturated at 65535 */
    int qlong[2][MULE_NB], along[2][MULE_NB], lvalid[2];
    uint32_t lcg;
    int prev_type;                  /* type of the previous frame (LONG at start, after seek) */
    acc_t acc[2][ACC_LEN];          /* overlap-add, from the current frame's start */
    acc_t pend[2][MULE_F];          /* right half of the previous long block (times g, unwindowed) */
    coef_t X[2][MULE_F];            /* the frame's coefficients */
    uint16_t ycur[MULE_F];          /* scratch (a channel's indices of this frame) */
#ifdef MULE_FIXED
    int32_t y[MULE_F];              /* scratch: the left half of a block's IMDCT */
    int32_t fre[512], fim[512];     /* scratch: the FFT (HIFIACC's memory on the device) */
#endif
    int pend_valid;
    int need_key, drop_frames;
    /* rANS */
    const uint8_t *p, *end;
    uint32_t x;
    int err;
};

/* ---------------- bit reading ---------------- */

static uint16_t rd16(dec_t *d)
{
    if (d->p + 2 > d->end) {
        d->err = 1;
        return 0;
    }
    uint16_t w = (uint16_t)(d->p[0] | d->p[1] << 8);
    d->p += 2;
    return w;
}

static void take(dec_t *d, uint32_t slot, uint32_t start, uint32_t freq)
{
    d->x = freq * (d->x >> MULE_PROB_BITS) + slot - start;
    if (d->x < (1u << 16))
        d->x = (d->x << 16) | rd16(d);
}

static int sym(dec_t *d, int stream, int ctx)
{
    mule_model *m = &d->ms.m[mule_stream_off[stream] + ctx];
    uint32_t slot = d->x & (MULE_PROB_ONE - 1), start = 0, freq = 0;
    int s = mule_model_find(m, slot, &start, &freq);
    if (s < 0) {                    /* cannot happen with a valid model */
        d->err = 1;
        return 0;
    }
    take(d, slot, start, freq);
    mule_model_update(m, s);
    return s;
}

static uint32_t raw(dec_t *d, int bits)
{
    uint32_t slot = d->x & (MULE_PROB_ONE - 1);
    uint32_t v = slot >> (MULE_PROB_BITS - bits);
    take(d, slot, v << (MULE_PROB_BITS - bits), 1u << (MULE_PROB_BITS - bits));
    return v;
}

/* residual of the energy / allocation alphabets: 0..14 -> -7..7, 15 -> escape */
static int signed_val(dec_t *d, int s)
{
    if (s < 15)
        return s - 7;
    int k = sym(d, MULE_S_EAESC, 0);
    uint32_t v = (1u << k) - 1 + (k ? raw(d, k) : 0);
    int mag = (int)v + 8;
    return raw(d, 1) ? -mag : mag;
}

static int iabs(int v)                          /* no libc on core B (-fno-builtin) */
{
    return v < 0 ? -v : v;
}

static int band_class(int b)
{
    return b < 8 ? 0 : (b < 16 ? 1 : 2);
}

static int nc_map(int64_t m)
{
    static const int t[9] = {0, 1, 2, 3, 3, 4, 4, 4, 4};
    return m < 9 ? t[m] : 5;
}

static int floor_div(int a, int b)              /* b > 0 */
{
    return a >= 0 ? a / b : -((-a + b - 1) / b);
}

/* ---------------- reconstruction: coefficient value, noise, M/S ---------------- */

#ifdef MULE_FIXED
/* k * 2^(E/4) in Q24 (E: quarter-log2 units), rounded; 64 bits */
static int64_t fx_scale64(int64_t k, int E)
{
    int sh = 6 - floor_div(E, 4);               /* Q30 mantissa -> Q24, times 2^floor(E/4) */
    int64_t v = k * fx_pow4_q30[E & 3];
    if (sh <= 0)
        return v << -sh;
    if (sh >= 63)
        return 0;
    return (v + ((int64_t)1 << (sh - 1))) >> sh;
}


static uint32_t isqrt64(uint64_t v)
{
    uint64_t r = 0, bit = (uint64_t)1 << 62;
    while (bit > v)
        bit >>= 2;
    while (bit) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else
            r >>= 1;
        bit >>= 2;
    }
    return (uint32_t)r;
}
#endif

/* coefficient of TCQ level k in a band of energy index q and allocation a: k (D/2) 2^(q/4),
 * the band's factor computed once (band_scale) */
typedef struct {
#ifdef MULE_FIXED
    int64_t mant;                               /* Q30 mantissa 2^((E mod 4) / 4) */
    int sh;                                     /* right shift to Q24 (negative: left) */
#else
    double f;
#endif
} band_scale;

static band_scale scale_of(int q, int a)
{
    band_scale bs;
#ifdef MULE_FIXED
    int E = q - a + 5;                          /* D/2 * rms = 2^((q - a + 5) / 4) */
    bs.mant = fx_pow4_q30[E & 3];
    bs.sh = 6 - floor_div(E, 4);
#else
    bs.f = 0.5 * pow(2.0, (MULE_A0 - a) / 4.0) * pow(2.0, q / 4.0);
#endif
    return bs;
}

static coef_t coef_value(int64_t k, const band_scale *bs)
{
#ifdef MULE_FIXED
    int64_t v = k * bs->mant;
    if (bs->sh <= 0)
        v *= (int64_t)1 << -bs->sh;             /* (0 with valid q and a; never a shift of v < 0) */
    else if (bs->sh < 63)
        v = (v + ((int64_t)1 << (bs->sh - 1))) >> bs->sh;
    else
        v = 0;
    return v > INT32_MAX ? INT32_MAX : (v < -INT32_MAX ? -INT32_MAX : (int32_t)v);
#else
    return (double)k * bs->f;
#endif
}

/* noise of a band without coefficients: z * rms * sqrt(n / sum z^2) */
static void noise_band(dec_t *d, coef_t *X, const int *idx, int n, int q)
{
    int32_t z[176];
    int64_t e = 0;
    for (int i = 0; i < n; i++) {
        d->lcg = d->lcg * 1664525u + 1013904223u;
        z[i] = (int32_t)(d->lcg >> 16) - 32768;
        e += (int64_t)z[i] * z[i];
    }
#ifdef MULE_FIXED
    uint32_t R = isqrt64((uint64_t)e);
    if (!R) {
        for (int i = 0; i < n; i++)
            X[idx[i]] = 0;
        return;
    }
    int64_t A = fx_scale64(1 << 8, q);           /* 2^(q/4) in Q32 */
    int64_t gain = A * (int64_t)isqrt64((uint64_t)n << 32) / R;   /* times sqrt(n) (Q16) / R */
    for (int i = 0; i < n; i++)                  /* Q32 * Q16 / R = Q48 per unit of z: -> Q24 */
        X[idx[i]] = (int32_t)(((int64_t)z[i] * gain) >> 24);
#else
    double gn = e > 0 ? pow(2.0, q / 4.0) * sqrt(n / (double)e) : 0;
    for (int i = 0; i < n; i++)
        X[idx[i]] = z[i] * gn;
#endif
}

static void inverse_ms(coef_t *a, coef_t *b)
{
#ifdef MULE_FIXED
    int64_t m = *a, s = *b;
    *a = (int32_t)(((m + s) * FX_INVSQRT2) >> 31);
    *b = (int32_t)(((m - s) * FX_INVSQRT2) >> 31);
#else
    double m = *a, s = *b;
    *a = (m + s) / sqrt(2.0);
    *b = (m - s) / sqrt(2.0);
#endif
}

/* ---------------- transform ---------------- */

#ifdef MULE_FIXED
/* an external FFT (the device's HIFIACC), else fx_fft: mule_decfx_set_fft() */
static int (*fft_hook)(int32_t *re, int32_t *im, int bits);

void mule_decfx_set_fft(int (*fft)(int32_t *re, int32_t *im, int bits))
{
    fft_hook = fft;
}

/* in-place complex FFT (forward, unscaled) of n = 64 or 512 points, input in bit-reversed
 * order already (as HIFIACC wants it), Q31 twiddles exp(-2 i pi k / 512) */
static void fx_fft(int32_t *re, int32_t *im, int n)
{
    for (int len = 2; len <= n; len <<= 1) {
        int step = 512 / len;
        for (int i = 0; i < n; i += len)
            for (int k = 0; k < len / 2; k++) {
                int64_t wr = fx_fft_tw[2 * k * step], wi = fx_fft_tw[2 * k * step + 1];
                int a = i + k, b = a + len / 2;
                int32_t vr = (int32_t)((re[b] * wr - im[b] * wi) >> 31);
                int32_t vi = (int32_t)((re[b] * wi + im[b] * wr) >> 31);
                re[b] = re[a] - vr;
                im[b] = im[a] - vi;
                re[a] += vr;
                im[a] += vi;
            }
    }
}

static uint32_t bitrev(uint32_t x, int bits)
{
    uint32_t r = 0;
    for (int i = 0; i < bits; i++)
        r |= (x >> i & 1) << (bits - 1 - i);
    return r;
}

/* y[0..n) = g * IMDCT(X[0..m)), Q24, n = 2m (2048 or 256), through the n/4-point FFT:
 *   d = w FFT(w (X[2j] + i X[m-1-2j])), w[j] = exp(-2 i pi (j + 1/8) / n)
 *   out[4q] = -Im d[q], out[4q+1] = -Re d[q], out[4q+2] = Re d[n/4-1-q], out[4q+3] = Im d[n/4-1-q]
 *   y[i] = out[m-2-2i], -out[2t], out[m-1-2t], out[2t+1] in the four quarters (t = i mod n/4)
 * The pre-rotation halves (headroom for the unscaled FFT), the post-rotation doubles back. */
static void imdct_fx(dec_t *d, const int32_t *X, int32_t *ylo, int32_t *yhi, int m)
{
    int n = 2 * m, n4 = n / 4, bits = n == 2048 ? 9 : 6;
    const int32_t *w = n == 2048 ? fx_w2048 : fx_w256;
    int64_t g = n == 2048 ? FX_G1024 : FX_G128;
    int32_t *re = d->fre, *im = d->fim;
    for (int j = 0; j < n4; j++) {
        int64_t a = X[2 * j], b = X[m - 1 - 2 * j], c = w[2 * j], s = w[2 * j + 1];
        uint32_t r = bitrev((uint32_t)j, bits);
        re[r] = (int32_t)((a * c + b * s) >> 32);
        im[r] = (int32_t)((b * c - a * s) >> 32);
    }
    if (!fft_hook || !fft_hook(re, im, bits))
        fx_fft(re, im, n4);
    /* post-rotation and unfolding together. out[j] (j = 4q .. 4q+3) goes to two outputs:
     *   j even (2t): y[n4 + t] = -g out, y[n4 - 1 - t] = g out
     *   j odd (2t + 1): y[3 n4 + t] = g out, y[3 n4 - 1 - t] = g out
     * y[i] for i < m in ylo, else yhi[i - m] (a long block's right half: the pending buffer) */
    int32_t *h = yhi - m;
    for (int q = 0; q < n4 / 2; q++) {
        int k = n4 - 1 - q;
        int64_t fr = re[q], fi = im[q], c = w[2 * q], s = w[2 * q + 1];
        int64_t gr = re[k], gi = im[k], c2 = w[2 * k], s2 = w[2 * k + 1];
        int32_t o0 = (int32_t)(((-((fi * c - fr * s) >> 30)) * g) >> 31);
        int32_t o1 = (int32_t)(((-((fr * c + fi * s) >> 30)) * g) >> 31);
        int32_t o2 = (int32_t)((((gr * c2 + gi * s2) >> 30) * g) >> 31);
        int32_t o3 = (int32_t)((((gi * c2 - gr * s2) >> 30) * g) >> 31);
        ylo[n4 + 2 * q] = -o0;
        ylo[n4 - 1 - 2 * q] = o0;
        h[3 * n4 + 2 * q] = o1;
        h[3 * n4 - 1 - 2 * q] = o1;
        ylo[n4 + 2 * q + 1] = -o2;
        ylo[n4 - 2 - 2 * q] = o2;
        h[3 * n4 + 2 * q + 1] = o3;
        h[3 * n4 - 2 - 2 * q] = o3;
    }
}

static void synth(dec_t *d, int type)
{
    int prev_short = d->prev_type == 1, cur_short = type == 1;
    for (int c = 0; c < 2; c++) {
        int32_t *y = d->y, *acc = d->acc[c];
        if (d->pend_valid) {                    /* falling half of the previous long block */
            int s = cur_short ? 128 : 1024, z = (MULE_F - s) / 2;
            const int32_t *sl = s == 1024 ? fx_slope1024 : fx_slope128;
            const int32_t *p = d->pend[c];
            for (int i = 0; i < z; i++)         /* window 1 */
                acc[i] += p[i];
            for (int i = z; i < z + s; i++)     /* the slope, read backwards */
                acc[i] += (int32_t)(((int64_t)p[i] * sl[z + s - 1 - i]) >> 31);
        }                                       /* (window 0 beyond: nothing) */
        if (!cur_short) {
            imdct_fx(d, d->X[c], y, d->pend[c], MULE_F);     /* right half: pending */
            int s = prev_short ? 128 : 1024, z = (MULE_F - s) / 2;
            const int32_t *sl = s == 1024 ? fx_slope1024 : fx_slope128;
            for (int i = z; i < z + s; i++)
                acc[i] += (int32_t)(((int64_t)y[i] * sl[i - z]) >> 31);
            for (int i = z + s; i < MULE_F; i++)
                acc[i] += y[i];
        } else {
            for (int k = 0; k < MULE_N_SUB; k++) {
                int32_t *ys = d->y;
                imdct_fx(d, d->X[c] + 128 * k, ys, ys + 128, 128);
                int o = MULE_SHORT_OFF + 128 * k;
                for (int i = 0; i < MULE_N_SHORT; i++) {
                    int64_t wv = i < 128 ? fx_slope128[i] : fx_slope128[MULE_N_SHORT - 1 - i];
                    d->acc[c][o + i] += (int32_t)((ys[i] * wv) >> 31);
                }
            }
        }
    }
}

static sample_t to_sample(acc_t v)
{
    int32_t s = (v + (1 << 8)) >> 9;            /* Q24 -> 16 bits */
    return (sample_t)(s > 32767 ? 32767 : (s < -32768 ? -32768 : s));
}
#else
static void fft(double *re, double *im, int n, int inverse)
{
    for (int i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            double t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }
    for (int len = 2; len <= n; len <<= 1) {
        double a = (inverse ? 2 : -2) * M_PI / len;
        for (int i = 0; i < n; i += len)
            for (int k = 0; k < len / 2; k++) {
                double wr = cos(a * k), wi = sin(a * k);
                double *ur = &re[i + k], *ui = &im[i + k];
                double vr = re[i + k + len / 2] * wr - im[i + k + len / 2] * wi;
                double vi = re[i + k + len / 2] * wi + im[i + k + len / 2] * wr;
                re[i + k + len / 2] = *ur - vr;
                im[i + k + len / 2] = *ui - vi;
                *ur += vr;
                *ui += vi;
            }
    }
}

/* y[i] = sqrt(2/M) sum_k X[k] cos(2pi/N (i + 1/2 + N/4)(k + 1/2)), N = 2M */
static void imdct(const double *X, double *y, int m)
{
    int n = 2 * m;
    double re[MULE_N_LONG], im[MULE_N_LONG];
    double n0 = 0.5 + n / 4.0;
    for (int k = 0; k < n; k++) {
        if (k < m) {
            double a = 2 * M_PI * n0 * k / n;
            re[k] = X[k] * cos(a);
            im[k] = X[k] * sin(a);
        } else
            re[k] = im[k] = 0;
    }
    fft(re, im, n, 1);
    double g = sqrt(2.0 / m);
    for (int i = 0; i < n; i++) {
        double a = M_PI * (i + n0) / n;
        y[i] = (re[i] * cos(a) - im[i] * sin(a)) * g;
    }
}

static double slope(int i, int s)               /* rising Vorbis slope */
{
    double t = sin(0.5 * M_PI * (i + 0.5) / s);
    return sin(0.5 * M_PI * t * t);
}

/* rising half-window of length h with a centred slope of length s */
static double half(int i, int h, int s)
{
    int z = (h - s) / 2;
    return i < z ? 0.0 : (i < z + s ? slope(i - z, s) : 1.0);
}

static void synth(dec_t *d, int type)
{
    int prev_short = d->prev_type == 1, cur_short = type == 1;
    for (int c = 0; c < 2; c++) {
        double y[MULE_N_LONG];
        if (d->pend_valid) {
            int s = cur_short ? 128 : 1024;
            for (int i = 0; i < MULE_F; i++)
                d->acc[c][i] += d->pend[c][i] * half(MULE_F - 1 - i, MULE_F, s);
        }
        if (!cur_short) {
            imdct(d->X[c], y, MULE_F);
            int s = prev_short ? 128 : 1024;
            for (int i = 0; i < MULE_F; i++)
                d->acc[c][i] += y[i] * half(i, MULE_F, s);
            memcpy(d->pend[c], y + MULE_F, sizeof(double) * MULE_F);
        } else {
            for (int k = 0; k < MULE_N_SUB; k++) {
                double ys[MULE_N_SHORT];
                imdct(d->X[c] + 128 * k, ys, 128);
                int o = MULE_SHORT_OFF + 128 * k;
                for (int i = 0; i < MULE_N_SHORT; i++) {
                    double w = i < 128 ? slope(i, 128) : slope(MULE_N_SHORT - 1 - i, 128);
                    d->acc[c][o + i] += ys[i] * w;
                }
            }
        }
    }
}

static sample_t to_sample(acc_t v)
{
    return (float)v;
}
#endif

/* ---------------- frame decoding ---------------- */

static void reset_key(dec_t *d)
{
    mule_models_reset(&d->ms);
    for (int c = 0; c < 2; c++)
        for (int b = 0; b < MULE_NB; b++) {
            d->qprev[c][b] = MULE_Q_RESET;
            d->aprev[c][b] = MULE_A_RESET;
        }
    d->lvalid[0] = d->lvalid[1] = 0;
    d->lcg = MULE_LCG_SEED;
}

/* band b of group g: coefficient i (scan order: window, then frequency) -> index in X */
typedef struct {
    int type, k0, k1;
} group;

static int band_count(const group *g, int b)
{
    int w = EDGES[b + 1] - EDGES[b];
    return g->type == 0 ? w * 8 : w * (g->k1 - g->k0);
}

static int coef_index(const group *g, int b, int i)
{
    if (g->type == 0)
        return EDGES[b] * 8 + i;
    int w = EDGES[b + 1] - EDGES[b];
    return (g->k0 + i / w) * 128 + EDGES[b] + i % w;    /* X laid out [8][128] */
}

static void decode_frame(dec_t *d, sample_t *out)
{
    int type = sym(d, MULE_S_BTYPE, 0);
    group grp[MULE_N_SUB];
    int ng = 0;
    if (type == 0) {
        grp[ng++] = (group){0, 0, 1};
    } else {
        uint32_t mask = raw(d, 7);
        int k0 = 0;
        for (int k = 1; k < MULE_N_SUB; k++)
            if (mask >> (k - 1) & 1) {
                grp[ng++] = (group){1, k0, k};
                k0 = k;
            }
        grp[ng++] = (group){1, k0, MULE_N_SUB};
    }
    int ai = sym(d, MULE_S_ALPHA, 0);
    int ms[MULE_NB];
    for (int b = 0; b < MULE_NB; b++)
        ms[b] = sym(d, MULE_S_STEREO, band_class(b));

    memset(d->X, 0, sizeof d->X);
    for (int c = 0; c < 2; c++) {
        coef_t *X = d->X[c];
        int64_t tail1 = 0, tail2 = 0;           /* index u of the two previous coefficients */
        int inter_ok = type == 0 && d->lvalid[c];
        uint16_t *ycur = d->ycur;
        memset(ycur, 0, sizeof d->ycur);
        int q[MULE_NB] = {0}, a[MULE_NB] = {0};
        for (int g = 0; g < ng; g++) {
            /* energies */
            int alpha = g == 0 ? ALPHAS[ai] : 26;
            int left = d->qprev[c][0], rprev = 0;
            for (int b = 0; b < MULE_NB; b++) {
                int s = sym(d, MULE_S_ENERGY, band_class(b) * 3 + (iabs(rprev) < 2 ? iabs(rprev) : 2));
                int r = signed_val(d, s);
                int pred = floor_div(alpha * d->qprev[c][b] + (32 - alpha) * left, 32);
                q[b] = pred + r;
                if (q[b] < MULE_QMIN || q[b] > MULE_QMAX) {   /* not a valid stream (spec 5.1) */
                    d->err = 1;
                    return;
                }
                left = q[b];
                rprev = r;
            }
            memcpy(d->qprev[c], q, sizeof q);
            /* allocations */
            int mode = sym(d, MULE_S_AMODE, 0);
            for (int b = 0; b < MULE_NB; b++) {
                int s = sym(d, MULE_S_ALLOC, band_class(b) + 3 * mode);
                int dv = signed_val(d, s);
                int ref = mode ? d->aprev[c][b] : (b ? a[b - 1] : d->aprev[c][0]);
                a[b] = ref + dv;
                if (a[b] < 0 || a[b] > MULE_AMAX) {           /* not a valid stream (spec 5.2) */
                    d->err = 1;
                    return;
                }
            }
            memcpy(d->aprev[c], a, sizeof a);
            /* coefficients */
            for (int b = 0; b < MULE_NB; b++) {
                int n = band_count(&grp[g], b);
                if (q[b] <= MULE_QMIN)
                    continue;
                if (a[b] == 0) {                /* noise at the band energy */
                    int idx[176];
                    for (int i = 0; i < n; i++)
                        idx[i] = coef_index(&grp[g], b, i);
                    noise_band(d, X, idx, n, q[b]);
                    continue;
                }
                int ac = a[b] / 3 < 15 ? a[b] / 3 : 15;
                int inter = inter_ok && d->along[c][b] > 0;
                int tst = 0;                                /* TCQ state, 0 at each band */
                int e = inter ? d->qlong[c][b] - q[b] + a[b] - d->along[c][b] : 0;
                int64_t ipw = POW4[e & 3];                  /* inter-frame rescaling, per band */
                int ish = floor_div(e, 4);
                band_scale bs = scale_of(q[b], a[b]);
                int w = EDGES[b + 1] - EDGES[b], col = 0;   /* short groups: window by window */
                int idx = coef_index(&grp[g], b, 0);
                for (int i = 0; i < n; i++) {
                    int64_t mctx = 2 * tail1 + tail2;
                    if (inter) {
                        int64_t v = (int64_t)d->ylong[c][idx] * ipw;
                        int64_t pm = ish >= 0 ? (v << (ish < 8 ? ish : 8)) >> 8 : v >> (8 - ish);
                        if (pm > 31)
                            pm = 31;
                        mctx = (mctx + 3 * pm + 1) >> 1;
                    }
                    int ctx = ac * 6 + nc_map(mctx);
                    int s = sym(d, MULE_S_COEF, ctx);
                    int64_t mag = s;
                    if (s == 15) {
                        int k = sym(d, MULE_S_CESC, ac);
                        mag = 15 + (int64_t)(1u << k) - 1 + (k ? raw(d, k) : 0);
                    }
                    /* TCQ: the state gives the level's parity (odd states have no zero) */
                    int even = !(tst & 1);
                    int64_t k = even ? 2 * mag : 2 * mag + 1;
                    if ((!even || mag) && raw(d, 1))
                        k = -k;
                    tst = mule_tcq_step(tst, k);
                    X[idx] = coef_value(k, &bs);
                    if (type == 0)
                        ycur[idx] = (uint16_t)(mag < 65535 ? mag : 65535);
                    tail2 = tail1;
                    tail1 = mag;
                    idx++;
                    if (type && ++col == w) {               /* next short window */
                        col = 0;
                        idx += 128 - w;
                    }
                }
            }
        }
        if (type == 0) {
            memcpy(d->ylong[c], ycur, sizeof d->ycur);
            memcpy(d->qlong[c], q, sizeof q);
            memcpy(d->along[c], a, sizeof a);
            d->lvalid[c] = 1;
        } else
            d->lvalid[c] = 0;
    }
    /* inverse M/S per band */
    for (int g = 0; g < ng; g++)
        for (int b = 0; b < MULE_NB; b++) {
            if (!ms[b])
                continue;
            int n = band_count(&grp[g], b);
            for (int i = 0; i < n; i++) {
                int idx = coef_index(&grp[g], b, i);
                inverse_ms(&d->X[0][idx], &d->X[1][idx]);
            }
        }
    /* synthesis: finish the previous long block's right half (its slope depends on this frame's
     * type), add this block, output the first F samples of the accumulator */
#ifndef MULE_BENCH_NOSYNTH
    synth(d, type);
#endif
    d->pend_valid = type == 0;
    d->prev_type = type;
    for (int i = 0; i < MULE_F; i++)
        for (int c = 0; c < d->channels; c++)
            out[i * d->channels + c] = to_sample(d->acc[c][i]);
    for (int c = 0; c < 2; c++) {
        memmove(d->acc[c], d->acc[c] + MULE_F, sizeof(acc_t) * (ACC_LEN - MULE_F));
        memset(d->acc[c] + (ACC_LEN - MULE_F), 0, sizeof(acc_t) * MULE_F);
    }
}

/* ---------------- API ---------------- */

/* the decoder in caller-provided memory (no allocation: core B) */
dec_t *API(init)(void *mem, size_t size, const uint8_t *h, int len)
{
    if (size < sizeof(dec_t) || len < MULE_HEAD_LEN || memcmp(h, "MULEHead", 8) || h[8] != MULE_VERSION)
        return NULL;
    if (h[9] != 2 || h[16] != MULE_NB || h[19] != mule_init_cdf_id)
        return NULL;
    dec_t *d = mem;
    memset(d, 0, sizeof *d);
    d->channels = h[9];
    d->pre_skip = h[10] | h[11] << 8;
    d->rate = (uint32_t)h[12] | (uint32_t)h[13] << 8 | (uint32_t)h[14] << 16 | (uint32_t)h[15] << 24;
    reset_key(d);
    return d;
}

size_t API(size)(void)
{
    return sizeof(dec_t);
}

#ifndef MULE_NO_MALLOC
dec_t *API(new)(const uint8_t *h, int len)
{
    void *mem = malloc(sizeof(dec_t));
    dec_t *d = mem ? API(init)(mem, sizeof(dec_t), h, len) : NULL;
    if (!d)
        free(mem);
    return d;
}

void API(free)(dec_t *d)
{
    free(d);
}
#endif

int API(channels)(const dec_t *d)
{
    return d->channels;
}

int API(pre_skip)(const dec_t *d)
{
    return d->pre_skip;
}

void API(seek)(dec_t *d)
{
    d->need_key = 1;
    d->pend_valid = 0;
    d->prev_type = 0;
    memset(d->acc, 0, sizeof d->acc);
}

/* frame by frame into pcm (interleaved): the caller passes room for 1024 samples per channel
 * per frame; decode_frame writes straight there */
int API(packet)(dec_t *d, const uint8_t *p, int len, sample_t *pcm, int max_samples)
{
    if (len < 5)
        return -1;
    int key = p[0] & 1, nframes = (p[0] >> 1 & 7) + 1;
    const uint8_t *q = p + 1;
    if (key) {
        if (len < 9)
            return -1;
        q += 4;                                 /* frame index: for players, not needed here */
    }
    if (d->need_key) {
        if (!key)
            return 0;
        d->need_key = 0;
        d->drop_frames = 1;                     /* pre-roll: its overlap is missing */
    }
    if (key)
        reset_key(d);
    if (q + 4 > p + len)
        return -1;
    d->x = (uint32_t)q[0] | (uint32_t)q[1] << 8 | (uint32_t)q[2] << 16 | (uint32_t)q[3] << 24;
    d->p = q + 4;
    d->end = p + len;
    d->err = 0;
    int written = 0;
    for (int f = 0; f < nframes; f++) {
        if (written + MULE_F > max_samples)
            return -1;
        sample_t *dst = pcm + (size_t)written * d->channels;
        decode_frame(d, dst);
        if (d->err)
            return -1;
        if (d->drop_frames) {
            d->drop_frames--;
            continue;                           /* overwritten by the next frame */
        }
        written += MULE_F;
    }
    if (d->x != (1u << 16) || d->p != d->end)   /* the encoder's initial state: all read */
        return -2;
    return written;
}
