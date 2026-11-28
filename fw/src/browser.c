/* Browser (ETUDE §25, §38): the top level (internal memory, microSD card), folder listings
 * sorted folders first then files in natural order, the path from the top, the card set up on
 * first use and followed by its detect switch, the browser screen and its keys. */
#include "ui_priv.h"
#include "libview.h"
#define LIB_TRACKS_LIST LV_TRACKS
#include "library.h"
#include "storage.h"

/* ---- names ---- */
static int lower(int c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

/* Natural order, ignoring ASCII case: digit runs compare as numbers ("2" before "10") */
static int name_cmp(const char *a, const char *b)
{
    for (;;) {
        unsigned ca = (uint8_t)*a, cb = (uint8_t)*b;
        if (ca >= '0' && ca <= '9' && cb >= '0' && cb <= '9') {
            while (*a == '0')
                a++;
            while (*b == '0')
                b++;
            const char *ea = a, *eb = b;
            while (*ea >= '0' && *ea <= '9')
                ea++;
            while (*eb >= '0' && *eb <= '9')
                eb++;
            if (ea - a != eb - b)
                return (int)(ea - a) - (int)(eb - b);
            for (; a < ea; a++, b++)
                if (*a != *b)
                    return *a - *b;
            continue;
        }
        if (!ca || !cb)
            return (int)ca - (int)cb;
        int la = lower((int)ca), lb = lower((int)cb);
        if (la != lb)
            return la - lb;
        a++;
        b++;
    }
}

/* Our codec for a file name (by its extension), 0 when we do not play it */
uint32_t file_codec(const char *name)
{
    static const struct { const char *ext; uint32_t codec; } t[] = {
        { "wav", HP_CODEC_WAV }, { "flac", HP_CODEC_FLAC }, { "fla", HP_CODEC_FLAC },
        { "mp3", HP_CODEC_MP3 }, { "ogg", HP_CODEC_VORBIS }, { "oga", HP_CODEC_VORBIS },
        { "opus", HP_CODEC_OPUS }, { "opu", HP_CODEC_OPUS }, { "aiff", HP_CODEC_AIFF },
        { "aif", HP_CODEC_AIFF }, { "aifc", HP_CODEC_AIFF }, { "m4a", HP_CODEC_AAC },
        { "m4b", HP_CODEC_AAC }, { "mp4", HP_CODEC_AAC }, { "mpc", HP_CODEC_MPC },
        { "mp+", HP_CODEC_MPC }, { "mpp", HP_CODEC_MPC }, { "wv", HP_CODEC_WAVPACK },
    };
    const char *dot = 0;
    for (const char *p = name; *p; p++)
        if (*p == '.')
            dot = p;
    if (!dot)
        return 0;
    for (unsigned i = 0; i < sizeof t / sizeof *t; i++) {
        const char *e = t[i].ext, *p = dot + 1;
        while (*e && lower(*p) == *e) {
            e++;
            p++;
        }
        if (!*e && !*p)
            return t[i].codec;
    }
    return 0;
}

/* ---- directory listings: the folder shown (in .dirbuf), and the queue's (queue.c) ---- */
static struct dir_buf dir __attribute__((section(".dirbuf")));
static struct listing dir_l = { dir.e, dir.order, dir.pool, DIR_MAX, sizeof dir.pool, 0, 0, 0, 0,
                                0 };
/* the selected row's name scrolled (a file or a folder) */
static struct {
    uint16_t index;
    int top, y, xmax, width, off;
    uint16_t fg;
    uint32_t t;
    char text[96];
} browser_mq = { .index = UINT16_MAX };
#define TITLE_CACHE_N 16
struct title_cache_entry {
    uint16_t index;
    uint8_t state;                              /* 0: not read, 1: scheduled, 2: ready */
    char title[96];
};
static struct title_cache_entry title_cache[TITLE_CACHE_N];
static uint16_t title_cache_next, title_req_index;
static uint32_t title_gen, title_req_gen;
static int title_pending, title_reading;
static struct entry title_req_entry;
int dir_n;
static int dir_full;
static int qmode;                               /* the queue mode (below) */
static char qmsg[48] __attribute__((section(".screenram")));     /* what it did, shown 2 s */
static uint32_t qmsg_at;
static int qmsg_on;

static int lib_shown;                           /* the listing is a library list */
static int fav_shown;                           /* the listing is the favourites list */

static const char *ent_name(int i)              /* the i-th entry shown, sorted */
{
    return fav_shown ? fav_view_name(i) : lib_shown ? libv_name(i) :
           dir.pool + dir.e[dir.order[i]].name;
}

const struct entry *ent(int i)
{
    return fav_shown ? fav_view_entry(i) : lib_shown ? libv_ent(i) : &dir.e[dir.order[i]];
}

/* An entry at the end of the listing, its name (len bytes) into the pool; 0 when it is full */
static int list_add(struct listing *l, const char *name, uint32_t len, uint32_t cluster,
                    uint32_t size, uint16_t flags)
{
    if (l->used + len + 1 > l->pool_size) {
        l->full = 1;
        return 0;
    }
    struct entry *e = &l->e[l->n];
    e->cluster = cluster;
    e->size = size;
    e->name = (uint16_t)l->used;
    e->flags = flags;
    for (uint32_t i = 0; i < len; i++)
        l->pool[l->used + i] = name[i];
    l->pool[l->used + len] = 0;
    l->used += len + 1;
    l->order[l->n] = (uint16_t)l->n;
    l->n++;
    return 1;
}

static int collect(const struct fat_dirent *d, void *ctx)
{
    struct listing *l = ctx;
    uint32_t codec = d->attr & FAT_ATTR_DIR ? 0 : file_codec(d->name);
    if (!(d->attr & FAT_ATTR_DIR) && (!codec || (l->skip_empty && !d->size)))
        return 0;                               /* not something we play (the queue: empty) */
    /* a big folder: files stop at max - 50, the last places are kept for folders, and the
     * whole directory is still read so that no folder goes missing */
    if (l->n >= (int)(d->attr & FAT_ATTR_DIR ? l->max : l->max - 50)) {
        l->full = 1;
        return 0;
    }
    uint32_t len = 0;
    while (d->name[len])
        len++;
    if (len > NAME_KEEP) {                      /* more than the screen shows: cut on a */
        len = NAME_KEEP;                        /* character boundary */
        while (len && ((uint8_t)d->name[len] & 0xc0) == 0x80)
            len--;
    }
    if (!list_add(l, d->name, len, d->cluster, d->size,
                  (uint16_t)((d->attr & FAT_ATTR_DIR ? F_DIR : codec) |
                             (d->vol == FAT_VOL_SD ? F_SD : 0) | (d->contig ? F_CONTIG : 0))))
        return 0;
    if (storage_in_task()) {
        if (!(l->n & 7))
            storage_yield();                    /* the loop serves the music, draws, meanwhile */
    } else if (!(l->n & 31) && !l->quiet)
        ui_background();                        /* keep the music going while we read */
    return 0;
}

static int before(const struct listing *l, int a, int b)     /* entries a, b by index in l->e */
{
    int da = l->e[a].flags & F_DIR, db = l->e[b].flags & F_DIR;
    if (da != db)
        return da > db;
    return name_cmp(l->pool + l->e[a].name, l->pool + l->e[b].name) < 0;
}

static void list_sort(struct listing *l)
{
    static const int gaps[] = { 701, 301, 132, 57, 23, 10, 4, 1 };  /* Ciura */
    for (unsigned g = 0; g < sizeof gaps / sizeof *gaps; g++) {
        int gap = gaps[g];
        for (int i = gap; i < l->n; i++) {
            uint16_t t = l->order[i];
            int j = i;
            for (; j >= gap && before(l, t, l->order[j - gap]); j -= gap)
                l->order[j] = l->order[j - gap];
            l->order[j] = t;
        }
        if (!l->quiet)
            ui_background();
    }
}

/* A folder of a volume into l, sorted (folders first, then natural order): < 0 on a read error */
static int list_load_do(struct listing *l, const struct fat_dir *d)
{
    l->n = l->full = 0;
    l->used = 0;
    if (d->vol == FAT_VOL_SD && sd_open())
        return -1;
    int r = fat_list(d, collect, l);
    list_sort(l);
    return r;
}

int list_load(struct listing *l, const struct fat_dir *d)
{
    const char *pp = perf_begin("folder");
    int r = list_load_do(l, d);
    perf_end(pp);
    return r;
}

/* The top level (ETUDE §38, §149): the library, the internal volume, the card (greyed when there
 * is none); at the right of each, in grey, its tracks or its free space */
static int top_tracks = -1;                     /* the library's, read with the top level; */
                                                /* -2: to read again (an update) */
void browser_lib_changed(void)
{
    top_tracks = -2;
}
static int sd_bad;                              /* the card in did not mount: SD_NOREPLY, SD_NOFS */
enum { SD_NOREPLY = 1, SD_NOFS = 2 };

static void top_entry(const char *name, uint16_t flags)
{
    uint32_t len = 0;
    while (name[len])
        len++;
    list_add(&dir_l, name, len, 0, 0, (uint16_t)(F_DIR | F_VOLROOT | flags));
}

static void title_reset(void)
{
    title_gen++;
    title_cache_next = 0;
    for (unsigned i = 0; i < TITLE_CACHE_N; i++) {
        title_cache[i].index = UINT16_MAX;
        title_cache[i].state = 0;
    }
}

int dir_load(const struct fat_dir *d)
{
    title_reset();
    browser_mq.index = UINT16_MAX;
    browser_mq.width = 0;
    browser_mq.off = 0;
    uint32_t t0 = ticks();
    int r = 0;
    lib_shown = d->vol == VOL_LIB;
    fav_shown = d->vol == VOL_FAV;
    if (lib_shown) {                            /* a library list (libbrowse.c) */
        dir_n = libv_load((int)d->cluster, d->size);
        dir_full = 0;
        return 0;
    }
    if (fav_shown) {
        if (sd_present() && !sd_bad)
            sd_open();                          /* match saved favourites to the card in */
        dir_n = fav_view_load();
        dir_full = 0;
        return 0;
    }
    if (d->vol == VOL_TOP) {
        dir_l.n = dir_l.full = 0;
        dir_l.used = 0;
        top_entry(T("Library"), F_LIB);         /* (first: ETUDE §127) */
        top_entry(T("Internal memory"), 0);     /* (the names of the volumes: the language of */
        if (sd_present())                       /* the listing's load) */
            top_entry(sd_bad == SD_NOREPLY ? T("SD card (not responding)") :
                      sd_bad == SD_NOFS ? T("SD card (needs FAT32 or exFAT)") : T("SD card"), F_SD);
        else
            top_entry(T("SD card"), F_SD | F_ABSENT);   /* greyed, "no card" (§149) */
        top_tracks = lib_status();
    } else {
        r = list_load(&dir_l, d);
        if (r < 0 && d->vol == FAT_VOL_SD) {    /* a read error: mounted again at the next */
            log_printf("ui: card read failed"); /* access, "not readable" meanwhile */
            sd_forget();
            sd_bad = 1;
        }
    }
    dir_n = dir_l.n;
    dir_full = dir_l.full;
    if (d->vol != VOL_TOP)
        log_printf("ui: folder %s%x: %d entries%s in %u ms", d->vol == FAT_VOL_SD ? "sd:" : "",
                   d->cluster, dir_n, dir_full ? " (more not shown)" : "", (ticks() - t0) / 1000);
    else
        log_printf("ui: top level: library %d tracks, card %s", top_tracks,
                   !sd_present() ? "none" : sd_bad ? "not readable" : "in");
    return r;
}

/* The directory an entry of the listing designates */
void dir_of_entry(const struct entry *e, struct fat_dir *d)
{
    if ((e->flags & (F_DIR | F_FAV)) == (F_DIR | F_FAV)) {
        d->vol = VOL_FAV;
        d->contig = 0;
        d->cluster = d->size = 0;
        return;
    }
    if ((e->flags & (F_DIR | F_LIB)) == (F_DIR | F_LIB)) {     /* a library list */
        d->vol = VOL_LIB;
        d->contig = 0;
        d->cluster = e->cluster;
        d->size = e->size;
        return;
    }
    d->vol = e->flags & F_SD ? FAT_VOL_SD : FAT_VOL_INT;
    d->contig = (e->flags & F_CONTIG) != 0;
    d->cluster = e->flags & F_VOLROOT ? 0 : e->cluster;
    d->size = e->flags & F_VOLROOT ? 0 : e->size;
}

static int same_file(const struct entry *a, const struct entry *b)
{
    return a->cluster == b->cluster && (a->flags & F_SD) == (b->flags & F_SD);
}

/* ---- browser state: the path from the root ---- */
struct path_level path[DEPTH_MAX];
int depth;                                      /* path[depth] is the folder shown */
int b_dirty = 1;

void copy_name(char *d, const char *s, int max)
{
    int i = 0;
    while (s[i] && i < max - 1) {
        d[i] = s[i];
        i++;
    }
    while (i > 0 && ((uint8_t)s[i] & 0xc0) == 0x80)
        i--;                                    /* cut before a character, not inside it */
    d[i] = 0;
}

static void title_job(void *arg)
{
    (void)arg;
    struct entry e = title_req_entry;
    struct tags t = { 0 };
    if (title_req_gen == title_gen && (!(e.flags & F_SD) || sdvol.mounted)) {
        struct fat_file f = {
            .vol = e.flags & F_SD ? FAT_VOL_SD : FAT_VOL_INT,
            .contig = (e.flags & F_CONTIG) != 0,
            .cluster = e.cluster,
            .size = e.size,
        };
        fat_open(&f);
        title_reading = 1;
        tags_read(&f, e.flags & F_CODEC, &t);
        title_reading = 0;
    }
    if (title_req_gen == title_gen) {
        for (unsigned i = 0; i < TITLE_CACHE_N; i++) {
            struct title_cache_entry *c = &title_cache[i];
            if (c->index == title_req_index && c->state == 1) {
                copy_name(c->title, t.title, sizeof c->title);
                c->state = 2;
                browser_mq.index = UINT16_MAX;
                break;
            }
        }
    }
    title_pending = 0;
    b_dirty = 1;
}

void browser_title_drain(void)
{
    if (title_reading)                          /* tags.c cannot be entered a second time */
        storage_drain();
}

static const char *display_name(int i)
{
    const struct entry *e = ent(i);
    const char *name = ent_name(i);
    if (!cfg.list_title || lib_shown || (e->flags & F_DIR) || !e->size)
        return name;
    struct title_cache_entry *c = 0;
    for (unsigned n = 0; n < TITLE_CACHE_N; n++)
        if (title_cache[n].index == i) {
            c = &title_cache[n];
            break;
        }
    if (!c) {
        c = &title_cache[title_cache_next++ % TITLE_CACHE_N];
        c->index = (uint16_t)i;
        c->state = 0;
    }
    if (c->state == 2)
        return c->title[0] ? c->title : name;
    if (!title_pending) {
        title_req_entry = *e;
        title_req_index = (uint16_t)i;
        title_req_gen = title_gen;
        c->state = 1;
        if (!storage_submit(title_job, 0))
            title_pending = 1;
        else
            c->state = 0;
    }
    return name;
}

static int b_sel = -1, b_top = -1, b_mark = -1;

static int playing_index(void)                  /* the row of the track that plays, or -1 */
{
    const struct entry *qe = q_playing && q_cur < q_n ? q_ent(q_cur) : 0;
    if (!qe)
        return -1;
    int from = lib_shown ? path[depth].top : 0, to = lib_shown ? from + ROWS : dir_n;
    if (to > dir_n)                             /* (a library list: the page only) */
        to = dir_n;
    for (int i = from; i < to; i++)
        if (!(ent(i)->flags & F_DIR) && same_file(ent(i), qe))
            return i;
    return -1;
}

/* The top level's icons (16 x 12, glyph records, lcd_icon()): stacked folders, a chip, a card */
const uint8_t ic_lib[] = { 0x12, 0x10, 0x0c, 0x00, 0xff, 0xf0, 0x00, 0x9f, 0xf0, 0x80,
                                  0x10, 0x9e, 0x10, 0x93, 0xff, 0x90, 0x01, 0x90, 0x01, 0x90,
                                  0x01, 0xf0, 0x01, 0x10, 0x01, 0x10, 0x01, 0x1f, 0xff };
static const uint8_t ic_chip[] = { 0x12, 0x10, 0x0c, 0x00, 0xff, 0x09, 0x20, 0x3f, 0xf0, 0x20,
                                   0x10, 0xec, 0x1c, 0x2c, 0x10, 0xe0, 0x1c, 0x20, 0x10, 0xe0,
                                   0x1c, 0x20, 0x10, 0x3f, 0xf0, 0x09, 0x20, 0x00, 0x00 };
static const uint8_t ic_sd[] = { 0x12, 0x10, 0x0c, 0x00, 0xff, 0x07, 0xf8, 0x08, 0x04, 0x12,
                                 0xa4, 0x22, 0xa4, 0x22, 0xa4, 0x20, 0x04, 0x20, 0x04, 0x20,
                                 0x04, 0x20, 0x04, 0x20, 0x04, 0x20, 0x04, 0x3f, 0xfc };

static const uint8_t ic_heart[] = { 0x10, 0x10, 0x0a, 0x00, 0xdf,
    0x00, 0x00, 0x38, 0x1c, 0x7c, 0x3e, 0x7e, 0x7e, 0x7f, 0xfe,
    0x3f, 0xfc, 0x1f, 0xf8, 0x0f, 0xf0, 0x07, 0xe0, 0x01, 0x80 };

static void favourite_mark(int y, uint16_t fg, uint16_t bg)
{
    lcd_fill(0, y, 3, 16, bg);
    lcd_icon(3, y, ic_heart, fg, bg);
    lcd_fill(19, y, 3, 16, bg);
}

static void top_icon(int y, const struct entry *e, uint16_t fg, uint16_t bg)
{
    if (e->flags & F_FAV) {
        favourite_mark(y, fg, bg);
        return;
    }
    const uint8_t *ic = e->flags & F_LIB ? ic_lib : e->flags & F_SD ? ic_sd : ic_chip;
    lcd_fill(0, y, 3, 16, bg);
    int w = lcd_icon(3, y, ic, fg, bg);
    lcd_fill(3 + w, y, 22 - 3 - w, 16, bg);
}

/* At the right of a top level's line: the library's tracks ("not built"), a volume's free space
 * once counted (at the library's update), "no card" */
static void top_info(char *b, const struct entry *e)
{
    char *p = b, *end = b + 31;
    if (top_tracks == -2)
        top_tracks = lib_status();
    if (e->flags & F_LIB)
        p = top_tracks < 0 ? log_format(p, end, "%s", T("not built")) :
            log_format(p, end, T("%u tracks"), (uint32_t)top_tracks);
    else if (e->flags & F_FAV)
        ;                                      /* no volume behind this list */
    else if (ABSENT(e))
        p = log_format(p, end, "%s", T("no card"));
    else {
        int32_t m = space_free_mib(e->flags & F_SD ? FAT_VOL_SD : FAT_VOL_INT);
        uint32_t u = (uint32_t)m;
        if (m < 0 || ((e->flags & F_SD) && sd_bad))
            ;
        else if (u < 1024)
            /* TRANSLATORS: the free space of a volume (the top level of the files) */
            p = log_format(p, end, T("%u MB free"), u);
        else if (u < 100 * 1024)
            /* TRANSLATORS: the free space of a volume, GB with one decimal */
            p = log_format(p, end, T("%u.%u GB free"), u / 1024, u % 1024 * 10 / 1024);
        else
            p = log_format(p, end, T("%u GB free"), u / 1024);
    }
    *p = 0;
}

static void draw_row(int r, int sel, int mark)
{
    int i = path[depth].top + r, y = ROW_Y0 + 16 * r;
    if (i >= dir_n) {
        lcd_fill(0, y, LCD_W, 16, BG);
        if (!dir_n && !r)
            lcd_text_clip(8, y, lib_shown ? libv_empty() : T("no folder or playable file here"),
                          LCD_W - 8, DIM, BG);
        return;
    }
    const struct entry *e = ent(i);
    uint16_t bg = i == sel ? SEL_BG : BG;
    int dirent = e->flags & F_DIR, top = e->flags & F_VOLROOT;
    int absent = ABSENT(e);
    /* a fixed column for the mark (♪ the track that plays), or the top level's icons; a folder
     * ends with ">" (§147), unless it cannot be opened */
    if (top)
        top_icon(y, e, absent ? DIM : i == sel ? FG : DIR_FG, bg);
    else if (i != mark && fav_find(e) >= 0)
        favourite_mark(y, TITLE_FG, bg);
    else
        list_mark(y, i == mark, bg);
    const char *name = display_name(i);
    int xend = list_text_end(dir_n, ROWS), xmax = dirent ? xend - 12 : xend;
    if (absent)                                 /* the chevron's place, blank */
        lcd_fill(xmax, y, xend - xmax, 16, bg);
    else if (dirent) {
        lcd_fill(xmax, y, 2, 16, bg);
        int w = lcd_glyph(xmax + 2, y, '>', i == sel ? FG : DIM, bg);
        lcd_fill(xmax + 2 + w, y, xend - xmax - 2 - w, 16, bg);
    }
    if (top) {                                  /* its tracks, its free space, "no card" */
        char b[32];
        top_info(b, e);
        int x0 = xmax - (b[0] ? lcd_text_width(b) + 8 : 0);
        if (x0 < xmax)
            text_right(x0, xmax, y, b, DIM, bg);
        xmax = x0;
    }
    uint16_t fg = absent ? DIM : dirent ? DIR_FG : e->size ? FG : DIM;
    if (i == sel && (dirent || e->size)) {
        if (browser_mq.index != i || browser_mq.top != path[depth].top || b_dirty) {
            browser_mq.index = (uint16_t)i;
            browser_mq.top = path[depth].top;
            browser_mq.y = y;
            browser_mq.xmax = xmax;
            browser_mq.fg = fg;
            browser_mq.off = 0;
            browser_mq.t = ticks();
            copy_name(browser_mq.text, name, sizeof browser_mq.text);
            browser_mq.width = lcd_text_width(browser_mq.text);
            if (browser_mq.width <= xmax - 22)
                browser_mq.width = 0;
        }
        if (browser_mq.off)
            lcd_text_scroll(22, y, browser_mq.text, xmax, browser_mq.off, MQ_GAP, 1, fg, bg);
        else
            lcd_text_clip(22, y, browser_mq.text, xmax, fg, bg);
    } else
        lcd_text_clip(22, y, name, xmax, fg, bg);
}

/* "selected/count" right-aligned on the first line */
/* ---- a tree walk (PLAY held on a folder) in the storage task (rework step 3, ETUDE §100): the
 * screen and the music go on; no folder is read by the loop meanwhile (fat.c keeps the folder
 * being walked in a static buffer across the task's yields), so the browser's keys wait ---- */
static struct {
    struct fat_dir d;
    char nm[64];
    int state;                                  /* WALK_* */
    uint32_t t0;
    int resume, found;                          /* a resume (0.99r23): the track plays already */
    struct q_state qs;                          /* its saved queue */
    uint32_t track;                             /* its cluster */
} walk;
enum { WALK_NONE, WALK_RUNNING, WALK_DONE, WALK_FAILED };

static void walk_job(void *arg)
{
    (void)arg;
    if (walk.d.vol == FAT_VOL_SD && sd_open()) {
        walk.state = WALK_FAILED;
        return;
    }
    if (walk.resume) {
        q_from_tree_keep(&walk.d, walk.nm);
        storage_hold(1);                        /* its place found before the loop runs again */
        walk.found = q_resume_fix(&walk.qs, walk.track);
        storage_hold(0);
    } else
        q_from_tree(&walk.d, walk.nm);
    walk.state = WALK_DONE;
}

/* The resume of a tree queue (resume.c): its track plays (q_single), the tree is walked meanwhile;
 * 0, or -1 when the task cannot take it */
int browser_walk_resume(const struct fat_dir *d, const char *nm, const struct q_state *qs,
                        uint32_t track)
{
    if (walk.state != WALK_NONE)
        return -1;
    walk.d = *d;
    copy_name(walk.nm, nm, sizeof walk.nm);
    walk.qs = *qs;
    walk.track = track;
    walk.resume = 1;
    walk.t0 = ticks();
    walk.state = WALK_RUNNING;
    if (storage_submit(walk_job, 0)) {
        walk.state = WALK_NONE;
        walk.resume = 0;
        return -1;
    }
    return 0;
}

int browser_walking(void)
{
    return walk.state == WALK_RUNNING;
}

int browser_walk_poll(void)
{
    if (walk.state == WALK_DONE && walk.resume) {
        walk.state = WALK_NONE;
        walk.resume = 0;
        b_dirty = 1;
        log_printf("ui: resume: tree walk in the storage task: %u ms, the track playing meanwhile",
                   (ticks() - walk.t0) / 1000);
        if (walk.found < 0)
            log_printf("ui: resume: track %x not in the tree queue (%d tracks): from the first",
                       walk.track, q_n);
        else
            log_printf("ui: resume: tree queue under %s, track %d/%d%s", walk.nm, q_cur + 1, q_n,
                       q_n == walk.qs.n ? "" : " (the tree changed: order from here)");
        resume_save_later();                    /* none was written meanwhile */
        return UI_FULL;
    }
    if (walk.state == WALK_DONE) {
        walk.state = WALK_NONE;
        b_dirty = 1;
        log_printf("ui: tree walk in the storage task: %u ms, the loop free meanwhile; storage "
                   "stack %u bytes never used", (ticks() - walk.t0) / 1000, storage_stack_free());
        if (q_n) {
            play_index(0);
            return UI_FULL | UI_TO_PLAYING;
        }
        return UI_FULL;
    }
    if (walk.state == WALK_FAILED) {
        walk.state = WALK_NONE;
        walk.resume = 0;
        dir_load(&path[depth].dir);             /* "SD card (not responding)" ... */
        b_dirty = 1;
        return UI_FULL;
    }
    return 0;
}

static char *count_text(char *b, int sel)
{
    char *p = b;
    if (walk.state == WALK_RUNNING) {
        p = put_str(b, T("reading..."));
        *p = 0;
        return p;
    }
    if (dir_n) {
        p = put_dec(p, (uint32_t)sel + 1);
        *p++ = '/';
    }
    p = put_dec(p, (uint32_t)dir_n);
    if (dir_full)
        *p++ = '+';
    *p = 0;
    return b;
}

static void draw_count(int sel)                 /* "selected/count" in the header */
{
    char b[40];
    count_text(b, sel);
    head_extra(b);
}

/* ---- the fast scroll's letters (ETUDE §155): VOL held 3 s in a list sorted by a name, each
 * step to the first row of the next initial (the one before: back to the start of the initial,
 * then the one before it), shown as a big letter over the list until the key is released ---- */
static int letter_on;                           /* the big letter shown */
static int32_t letter_g, letter_drawn = -1;     /* its group (below), the one drawn (-1: none) */

/* A row's group, in the order of the listing: "#" (digits, signs), a to z, then the other
 * characters (a library's folded code point; a file's other bytes, one group), no name last;
 * -1: a list not sorted by a name */
static int32_t grp(int i)
{
    if (lib_shown) {
        int32_t k = libv_key(i);
        return k < 0 ? -1 : k == 0xffff ? 0x10000 : k < 'a' ? '#' : k;
    }
    int c = lower((uint8_t)ent_name(i)[0]);
    return c < 'a' ? '#' : c <= 'z' ? c : 0x100;
}

static int first_ge(int lo, int hi, int32_t g) /* the first row of [lo, hi) of group >= g */
{
    while (lo < hi) {
        int m = lo + (hi - lo) / 2;
        if (grp(m) < g)
            lo = m + 1;
        else
            hi = m;
    }
    return lo;
}

/* Row i's part of the listing, sorted on its own: a folder's folders, then its files */
static void section(int i, int *s, int *e)
{
    int lo = 0, hi = dir_n;
    *s = 0;
    *e = dir_n;
    if (lib_shown)
        return;
    while (lo < hi) {                           /* the first file */
        int m = lo + (hi - lo) / 2;
        if (ent(m)->flags & F_DIR)
            lo = m + 1;
        else
            hi = m;
    }
    if (i < lo)
        *e = lo;
    else
        *s = lo;
}

static int letter_row(int from, int d)
{
    if (fav_shown)                             /* slot order, not sorted by name */
        return -1;
    int32_t g = grp(from);
    int s, e, to;
    if (g < 0)
        return -1;
    section(from, &s, &e);
    if (d > 0) {
        to = first_ge(from + 1, e, g + 1);      /* (e: the next part's first row) */
        if (to >= dir_n)
            to = dir_n - 1;
    } else {
        to = first_ge(s, from, g);
        if (to == from && from > 0) {           /* at the start of its initial: the one before */
            section(from - 1, &s, &e);
            to = first_ge(s, from - 1, grp(from - 1));
        }
    }
    letter_g = grp(to);
    letter_on = 1;
    if (to != from)
        log_printf("ui: letter %d -> %d of %d", from, to, dir_n);
    return to;
}

/* The letter: a box of 80 x 80 in the middle of the rows, the list around it cleared once */
#define LB_X ((LCD_W - 80) / 2)
#define LB_Y (ROW_Y0 + (16 * ROWS - 80) / 2)
static void draw_letter(void)
{
    if (letter_drawn == letter_g)
        return;
    if (letter_drawn < 0) {
        lcd_fill(0, ROW_Y0, LCD_W, LB_Y - ROW_Y0, BG);
        lcd_fill(0, LB_Y, LB_X, 80, BG);
        lcd_fill(LB_X + 80, LB_Y, LCD_W - LB_X - 80, 80, BG);
        lcd_fill(0, LB_Y + 80, LCD_W, ROW_Y0 + 16 * ROWS - LB_Y - 80, BG);
    }
    letter_drawn = letter_g;
    char b[8];
    int32_t g = letter_g;
    if (g == 0x10000)
        g = '?';
    else if (g == 0x100) {                      /* a file's other bytes: its first character */
        const char *n = ent_name(path[depth].sel);
        g = (int32_t)utf8_next(&n);
    }
    else if (g >= 'a' && g <= 'z')
        g -= 32;
    if (g > 0xffff)
        g = '?';
    char *p = b;
    if (g < 0x80)
        *p++ = (char)g;
    else if (g < 0x800) {
        *p++ = (char)(0xc0 | g >> 6);
        *p++ = (char)(0x80 | (g & 0x3f));
    } else {
        *p++ = (char)(0xe0 | (g >> 12 & 0x0f));
        *p++ = (char)(0x80 | (g >> 6 & 0x3f));
        *p++ = (char)(0x80 | (g & 0x3f));
    }
    *p = 0;
    int x = LB_X + (80 - lcd_text_width_x(b, 4)) / 2;
    if (x < LB_X)
        x = LB_X;
    lcd_fill(LB_X, LB_Y, 80, 8, SEL_BG);
    lcd_fill(LB_X, LB_Y + 8, x - LB_X, 64, SEL_BG);
    lcd_text_clip_x(x, LB_Y + 8, b, LB_X + 80, FG, SEL_BG, 4);
    lcd_fill(LB_X, LB_Y + 72, 80, 8, SEL_BG);
}

void browser_marquee_tick(void)
{
    if (letter_on || !browser_mq.width || browser_mq.index != path[depth].sel ||
        browser_mq.top != path[depth].top)
        return;
    uint32_t now = ticks();
    if (now - browser_mq.t < (browser_mq.off ? MQ_STEP : MQ_PAUSE))
        return;
    browser_mq.off += browser_mq.off ? (int)((now - browser_mq.t) / MQ_STEP) : 1;
    browser_mq.t = now;
    if (browser_mq.off >= browser_mq.width + MQ_GAP)
        browser_mq.off = 0;
    lcd_text_scroll(22, browser_mq.y, browser_mq.text, browser_mq.xmax, browser_mq.off, MQ_GAP, 1,
                    browser_mq.fg, SEL_BG);
}

static void lib_restored(void)                  /* a resume in the library: its list loaded */
{
    if (libv_restore_now()) {
        dir_load(&path[depth].dir);
        if (path[depth].sel >= dir_n)
            path[depth].sel = path[depth].top = 0;
        b_dirty = 1;
    }
}

static void draw_browser_do(void)
{
    lib_restored();
    if (qmsg_on && millis() - qmsg_at >= 2000) {        /* the message's time over: the title */
        qmsg_on = 0;
        b_dirty = 1;
    }
    int sel = path[depth].sel, top = path[depth].top, mark = playing_index();
    if (letter_on && !key_held()) {             /* released: the list again */
        letter_on = 0;
        letter_drawn = -1;
        b_dirty = 1;
    }
    if (letter_on && !b_dirty) {
        draw_letter();
        if (sel != b_sel)
            draw_count(sel);
        b_sel = sel;
        b_top = -1;                             /* (the rows drawn again after) */
        head_status(0);
        return;
    }
    if (!b_dirty && top == b_top) {
        /* the same page: only the rows whose look changed (selection, playing mark) */
        for (int r = 0; r < ROWS; r++) {
            int i = top + r;
            if (i == sel || i == b_sel || i == mark || i == b_mark)
                if ((i == sel) != (i == b_sel) || (i == mark) != (i == b_mark))
                    draw_row(r, sel, mark);
        }
        if (sel != b_sel)
            draw_count(sel);
        b_sel = sel;
        b_mark = mark;
        if (q_playing && player_heard.length_ms)
            progress_bar(ROW_Y0 + 16 * ROWS + 3, 4, player_heard.time_ms, player_heard.length_ms);
        head_status(0);
        return;
    }
    if (b_dirty) {                              /* every band once, nothing cleared first */
        const char *title = depth ? path[depth].name : T("Files");
        uint16_t tfg = TITLE_FG;
        if (qmsg_on)
            title = qmsg, tfg = SK_FG;
        else if (qmode)
            title = T("Queue: PLAY next, MENU add"), tfg = SK_FG;
        char b[40];
        count_text(b, sel);
        head_title(title, tfg, b);
        head_status(1);
    } else
        head_status(0);
    for (int r = 0; r < ROWS; r++)
        draw_row(r, sel, mark);
    list_scrollbar(ROW_Y0, ROWS, top, dir_n);
    if (!b_dirty && sel != b_sel)
        draw_count(sel);
    b_sel = sel;
    b_top = top;
    b_mark = mark;
    /* bottom strip: the progress of what plays (around the bar: background, drawn once) */
    int yb = ROW_Y0 + 16 * ROWS;
    if (q_playing && player_heard.length_ms) {
        if (b_dirty) {
            lcd_fill(0, yb, LCD_W, 3, BG);
            lcd_fill(0, yb + 3, 4, 4, BG);
            lcd_fill(LCD_W - 4, yb + 3, 4, 4, BG);
            lcd_fill(0, yb + 7, LCD_W, LCD_H - yb - 7, BG);
        }
        progress_bar(yb + 3, 4, player_heard.time_ms, player_heard.length_ms);
    } else
        lcd_fill(0, yb, LCD_W, LCD_H - yb, BG);
    b_dirty = 0;
    letter_drawn = -1;                          /* (a page drawn over the letter: it again) */
}

int browser_letter_done(void)                   /* the key released: a frame at once */
{
    return letter_on && !key_held();
}

void draw_browser(void)
{
    const char *pp = perf_begin("draw");
    draw_browser_do();
    perf_end(pp);
}

/* The language changed (settings.c): the names the listings keep (the top level's entries, the
 * path's first levels) taken again; the folder shown, redrawn */
void browser_lang_changed(void)
{
    copy_name(path[0].name, T("Files"), sizeof path[0].name);
    if (depth >= 1)
        copy_name(path[1].name, path[1].dir.vol == VOL_FAV ? T("Favourites") :
                  path[1].dir.vol == FAT_VOL_SD ? T("SD card") : T("Internal memory"),
                  sizeof path[1].name);
    if (!depth)
        dir_load(&path[0].dir);                 /* the top level: no disk read */
    b_dirty = 1;
}

/* The top level, the internal memory's line selected (at power-on with nothing saved, after a
 * USB session or an install: §149) */
void browser_top(void)
{
    depth = 0;
    path[0].sel = 1;
    path[0].top = 0;
    dir_load(&path[0].dir);
    b_dirty = 1;
}

static void enter(int i);

void browser_library(void)
{
    browser_top();
    path[0].sel = 0;                            /* (the library first) */
    enter(0);
}

/* path[1]: the root of a volume */
void path_root(int v)
{
    depth = 1;
    path[0].sel = v == FAT_VOL_SD ? 2 : 1;      /* (the library first) */
    path[0].top = 0;
    fat_root(v, &path[1].dir);
    copy_name(path[1].name, v == FAT_VOL_SD ? T("SD card") : T("Internal memory"),
              sizeof path[1].name);
    path[1].sel = path[1].top = 0;
}

/* The card, set up and mounted on first use (about 40 to 220 ms) */
/* The card set up again at the next access: after a time without the detect switch watched
 * (USB, installer, system screens), the card in may be another one, or taken out and back */
void sd_forget(void)
{
    sdvol.mounted = 0;
    sd.ready = 0;
}

static int sd_open_do(void)
{
    if (sdvol.mounted)
        return 0;
    if (!sd_present())
        return -1;
    uint32_t t0 = ticks();
    if (sd_init()) {
        sd_bad = SD_NOREPLY;
        log_printf("ui: card not readable: no reply (take it out and put it back)");
        return -1;
    }
    if (fat_mount_sd()) {
        sd_bad = SD_NOFS;
        log_printf("ui: card not readable: no FAT32 or exFAT volume");
        return -1;
    }
    sd_bad = 0;
    log_printf("ui: card mounted in %u ms: %s, %u MiB, %u clusters of %u sectors",
               (ticks() - t0) / 1000, sdvol.exfat ? "exFAT" : "FAT32", sd.sectors / 2048,
               sdvol.clusters, sdvol.spc);
    return 0;
}

int sd_card_bad(void)
{
    return sd_bad;
}

int sd_open(void)
{
    const char *pp = perf_begin("card mount");
    int r = sd_open_do();
    perf_end(pp);
    return r;
}

/* A folder of the card could not be read: the top level, "SD card (not responding)" ... */
static void card_failed(void)
{
    if (!sd_bad || !depth || path[depth].dir.vol != FAT_VOL_SD)
        return;
    depth = 0;
    path[0].sel = 2;                            /* the card's line (the library first) */
    path[0].top = 0;
    dir_load(&path[0].dir);
}

static void enter(int i)
{
    const struct entry *e = ent(i);
    struct fat_dir d;
    if (depth + 1 >= DEPTH_MAX || ABSENT(e))
        return;
    dir_of_entry(e, &d);
    b_dirty = 1;
    if (d.vol == FAT_VOL_SD && sd_open()) {
        dir_load(&path[depth].dir);             /* "SD card (not responding)" ... */
        return;
    }
    depth++;
    path[depth].dir = d;
    path[depth].sel = path[depth].top = 0;
    copy_name(path[depth].name, ent_name(i), sizeof path[depth].name);
    dir_load(&d);
    card_failed();
    resume_save_later();
}

static void leave(void)
{
    if (!depth)
        return;
    depth--;
    dir_load(&path[depth].dir);
    card_failed();
    b_dirty = 1;
    resume_save_later();
}

/* The card-detect switch, every 250 ms, a change taken after two equal reads. Removed: what
 * plays from it stops, the browser leaves it. Returns 1 when the screen must be drawn again, 2
 * when what played stopped (the browser is shown). */
int sd_watch(void)
{
    static int seen = -1, count;
    static uint32_t t;
    if (millis() - t < 250)
        return 0;
    t = millis();
    int in = sd_present();
    if (seen < 0 || in == seen) {
        seen = in;
        count = 0;
        return 0;
    }
    if (++count < 2)
        return 0;
    seen = in;
    count = 0;
    log_printf("ui: card %s", in ? "inserted" : "removed");
    sd_forget();
    sd_bad = 0;
    if (in && (!q_playing || audio_paused))
        sd_open();                              /* nothing heard: mounted at once (§106); */
                                                /* while music plays: at its first use */
    int stopped = 0;
    if (!in && q_on_sd() && q_is_file()) {      /* a file queue (§128): its card's tracks */
        const struct entry *ce = q_cur < q_n ? q_ent(q_cur) : 0;      /* passed over */
        if (ce && (ce->flags & F_SD) && (q_playing || player_is_open())) {
            play_stop(STOP_NOW);
            parked = 0;
            int nx = q_next_index(q_cur, 1);
            if (nx >= 0)
                play_index(nx);
            stopped = !q_playing;
        }
    } else if (!in && q_on_sd()) {
        if (q_playing || player_is_open())
            play_stop(STOP_NOW);
        parked = 0;
        q_clear();
        stopped = 1;
    }
    if (!in && depth && path[1].dir.vol == FAT_VOL_SD)
        depth = 0;
    libv_card_changed();                        /* the library's views: the card's tracks */
    if (depth && (path[depth].dir.vol == VOL_LIB || path[depth].dir.vol == VOL_FAV))
        dir_load(&path[depth].dir);
    if (!depth)
        dir_load(&path[0].dir);
    if (path[depth].sel >= dir_n)
        path[depth].sel = path[depth].top = 0;
    b_dirty = 1;
    resume_save_later();
    return 1 + stopped;
}

static void move(int d, int ev)
{
    list_step(&path[depth].sel, &path[depth].top, dir_n, ROWS, d, ev, letter_row);
}

/* A key on the browser: VOL+/VOL- move, BACK goes up, PLAY opens a folder or plays the file and
 * those after it, PLAY held on a folder plays all that is under it. Returns UI_* (ui_priv.h). */
/* ---- the queue mode (ETUDE §128): VOL+ and VOL- together; PLAY puts the row next, MENU adds it
 * at the end, PLAY held opens a folder or a list, BACK leaves the mode ---- */
int browser_qmode(void)
{
    return qmode;
}

int browser_chord(void)
{
    qmode = !qmode && depth > 0;                /* (not at the top level) */
    b_dirty = 1;
    return UI_FULL;
}

static void queue_row(int sel, int next)
{
    static struct q_src s __attribute__((section(".screenram")));  /* (not the BSS) */
    const struct entry *e = ent(sel);
    if ((e->flags & F_VOLROOT) || ((e->flags & F_DIR) && lib_shown &&
                                   (e->cluster == LIBV_UPDATE || e->cluster == LIBV_INFO)))
        return;
    if (e->flags & F_DIR) {
        if (lib_shown) {
            s.type = QS_LIB;
            s.kind = (int)e->cluster;
            s.param = e->size;
        } else {
            s.type = QS_FOLDER;
            dir_of_entry(e, &s.d);
            if (s.d.vol == FAT_VOL_SD && sd_open())
                return;
        }
    } else {
        if (!e->size)
            return;
        s.type = QS_ONE;
        s.e = *e;
        copy_name(s.name, ent_name(sel), sizeof s.name);   /* (a library row: its title) */
    }
    int was = q_n;
    int r = q_add(&s, next);
    char *end = qmsg + sizeof qmsg - 1;
    char *p = r == Q_EFULL ? log_format(qmsg, end, "%s", T("The queue is full")) :
              r < 0 ? log_format(qmsg, end, "%s", T("No room for NEWFWQ.DAT")) :
              log_format(qmsg, end, next ? T("Next: %d tracks") :
                         T("Added: %d tracks"), r);
    *p = 0;
    qmsg_at = millis();
    qmsg_on = 1;
    b_dirty = 1;
    if (r > 0 && !was) {                        /* nothing queued before: it plays */
        play_index(0);
    }
    resume_save_later();
}

static void favourite_note(int result)
{
    const char *s = result == 1 ? T("Favourite added") :
                    result == 0 ? T("Favourite removed") :
                    result == -2 ? T("Favourites need NEWFWLOG.TXT (32 KiB)") :
                    result == -3 ? T("The favourites list is full") : T("Cannot save favourite");
    copy_name(qmsg, s, sizeof qmsg);
    qmsg_at = millis();
    qmsg_on = 1;
    b_dirty = 1;
}

static void favourite_toggle_row(int i)
{
    int r = fav_toggle(ent(i), ent_name(i));
    favourite_note(r);
    if (fav_shown && r == 0) {
        int sel = path[depth].sel;
        dir_load(&path[depth].dir);
        if (sel >= dir_n && sel > 0)
            sel--;
        path[depth].sel = sel;
        if (path[depth].top > sel)
            path[depth].top = sel;
    }
}

int browser_key(const struct key_ev *e)
{
    int k = e->key, ev = e->type;
    lib_restored();
    if (qmode) {
        if (k == KEY_BACK && ev == EV_PRESS) {
            qmode = 0;
            b_dirty = 1;
            return UI_FULL;
        }
        if (dir_n && k == KEY_PLAY && ev == EV_PRESS) {
            queue_row(path[depth].sel, 1);
            return UI_FULL;
        }
        if (dir_n && k == KEY_MENU && ev == EV_PRESS) {
            queue_row(path[depth].sel, 0);
            return UI_FULL;
        }
        if (dir_n && k == KEY_PLAY && ev == EV_LONG && (ent(path[depth].sel)->flags & F_DIR)) {
            enter(path[depth].sel);             /* held: open it (the mode kept) */
            return UI_FULL;
        }
        if (k != KEY_VOLUP && k != KEY_VOLDOWN)
            return UI_FULL;
    }
    if (k == KEY_VOLUP)
        move(-1, ev);
    else if (k == KEY_VOLDOWN)
        move(1, ev);
    else if (k == KEY_BACK && ev == EV_PRESS && !depth)
        scr_push(&menu_screen);                 /* nothing above the top level: the menu (§152) */
    else if (k == KEY_BACK && ev == EV_PRESS)
        leave();
    else if (k == KEY_PLAY && dir_n && fav_shown) {
        int sel = path[depth].sel;
        if (ev == EV_PRESS) {
            if (q_from_favs(sel, path[depth].name)) {
                play_index(q_cur);
                return UI_FULL | UI_TO_PLAYING;
            }
        } else if (ev == EV_LONG) {
            favourite_toggle_row(sel);
        }
    } else if (k == KEY_PLAY && dir_n && lib_shown) {   /* a library list (ETUDE §127) */
        int sel = path[depth].sel;
        const struct entry *le = ent(sel);
        if (le->cluster == LIBV_INFO && (le->flags & F_DIR))
            return UI_FULL;
        if (le->cluster == LIBV_UPDATE && (le->flags & F_DIR)) {
            if (ev == EV_PRESS) {               /* the library updated (its own screen), then */
                resume_save_later();            /* shown again from its top (§129) */
                lib_update();
                depth = 1;
                path[1].sel = path[1].top = 0;
                dir_load(&path[1].dir);
                b_dirty = 1;
            }
            return UI_FULL;
        }
        if ((le->flags & F_DIR) && ev == EV_PRESS)
            enter(sel);
        else if ((le->flags & F_DIR) && ev == EV_LONG) {
            char nm[64];                        /* held on a list: all its tracks (§128) */
            copy_name(nm, ent_name(sel), sizeof nm);
            q_from_lib((int)le->cluster, le->size, -1, nm);
            if (q_n) {
                play_index(q_cur);
                return UI_FULL | UI_TO_PLAYING;
            }
        } else if (!(le->flags & F_DIR) && ev == EV_LONG) {
            favourite_toggle_row(sel);
        } else if (!(le->flags & F_DIR) && ev == EV_PRESS) {
            if (parked && q_cur < q_n && q_ent(q_cur) && same_file(le, q_ent(q_cur)))
                player_seek_hint(parked_ms);    /* the parked track: where it was */
            q_from_lib((int)path[depth].dir.cluster, path[depth].dir.size, sel,
                       path[depth].name);
            if (q_n) {
                play_index(q_cur);
                return UI_FULL | UI_TO_PLAYING;
            }
        }
    } else if (k == KEY_PLAY && dir_n) {
        int sel = path[depth].sel;
        const struct entry *se = ent(sel);
        if (ABSENT(se))                   /* no card: nothing to open */
            return UI_FULL;
        if ((se->flags & F_DIR) && ev == EV_PRESS)
            enter(sel);
        else if ((se->flags & (F_DIR | F_FAV)) == (F_DIR | F_FAV) && ev == EV_LONG) {
            if (sd_present() && !sd_bad)
                sd_open();
            fav_view_load();
            if (q_from_favs(-1, T("Favourites"))) {
                play_index(q_cur);
                return UI_FULL | UI_TO_PLAYING;
            }
        } else if (se->flags & F_DIR) {
            char nm[64];                        /* held on a folder: all that is under it */
            copy_name(nm, ent_name(sel), sizeof nm);
            struct fat_dir d;
            dir_of_entry(ent(sel), &d);
            b_dirty = 1;
            if (walk.state == WALK_NONE) {      /* in the storage task: the loop free meanwhile */
                walk.d = d;
                copy_name(walk.nm, nm, sizeof walk.nm);
                walk.t0 = ticks();
                walk.state = WALK_RUNNING;
                if (storage_submit(walk_job, 0))
                    walk.state = WALK_NONE;
            }
        } else if (ev == EV_LONG) {
            favourite_toggle_row(sel);
        } else if (ev == EV_PRESS && !se->size) {
            play_failed(ent_name(sel), Q_EEMPTY); /* empty (grey): not played, the queue kept */
        } else if (ev == EV_PRESS) {
            if (parked && q_cur < q_n && q_ent(q_cur) && same_file(ent(sel), q_ent(q_cur)))
                player_seek_hint(parked_ms);    /* the parked track: where it was */
            q_from_dir(sel);
            play_index(q_cur);
            return UI_FULL | UI_TO_PLAYING;
        }
    }
    return UI_FULL;
}
