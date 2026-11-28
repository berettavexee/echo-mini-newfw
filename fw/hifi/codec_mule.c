/* Ogg MULE (mule-audio's codec, stream format v5) for our core B runtime, with its fixed-point
 * decoder (third_party/mule: no floating point, no allocation). Always 44.1 kHz stereo 16-bit;
 * pre_skip removed at the start, the end trimmed to the granule of the last page. The IMDCT's
 * FFT on HIFIACC (haccfft.h, as Vorbis: the same rotations as fft_tw2048 / fft_tw256), in
 * software after 3 timeouts; -DECHO_NO_HWFFT keeps it in software. A seek jumps to the page
 * core A found; the decoder then drops packets until a key packet, whose header gives the
 * position (its first frame is dropped too: the decoder's pre-roll). */
#include <string.h>
#include "rt.h"
#include "oggpage.h"
#include "mule.h"
#ifndef ECHO_NO_HWFFT
#include "haccfft.h"
#endif

#define MAX_PACKET  MULE_PACKET_MAX
#define MAX_SAMPLES (8 * MULE_F)                /* 8 frames: the most a packet holds */

const uint32_t codec_id = HP_CODEC_MULE;

static uint8_t dec_mem[MULE_DEC_STATE_MAX] __attribute__((aligned(8)));
static uint8_t pkt[MAX_PACKET] __attribute__((aligned(8)));
static int16_t pcm[MAX_SAMPLES * 2] __attribute__((aligned(8)));

static mule_dec *dec;
static int64_t pos;                     /* position of the next decoded sample (pre_skip included) */
static int64_t discard;                 /* output dropped before this position (pre_skip, seek) */
static uint32_t pre_skip;
static int end, resync;                 /* resync: after a seek, until a key packet */

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

#if !defined(ECHO_NO_HWFFT) && defined(MULE_FFT_MEM_EXTERNAL)
/* The IMDCT's n/4-point FFT on HIFIACC: the decoder works in HIFIACC's own memory
 * (mule_dec_set_fft_mem, codec_open), its input in bit-reversed order, as the hardware wants it;
 * the result comes back there in natural order, unscaled: nothing to copy (mule_dec_set_fft) */
static int hw_fft(int32_t *re, int32_t *im, int bits)
{
    (void)re;
    (void)im;
    if (fft_timeouts >= 3)
        return 0;                               /* the decoder's software FFT, in place there */
    if (!hacc_fft((uint32_t)bits)) {
        ctl->fft_soft++;
        return 0;
    }
    ctl->fft_blocks++;
    return 1;
}
#elif !defined(ECHO_NO_HWFFT)
/* The IMDCT's n/4-point FFT on HIFIACC: the decoder hands it in bit-reversed order, as the
 * hardware wants it; the result comes back in natural order, unscaled (mule_dec_set_fft) */
static int hw_fft(int32_t *re, int32_t *im, int bits)
{
    uint32_t n = 1u << bits;
    if (fft_timeouts >= 3)
        return 0;
    volatile int32_t *hr = FFT_RE_MEM, *hi = FFT_IM_MEM;
    for (uint32_t i = 0; i < n; i++) {
        hr[i] = re[i];
        hi[i] = im[i];
    }
    if (!hacc_fft((uint32_t)bits)) {
        ctl->fft_soft++;
        return 0;
    }
    for (uint32_t i = 0; i < n; i++) {
        re[i] = hr[i];
        im[i] = hi[i];
    }
    ctl->fft_blocks++;
    return 1;
}
#endif

