/* Shared state and functions of the user interface modules (ETUDE §25, §42):
 *   ui.c         the main loop: keys to the screen shown, drawing, power saving
 *   browser.c    top level, folder listings, path, microSD card, browser screen and keys
 *   queue.c      play queue and play modes
 *   playback.c   tracks from the queue: open, chain, skip, stop, park, volume, ReplayGain, seek
 *   playscreen.c the play screen and its keys
 *   menu.c       main menu, date and time screen
 *   settings.c   settings: their screen, values and storage (with the resume state)
 *   resume.c     resume state
 *   uidraw.c     drawing helpers */
#ifndef UI_PRIV_H
#define UI_PRIV_H

#include <stdint.h>
#include "audio.h"
#include "board.h"
#include "fat.h"
#include "hifi.h"
#include "hifi_proto.h"
#include "keys.h"
#include "lcd.h"
#include "log.h"
#include "player.h"
#include "perf.h"
#include "rtc.h"
#include "sd.h"
#include "sys.h"
#include "tags.h"
#include "ui.h"

#define TITLE_FG RGB(255, 210, 90)
#define DIR_FG   RGB(140, 200, 255)
#define BAR_FG   RGB(90, 160, 255)
#define SK_FG    RGB(255, 150, 60)              /* the seek target */
#define RG_TRACK_BG RGB(240, 200, 0)            /* ReplayGain of the track (not the album) */

/* What a key handler asks of the main loop */
#define UI_FULL       1                         /* draw the screen in full */
#define UI_QUICK      2                         /* redraw its bands soon */
#define UI_TO_PLAYING 4                         /* show the play screen */

/* The stack of screens above the browser and the play screen (ui.c, ETUDE §99): the main loop
 * gives the top one its keys and lets it draw what changed, each pass; the screens that stop the
 * music (USB, install, sound card, system) still run their own loops, called from the menu */
enum { SCR_STAY, SCR_POP };
struct screen {
    void (*enter)(void);                /* pushed: from its start */
    void (*shown)(void);                /* on top again (the one above it closed): all redrawn */
    int (*key)(const struct key_ev *e); /* SCR_STAY or SCR_POP */
    int (*draw)(void);                  /* each pass, the screen on: what changed; SCR_POP too */
};
void scr_push(const struct screen *s);

/* ---- browser.c: listing entries (also the queue's) ---- */
#define DIR_MAX   1000
#define F_DIR     0x8000
#define F_SD      0x4000                        /* on the card (else the internal volume) */
#define F_CONTIG  0x2000                        /* exFAT "no FAT chain" */
#define F_VOLROOT 0x1000                        /* the top level: a volume */
#define F_OTHER   0x0800                        /* a file queue's track of another card, or of a
                                                 * card not in (qfile.c): passed over (§128) */
#define F_CODEC   0x07ff
#define NAME_KEEP 72                            /* bytes of a name kept (the screen shows ~40) */
struct entry {
    uint32_t cluster, size;
    uint16_t name;              /* offset in the pool */
    uint16_t flags;             /* F_DIR, or the codec; F_SD, F_CONTIG, F_VOLROOT */
};
struct dir_buf {
    struct entry e[DIR_MAX];
    uint16_t order[DIR_MAX];
    char pool[81920];
};
/* A folder listing on a buffer of its own: the folder shown (browser.c), the queue's (queue.c) */
struct listing {
    struct entry *e;
    uint16_t *order;                            /* e by the sort order */
    char *pool;
    uint32_t max, pool_size, used;
    int n, full;
    int skip_empty;                             /* empty files left out (the queue) */
    int quiet;                                  /* no ui_background() while reading: a short
                                                   read from within the playback (the queue) */
};
int list_load(struct listing *l, const struct fat_dir *d);
extern int dir_n;
const struct entry *ent(int i);
int dir_load(const struct fat_dir *d);
void dir_of_entry(const struct entry *e, struct fat_dir *d);

#define VOL_TOP   2                             /* fat_dir.vol of the top level */
#define VOL_LIB   3                             /* of a library list (libbrowse.c) */
#define F_LIB     0x0001                        /* with F_DIR: a library list (cluster: its
                                                 * kind, size: its param) */
#define F_ABSENT  0x0002                        /* with F_VOLROOT: the card's line, no card */
#define ABSENT(e) (((e)->flags & (F_VOLROOT | F_ABSENT)) == (F_VOLROOT | F_ABSENT))  /* (a file's */
                                                /* codec uses the bit) */