int codec_open(void)
{
    pg_reset();
    pos = 0;
    end = resync = 0;
    int n = pg_packet(pkt, sizeof pkt);         /* identification header */
    if (n < MULE_HEAD_LEN || memcmp(pkt, "MULEHead", 8))
        return -HP_ERR_FORMAT;
    if (pkt[9] != 2)
        return REFUSE(HP_ERR_UNSUPPORTED, HP_WHY_CHANNELS);
    if (mule_dec_size() > sizeof dec_mem)
        return REFUSE(HP_ERR_UNSUPPORTED, HP_WHY_MEMORY);
#ifdef MULE_FFT_MEM_EXTERNAL
    mule_dec_set_fft_mem((int32_t *)FFT_RE, (int32_t *)FFT_IM);    /* HIFIACC's memory (4 KiB less) */
#endif
    dec = mule_dec_init(dec_mem, sizeof dec_mem, pkt, n);
    if (!dec)                                   /* another version, or other initial CDFs */
        return REFUSE(HP_ERR_UNSUPPORTED, HP_WHY_NONE);
    pre_skip = (uint32_t)mule_dec_pre_skip(dec);
#ifndef ECHO_NO_HWFFT
    mule_dec_set_fft(hw_fft);
#endif
    /* comment header (tags, cover art): only its magic is read, the rest is skipped */
    if (ctl->comment_end_page) {                /* core A found where it ends (tags.c) */
        if (pg_skip_to(ctl->comment_end_page, ctl->comment_end_seg))
            return -HP_ERR_FORMAT;
    } else {
        n = pg_packet(pkt, 8);
        if (n == 0 || (n > 0 && n < 8) || memcmp(pkt, "MULETags", 8))
            return -HP_ERR_FORMAT;
    }
    uint64_t g = ctl->end_granule_lo | (uint64_t)ctl->end_granule_hi << 32;
    ctl->rate = 44100;
    ctl->channels = 2;
    ctl->bits = 16;
    ctl->frame_bytes = 4;
    ctl->total_frames = g > pre_skip ? (uint32_t)(g - pre_skip) : 0;
    discard = pre_skip;
    if (ctl->seek_ms && ctl->total_frames && ctl->in_end != 0xffffffffu) {
        /* the page before the target (core A's), or a byte in proportion to the stream; then
         * packets dropped until a key packet (at most 0.93 s apart): its frame index gives the
         * position; from there decoded, and dropped up to the target (sample-exact) */
        uint64_t want = (uint64_t)ctl->seek_ms * 441 / 10, total = ctl->total_frames;
        uint32_t data = ctl->in_rd;
        uint32_t off = ctl->seek_offset ? ctl->seek_offset :
                       data + (uint32_t)((uint64_t)(ctl->in_end - data) * want / total);
        if (want < total && ctl->in_end > data && !pg_jump(off)) {
            mule_dec_seek(dec);
            resync = 1;
            discard = (int64_t)want + pre_skip;     /* decoded and dropped up to the target */
        }
    }
    return 0;
}

int codec_run(void)
{
    if (end)
        return 2;
    int len = pg_packet(pkt, sizeof pkt);
    if (len == 0)
        return 2;
    if (len < 0)
        return 1;                               /* longer than the format allows: dropped */
    int n = mule_dec_packet(dec, pkt, len, pcm, MAX_SAMPLES);
    if (n < 0) {
        ctl->error_info++;                      /* damaged packet: dropped */
        return 1;
    }
    if (resync) {
        if (!(pkt[0] & 1))
            return 1;                           /* not a key packet yet: dropped by the decoder */
        /* the key packet: its first frame (the pre-roll) dropped, the next ones decoded */
        pos = ((int64_t)le32(pkt + 1) + 1) * MULE_F;
        resync = 0;
        ctl->start_frame = (uint32_t)((pos > discard ? pos : discard) - pre_skip);
    }
    int skip = 0;
    if (pos < discard)
        skip = discard - pos < n ? (int)(discard - pos) : n;
    if ((pg.flags & 4) && pg_last_on_page() && pg.granule >= 0 && pos + n > pg.granule) {
        int64_t keep = pg.granule - pos;        /* last page: end trimming */
        n = keep < 0 ? 0 : (int)keep;
        if (skip > n)
            skip = n;
        end = 1;
    }
    pos += n;
    uint32_t frames = (uint32_t)(n - skip);
    const uint32_t *w = (const uint32_t *)(pcm + skip * 2);
    while (frames) {                            /* a packet (up to 32 KiB) in pieces, as the */
        uint32_t k = out_space() / 4;           /* output ring frees up */
        if (!k) {
            rt_wait();
            continue;
        }
        if (k > frames)
            k = frames;
        out_write(w, k);
        w += k;
        frames -= k;
        out_done(k);
    }
    return 1;
}