#define F_FAV     0x0004                        /* with F_VOLROOT: the favourites list */
#define LIBV_UPDATE 99                          /* an F_LIB row that updates the library */
#define VOL_FAV   4                             /* the browser's synthetic favourites list */
#define LIBV_INFO   98                          /* an F_LIB row that says something only */
#define DEPTH_MAX 16
struct path_level {
    struct fat_dir dir;         /* path[0]: the top level (VOL_TOP), path[1]: a volume's root */
    int sel, top;
    char name[64];
};
extern struct path_level path[DEPTH_MAX];
extern int depth;                               /* path[depth] is the folder shown */
void copy_name(char *d, const char *s, int max);
void path_root(int v);                          /* path[1]: the root of a volume */
void browser_lib_changed(void); /* the library updated: its tracks read again (top level) */
void browser_top(void);         /* the top level, the internal memory selected */
void browser_library(void);     /* the library's lists, from their top (the main menu) */
int sd_open(void);                              /* the card set up and mounted, 0: ready */
int sd_card_bad(void);                          /* the card in failed to mount (until changed) */
void sd_forget(void);                           /* set up again at the next access */
/* the detect switch: 1 redraw, 2 playback stopped */
int sd_watch(void);

#define ROWS   9
#define ROW_Y0 18
extern int b_dirty;                             /* the browser page must be drawn again */
void draw_browser(void);
/* A line too long scrolls (the play screen, the browser's selected row): still MQ_PAUSE us at
 * the start, then 1 pixel every MQ_STEP us, round and round with a gap of MQ_GAP pixels */
#define MQ_GAP   32
#define MQ_PAUSE 1500000u
#define MQ_STEP  33000u
void browser_marquee_tick(void);
void browser_lang_changed(void);                /* the volumes' names again, in the new language */
int browser_walking(void);                      /* a tree walk runs in the storage task */
int browser_walk_poll(void);                    /* its end: UI_* (playing from its first track) */
void browser_title_drain(void);                  /* before a foreground tag read */
void fav_load(void);
int fav_find(const struct entry *e);
int fav_toggle(const struct entry *e, const char *name);
int fav_view_load(void);
const struct entry *fav_view_entry(int i);
const char *fav_view_name(int i);
struct q_state;
int browser_walk_resume(const struct fat_dir *d, const char *nm, const struct q_state *qs,
                        uint32_t track);        /* a resume: its track plays meanwhile */
int browser_key(const struct key_ev *e);
int browser_qmode(void);                        /* the queue mode is on (§128) */
int browser_chord(void);                        /* VOL+ and VOL- together: the mode on or off */

/* ---- libbrowse.c: the library's lists as the browser's folders (ETUDE §127) ---- */
int libv_load(int kind, uint32_t param);        /* a list shown: its rows */
const char *libv_name(int i);
const struct entry *libv_ent(int i);
int32_t libv_key(int i);
int browser_letter_done(void);
const char *libv_empty(void);                   /* what an empty list shows */
void libv_close(void);                          /* the index changed: opened again when used */
void libv_card_changed(void);                   /* the card in or out: the views set up again */
void libv_restore(void);                        /* a resume in the library: its lists' names */
int libv_restore_now(void);                     /* ...done now (the browser's first use): 1 */
/* The tracks of a list (or of all the lists a row opens: an artist's albums...) into ids: their
 * count; *sd: some on the card */
uint32_t libv_collect(int kind, uint32_t param, uint16_t *ids, int max, int *on_sd);
int libv_track_id(uint32_t id, struct entry *e, char *name, int max);  /* a track: 0, or -1 */

/* ---- queue.c ---- */
#define Q_DIRS 4000                             /* folders with tracks in the queue (§79) */
extern int q_n, q_cur, q_playing, q_errors;
extern char q_folder[64];                       /* the folder played (its name) */
extern int q_dec;                               /* the track core B decodes; q_cur: the one heard */
enum { MODE_ORDER, MODE_REPEAT_ALL, MODE_REPEAT_ONE, MODE_SHUFFLE, MODE_COUNT };
extern int play_mode;
extern uint32_t rnd;
int q_next_index(int i, int user);              /* the track after i, or -1: end of the queue */
int q_prev_index(int i);                        /* the track before i (BACK), or -1 */
void q_shuffle_new(int from);                   /* another shuffled order, from track 'from' */
void q_from_dir(int start);
void q_from_tree(const struct fat_dir *top, const char *name);
/* A queue made by PLAY held, for the resume state: the folder held and the shuffled order */
struct q_state {
    uint32_t cluster, size, seed, base;
    uint8_t vol, contig, tree, pad;
    int32_t cur, n;
};
int q_state_get(struct q_state *s);             /* 1 when the queue is a tree */
int q_state_set(const struct q_state *s, const char *name);    /* rebuilt: 0, else -1 */
void q_single(const struct entry *e, const char *name, const char *folder);  /* one track */
void q_from_tree_keep(const struct fat_dir *top, const char *name);  /* that track kept meanwhile */
int q_resume_fix(const struct q_state *s, uint32_t track);     /* its index found again, or -1 */
void q_clear(void);
int q_on_sd(void);                              /* the queue is on the card */
/* A library list from its track 'start' (-1: PLAY held, the first or anywhere in shuffle); kept
 * in NEWFWQ.DAT once written there (the storage task) */
void q_from_lib(int kind, uint32_t param, int start, const char *name);
int q_from_favs(int start, const char *name);     /* 1 with a new queue, 0 if the list is empty */
int q_is_lib(void);                             /* a library list not yet in the file */
int q_is_file(void);                            /* the queue is NEWFWQ.DAT's */
/* The queue mode (ETUDE §128): tracks added at the end, or put next */
enum { QS_ONE, QS_FOLDER, QS_LIB };
struct q_src {
    int type;
    struct entry e;                             /* QS_ONE: the track */
    char name[NAME_KEEP + 1];
    struct fat_dir d;                           /* QS_FOLDER: its files */
    int kind;                                   /* QS_LIB: a list (libbrowse.c) */
    uint32_t param;
};
#define Q_ENOFILE (-61)                         /* NEWFWQ.DAT not usable */
#define Q_EFULL   (-62)                         /* more than QF_MAX tracks */
int q_add(const struct q_src *s, int next);     /* the tracks added, or Q_E* */
void q_clear_keep(void);                        /* emptied, the track playing kept */
struct q_fstate {
    uint32_t gen, seed, base;
    int32_t cur, n, un_anchor, un_at, un_n;
};
void q_file_state(struct q_fstate *s);
int q_file_resume(const struct q_fstate *s, const char *name);    /* 0, or -1: not that queue */
/* Track i: its entry and name (read again from its folder when needed; 0 / "" if unreadable) */
const struct entry *q_ent(int i);
const char *q_name(int i);
void q_set_codec(int i, uint32_t codec);

/* ---- playback.c ---- */
extern struct tags tg;                          /* of the track heard */
extern uint32_t heard_gen;                      /* goes up when the track heard changes */
enum { RG_MODE_ALBUM, RG_MODE_TRACK, RG_MODE_OFF, RG_MODE_AUTO, RG_MODES };   /* as saved */
extern const char *const rg_names[RG_MODES];
extern int rg_mode, rg_steps, rg_tag, rg_src;
void rg_apply(void);
unsigned battery_shown(void);                  /* the battery percent shown (ui.c) */
unsigned battery_avg_mv(void);                 /* its voltage, a mean of about a minute */
extern int parked;
extern uint32_t parked_ms, parked_len;
enum { STOP_NOW, STOP_SKIP, STOP_DRAIN };
void play_stop(int how);
void play_index(int i);
void play_step(int i, int step);
void play_park_start(int i);
#define Q_EEMPTY (-60)                          /* an empty file (0 bytes) */
#define Q_EABSENT (-63)                         /* on a card that is not in: passed over */
extern char fail_name[64];                      /* nothing could be played: the banner */
extern int fail_code, fail_due;
extern uint32_t fail_why;
void play_failed(const char *name, int code);
/* What went wrong and what to do, for the "Cannot play" screen (code: a player error) */
void fail_text(int code, uint32_t why, const char **what, const char **hint);
void volume(int d);
#ifndef SEEK_IDLE_MS
#define SEEK_IDLE_MS 2000u
#endif
extern int sk_on, sk_cur;
extern uint32_t sk_ms, sk_from, sk_key_ms;
uint32_t now_ms(void);                          /* the position shown */
uint32_t len_ms(void);                          /* the length shown */
void seek_begin(void);
void seek_move(int d, int repeat);
void seek_end(int go);

/* ---- playscreen.c ---- */
void draw_playing(int full);
void marquee_tick(void);
int play_key(const struct key_ev *e);
int seek_key(const struct key_ev *e);

/* ---- menu.c ---- */
enum { M_FILES, M_PLAYING, M_QUEUE, M_SETTINGS, M_LIBRARY, M_INFO, M_USB_RO, M_USB_RW, M_USB_DAC,
       M_INSTALL, M_SYSTEM, M_LOADER };            /* menu_choice (menu.c): from M_USB_RO on, the */
                                                /* player stopped first (ui.c) */
extern const struct screen info_screen;         /* System, Information (menu.c) */
extern const uint8_t ic_lib[];                  /* the library's icon (browser.c) */
char *bat_time_text(char *p, char *end, int pct);   /* the music left: "11h", "45m" (uidraw.c) */
extern const struct screen menu_screen, clock_screen, queue_screen;
extern int menu_choice;              /* the main menu's choice once closed, -1: none */

/* ---- uac.c ---- */
void uac_mode(void);            /* the USB sound card, until BACK held or the cable is out */

/* ---- settings.c ---- */
enum { START_PLAY, START_PAUSED, START_BROWSER, START_COUNT };
enum { BAT_ICON, BAT_PCT, BAT_TIME, BAT_COUNT };    /* the header's battery: what it shows */
struct settings {
    uint8_t screen;                             /* screen off after: an index (settings.c) */
    uint8_t bright;                             /* backlight, step 1 to 10 (settings.c) */
    uint8_t names;                              /* play screen: the file name, not the tags */
    uint8_t start;                              /* at power on: START_* */
    uint8_t auto_off;                           /* power off when idle: an index */
    uint8_t swap_vol;                           /* VOL+ and VOL- swapped (the volume) */
    int8_t rg_pre;                              /* ReplayGain preamp, dB */
    uint8_t uac_vol;                            /* USB sound card's volume + 1, 0: the playback's */
    /* USB sound card: the keys sent to the host (HID) */
    uint8_t uac_remote;
    char lang[8];                               /* the interface's language: its code (lang.h), */
                                                /* "" English (0.101) */
    uint8_t hide_clock;                         /* the clock not shown (§120): 0 in a block of */
                                                /* 0.101 (its padding byte), shown */
    uint8_t bat_show;                           /* BAT_*: 0 in a block of 0.102 to 0.104 */
    uint8_t list_title;                         /* browser: show a track's title tag */
    uint8_t long_vol;                           /* hold VOL to skip tracks */
};
#define SET_V2_BYTES 9                          /* the values up to uac_remote (version 2) */
extern struct settings cfg;
extern uint32_t sleep_at;                       /* the sleep timer ends (millis), 0: off */
uint32_t screen_timeout_us(void);               /* 0xffffffff: never */
uint32_t auto_off_ms(void);                     /* 0: never */
void sleep_cancel(void);
extern const struct screen settings_screen;
uint32_t settings_put(uint32_t *w);             /* into the state sector (64 words): its sum */
void settings_get(const uint32_t *w);           /* from it, when valid; then applied */

/* ---- libui.c (ETUDE §126) ---- */
int lib_status(void);           /* the tracks of the library's index, -1: none */
int lib_update(void);           /* the update screen (the player stopped): 0, or < 0 (LB_*) */
/* The free space of a volume (FAT_VOL_INT, FAT_VOL_SD), counted at the library's update and kept
 * in the resume state with the volume's serial: MiB, or -1 (not counted, or another volume) */
int32_t space_free_mib(int v);
uint32_t space_put(uint32_t *w);                /* into the state sector (8 words): its sum */
void space_get(const uint32_t *w);

/* ---- resume.c ---- */
void resume_save(void);
void resume_save_later(void);   /* the same, written by the loop after the frame */
void resume_flush(void);        /* that save, now, if one is asked */
void resume_load(void);

/* ---- uidraw.c ---- */
extern int clock_min;
char *fmt_time(char *p, uint32_t ms);
int bar_x(uint32_t pos, uint32_t len);
void progress_bar(int y, int h, uint32_t pos, uint32_t len);
void text_right(int x0, int x1, int y, const char *s, uint16_t fg, uint16_t bg);
void draw_clock(int x0, int x1, int force);
void head_title(const char *title, uint16_t fg, const char *extra);  /* the header (§147) */
void head_extra(const char *extra);
void head_status(int force);

#endif
