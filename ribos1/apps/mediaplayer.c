/* RibOS - Media Player: plays WAV files (8 or 16 bits, mono or stereo, any
 * rate: they are converted to 48 kHz stereo as they play) from
 * Documents\Music, and a few tunes it makes itself from notes. There's a
 * playlist, play/pause, stop, previous and next, a progress bar, a volume
 * slider and a level meter. */
#include "apps.h"
#include "fs.h"

#define MUSIC_DIR "Documents/Music"
#define MAX_TRACKS 64
#define CHUNK 2400                          /* frames handed to the sound card at a time (50 ms) */

/* the built-in tunes: notes as semitones from A4 (99 = rest), with lengths in sixteenths */
typedef struct { const char *name; int tempo; const int8_t (*notes)[2]; int n; int wave; } tune_t;
static const int8_t tune_morning[][2] = {
    { 3, 4 }, { 7, 4 }, { 10, 4 }, { 15, 8 }, { 14, 4 }, { 10, 4 }, { 12, 8 }, { 7, 4 }, { 10, 4 }, { 8, 4 },
    { 7, 4 }, { 3, 8 }, { 5, 4 }, { 7, 4 }, { 10, 8 }, { 8, 4 }, { 5, 4 }, { 3, 12 }, { 99, 4 },
    { 3, 4 }, { 7, 4 }, { 10, 4 }, { 15, 8 }, { 17, 4 }, { 15, 4 }, { 14, 8 }, { 10, 4 }, { 12, 4 }, { 14, 4 },
    { 15, 16 },
};
static const int8_t tune_waltz[][2] = {
    { 0, 4 }, { 4, 2 }, { 7, 2 }, { 12, 4 }, { 11, 4 }, { 7, 4 }, { 9, 4 }, { 5, 4 }, { 9, 4 }, { 12, 4 },
    { 11, 4 }, { 7, 4 }, { 4, 4 }, { 2, 4 }, { 5, 4 }, { 4, 8 }, { 99, 4 }, { 0, 4 }, { 4, 2 }, { 7, 2 },
    { 12, 4 }, { 14, 4 }, { 16, 4 }, { 17, 4 }, { 16, 4 }, { 14, 4 }, { 12, 12 },
};
static const int8_t tune_scale[][2] = {
    { -9, 2 }, { -7, 2 }, { -5, 2 }, { -4, 2 }, { -2, 2 }, { 0, 2 }, { 2, 2 }, { 3, 4 }, { 99, 2 },
    { 3, 2 }, { 2, 2 }, { 0, 2 }, { -2, 2 }, { -4, 2 }, { -5, 2 }, { -7, 2 }, { -9, 6 },
};
static const tune_t tunes[] = {
    { "RibOS Morning (built in)", 112, tune_morning, ARRAY_SIZE(tune_morning), 0 },
    { "Little Waltz (built in)", 150, tune_waltz, ARRAY_SIZE(tune_waltz), 1 },
    { "Scale (built in)", 180, tune_scale, ARRAY_SIZE(tune_scale), 0 },
};
#define NTUNES ((int)ARRAY_SIZE(tunes))

typedef struct {
    char names[MAX_TRACKS][FS_NAME_MAX + 1];
    char paths[MAX_TRACKS][FS_PATH_MAX];
    int ntracks, sel, playing;              /* playing: a track number, or -1 */
    bool paused;
    /* the decoded sound of the track playing: 48 kHz stereo */
    int16_t *pcm;
    uint32_t frames, pos;
    int level_l, level_r;
    bool dragging_vol;
    int pressed;
    char error[96];
} mp_t;

/* ---- getting sound ----------------------------------------------------------------------- */

static int16_t *make_tune(const tune_t *t, uint32_t *frames)
{
    uint32_t sixteenth = 48000 * 60 / t->tempo / 4, total = 0;
    for (int i = 0; i < t->n; i++)
        total += sixteenth * t->notes[i][1];
    total += 48000 / 2;
    int16_t *pcm = kmalloc(total * 4);
    if (!pcm)
        return NULL;
    memset(pcm, 0, total * 4);
    uint32_t at = 0;
    for (int i = 0; i < t->n; i++) {
        uint32_t len = sixteenth * t->notes[i][1];
        if (t->notes[i][0] != 99) {
            double f = 440.0;
            int semis = t->notes[i][0];
            for (int k = 0; k < (semis < 0 ? -semis : semis); k++)
                f = semis < 0 ? f / 1.0594630943592953 : f * 1.0594630943592953;
            double phase = 0, step = f / 48000.0;
            for (uint32_t k = 0; k < len + 4800 && at + k < total; k++) {
                /* a soft attack and a long fade: a bell-ish tone, with an octave above */
                double env = k < 400 ? k / 400.0 : 1.0;
                double decay = 1.0 / (1.0 + k / 6000.0);
                if (k >= len)
                    env *= 1.0 - (k - len) / 4800.0;
                double s = t->wave ? (phase < 0.5 ? 1.0 : -1.0) * 0.25 + k_sin(phase * 6.283185307) * 0.5
                                   : k_sin(phase * 6.283185307) * 0.7 + k_sin(phase * 12.56637061) * 0.2;
                int v = (int)(s * env * decay * 9000);
                int32_t l = pcm[(at + k) * 2] + v, r = pcm[(at + k) * 2 + 1] + v;
                pcm[(at + k) * 2] = (int16_t)CLAMP(l, -32767, 32767);
                pcm[(at + k) * 2 + 1] = (int16_t)CLAMP(r, -32767, 32767);
                phase += step;
                if (phase >= 1.0)
                    phase -= 1.0;
            }
        }
        at += len;
    }
    *frames = total;
    return pcm;
}

static uint32_t rd32le(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rd16le(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

/* a WAV file, converted to 48 kHz stereo 16-bit */
static int16_t *load_wav(const char *path, uint32_t *frames, char *err, size_t n)
{
    file_t *f = fs_find(path);
    if (!f || !f->data || f->size < 44 || memcmp(f->data, "RIFF", 4) || memcmp(f->data + 8, "WAVE", 4)) {
        strlcpy(err, "This isn't a WAV file RibOS can play.", n);
        return NULL;
    }
    const uint8_t *p = f->data + 12, *end = f->data + f->size, *data = NULL;
    uint32_t data_len = 0, rate = 0;
    int channels = 0, bits = 0, format = 0;
    while (p + 8 <= end) {
        uint32_t len = rd32le(p + 4);
        if (!memcmp(p, "fmt ", 4) && len >= 16) {
            format = rd16le(p + 8);
            channels = rd16le(p + 10);
            rate = rd32le(p + 12);
            bits = rd16le(p + 22);
        } else if (!memcmp(p, "data", 4)) {
            data = p + 8;
            data_len = (uint32_t)MIN((uint64_t)len, (uint64_t)(end - data));
            break;
        }
        p += 8 + len + (len & 1);
    }
    if (!data || format != 1 || (bits != 8 && bits != 16) || channels < 1 || channels > 2 || rate < 4000 ||
        rate > 192000) {
        strlcpy(err, "Only plain PCM WAV files (8 or 16 bits, mono or stereo) can play.", n);
        return NULL;
    }
    uint32_t in_frames = data_len / (channels * bits / 8);
    uint64_t out = (uint64_t)in_frames * 48000 / rate;
    if (out > 48000ull * 60 * 15) {
        strlcpy(err, "The file is longer than 15 minutes.", n);
        return NULL;
    }
    int16_t *pcm = kmalloc(out * 4 + 4);
    if (!pcm) {
        strlcpy(err, "There isn't enough memory for this file.", n);
        return NULL;
    }
    for (uint64_t i = 0; i < out; i++) {
        uint32_t src = (uint32_t)(i * rate / 48000);
        for (int c = 0; c < 2; c++) {
            int ch = channels == 2 ? c : 0;
            const uint8_t *s = data + (src * channels + ch) * (bits / 8);
            int16_t v = bits == 16 ? (int16_t)rd16le(s) : (int16_t)((s[0] - 128) << 8);
            pcm[i * 2 + c] = v;
        }
    }
    *frames = (uint32_t)out;
    return pcm;
}

static void scan(mp_t *m)
{
    m->ntracks = 0;
    for (int i = 0; i < NTUNES; i++) {
        strlcpy(m->names[m->ntracks], tunes[i].name, sizeof m->names[0]);
        m->paths[m->ntracks][0] = 0;
        m->ntracks++;
    }
    file_t *list[FS_MAX_FILES];
    int n = fs_list(MUSIC_DIR, list, FS_MAX_FILES, false);
    for (int i = 0; i < n && m->ntracks < MAX_TRACKS; i++) {
        const char *base = fs_basename(list[i]->name), *dot = strrchr(base, '.');
        if (list[i]->dir || !dot || strcasecmp(dot, ".wav"))
            continue;
        strlcpy(m->names[m->ntracks], base, sizeof m->names[0]);
        strlcpy(m->paths[m->ntracks], list[i]->name, sizeof m->paths[0]);
        m->ntracks++;
    }
}

static void stop(mp_t *m)
{
    sound_stop();
    kfree(m->pcm);
    m->pcm = NULL;
    m->playing = -1;
    m->paused = false;
    m->pos = m->frames = 0;
    m->level_l = m->level_r = 0;
}

static void play(mp_t *m, int track)
{
    stop(m);
    m->error[0] = 0;
    if (!sound_present()) {
        strlcpy(m->error, "There is no sound card. In UTM, add one under Sound (Intel HD Audio).", sizeof m->error);
        return;
    }
    if (track < 0 || track >= m->ntracks)
        return;
    gfx_cursor_set_busy(true);
    if (track < NTUNES)
        m->pcm = make_tune(&tunes[track], &m->frames);
    else
        m->pcm = load_wav(m->paths[track], &m->frames, m->error, sizeof m->error);
    gfx_cursor_set_busy(false);
    if (m->pcm) {
        m->playing = m->sel = track;
        kprintf("mediaplayer: playing %s, %u frames\n", m->names[track], (unsigned)m->frames);
    }
}

/* ---- the window ----------------------------------------------------------------------------- */

#define LIST_Y 52
#define ROW 26
#define BAR_H 96

static int list_rows(window_t *w) { return (w->ch - LIST_Y - BAR_H - 8) / ROW; }

static void time_text(uint32_t frames, char *buf, size_t n)
{
    uint32_t s = frames / 48000;
    ksnprintf(buf, n, "%u:%02u", s / 60, s % 60);
}

static void paint(window_t *w)
{
    mp_t *m = w->data;
    gfx_fill(0, 0, w->cw, w->ch, 0x1F1F1F);
    gfx_text_font(&font_large, 16, 14, "Music", COL_WHITE);
    gfx_text(w->cw - 260, 20, "Put WAV files in Documents\\Music", 0x9A9A9A, COL_NONE);
    int rows = list_rows(w);
    for (int i = 0; i < m->ntracks && i < rows; i++) {
        int y = LIST_Y + i * ROW;
        if (i == m->sel)
            gfx_fill(8, y, w->cw - 16, ROW, 0x3A3A3A);
        if (i == m->playing)
            gfx_fill(8, y + 4, 3, ROW - 8, theme.accent ? theme.accent : 0x0078D7);
        icon_draw_small(ICON_MUSIC, 18, y + (ROW - 16) / 2);
        gfx_text(44, y + (ROW - FONT_H) / 2, m->names[i], i == m->playing ? 0x6CB8FF : COL_WHITE, COL_NONE);
    }
    /* the bar along the bottom */
    int by = w->ch - BAR_H;
    gfx_fill(0, by, w->cw, BAR_H, 0x2B2B2B);
    const char *title = m->playing >= 0 ? m->names[m->playing] : m->error[0] ? m->error : "Nothing playing";
    gfx_set_view(w->cx + 16, w->cy + by + 8, w->cw - 32, 18);
    gfx_text_ellipsis(0, 0, w->cw - 32, title, m->playing >= 0, m->error[0] && m->playing < 0 ? 0xFF8080 : COL_WHITE);
    gfx_set_view(w->cx, w->cy, w->cw, w->ch);
    char a[16], b[16];
    time_text(m->pos, a, sizeof a);
    time_text(m->frames, b, sizeof b);
    gfx_text(16, by + 30, a, 0xC0C0C0, COL_NONE);
    gfx_text(w->cw - 16 - gfx_text_width(b), by + 30, b, 0xC0C0C0, COL_NONE);
    int px = 60, pw = w->cw - 120;
    gfx_fill(px, by + 36, pw, 4, 0x555555);
    if (m->frames)
        gfx_fill(px, by + 36, (int)((uint64_t)pw * m->pos / m->frames), 4, 0x0078D7);
    /* buttons: previous, play/pause, stop, next */
    int cx = w->cw / 2, cy = by + 68;
    static const int offs[4] = { -90, -30, 30, 90 };
    for (int i = 0; i < 4; i++) {
        int x = cx + offs[i];
        bool down = m->pressed == i + 1;
        gfx_fill_circle(x, cy, i == 1 ? 20 : 16, down ? 0x0063B1 : i == 1 ? 0x0078D7 : 0x3A3A3A);
        uint32_t c = COL_WHITE;
        if (i == 0 || i == 3) {                         /* |< and >| */
            int d = i == 0 ? -1 : 1;                    /* the way it points */
            for (int k = 0; k < 7; k++)
                gfx_vline(x - d * 4 + d * k, cy - 6 + k, 13 - 2 * k, c);
            gfx_fill(x + d * 4 - (d < 0 ? 1 : 0), cy - 6, 2, 13, c);
        } else if (i == 1 && m->playing >= 0 && !m->paused) {   /* pause */
            gfx_fill(x - 6, cy - 7, 4, 14, c);
            gfx_fill(x + 2, cy - 7, 4, 14, c);
        } else if (i == 1) {                            /* play */
            for (int k = 0; k < 8; k++)
                gfx_vline(x - 4 + k, cy - 8 + k, 16 - 2 * k, c);
        } else {                                        /* stop */
            gfx_fill(x - 6, cy - 6, 12, 12, c);
        }
    }
    /* volume and the level meter */
    int vx = w->cw - 150;
    icon_draw_small(ICON_MUSIC, vx - 22, cy - 8);
    gfx_fill(vx, cy - 2, 110, 4, 0x555555);
    gfx_fill(vx, cy - 2, 110 * sound_volume() / 100, 4, 0x0078D7);
    gfx_fill_circle(vx + 110 * sound_volume() / 100, cy, 6, COL_WHITE);
    for (int c = 0; c < 2; c++) {
        int lv = c ? m->level_r : m->level_l, h = lv * 40 / 32768;
        gfx_fill(24 + c * 12, cy + 16 - h, 8, h, h > 32 ? 0xE81123 : 0x2DC653);
    }
}

static void tick(window_t *w)
{
    mp_t *m = w->data;
    if (m->playing < 0 || m->paused)
        return;
    /* keep the sound card's queue topped up */
    while (m->pos < m->frames && sound_space() >= CHUNK) {
        int n = (int)MIN((uint32_t)CHUNK, m->frames - m->pos);
        int peak_l = 0, peak_r = 0;
        for (int i = 0; i < n; i++) {
            peak_l = MAX(peak_l, ABS_DIFF(m->pcm[(m->pos + i) * 2], 0));
            peak_r = MAX(peak_r, ABS_DIFF(m->pcm[(m->pos + i) * 2 + 1], 0));
        }
        m->level_l = peak_l;
        m->level_r = peak_r;
        m->pos += sound_write(m->pcm + m->pos * 2, n);
    }
    if (m->pos >= m->frames && sound_queued() <= 0) {
        int next = m->playing + 1;
        stop(m);
        if (next < m->ntracks && next >= NTUNES)    /* the files play one after another */
            play(m, next);
    }
    wm_invalidate();
}

static int button_at(window_t *w, int x, int y)
{
    int cx = w->cw / 2, cy = w->ch - BAR_H + 68;
    static const int offs[4] = { -90, -30, 30, 90 };
    for (int i = 0; i < 4; i++)
        if (ABS_DIFF(x, cx + offs[i]) <= 18 && ABS_DIFF(y, cy) <= 18)
            return i + 1;
    return 0;
}

static void press(window_t *w, int b)
{
    mp_t *m = w->data;
    switch (b) {
    case 1: play(m, MAX(0, (m->playing >= 0 ? m->playing : m->sel) - 1)); break;
    case 2:
        if (m->playing < 0)
            play(m, m->sel);
        else if (m->paused)
            m->paused = false;
        else {
            m->paused = true;
            sound_stop();
            m->pos = (uint32_t)MAX(0, (int)m->pos - sound_queued());
        }
        break;
    case 3: stop(m); break;
    case 4: play(m, MIN(m->ntracks - 1, (m->playing >= 0 ? m->playing : m->sel) + 1)); break;
    }
}

static void set_volume_from(window_t *w, int x)
{
    int vx = w->cw - 150;
    sound_set_volume(CLAMP((x - vx) * 100 / 110, 0, 100));
}

static void mouse(window_t *w, int ev, int x, int y, int buttons)
{
    mp_t *m = w->data;
    int cy = w->ch - BAR_H + 68, vx = w->cw - 150;
    if (ev == EV_DOWN || ev == EV_DBLCLICK) {
        m->pressed = button_at(w, x, y);
        if (x >= vx - 6 && x <= vx + 116 && ABS_DIFF(y, cy) <= 10) {
            m->dragging_vol = true;
            set_volume_from(w, x);
        }
        int i = (y - LIST_Y) / ROW;
        if (y >= LIST_Y && y < w->ch - BAR_H && i < m->ntracks && i < list_rows(w)) {
            m->sel = i;
            if (ev == EV_DBLCLICK)
                play(m, i);
        }
        int px = 60, pw = w->cw - 120, by = w->ch - BAR_H;
        if (m->playing >= 0 && x >= px && x < px + pw && ABS_DIFF(y, by + 38) <= 6) {
            sound_stop();
            m->pos = (uint32_t)((uint64_t)(x - px) * m->frames / pw);
        }
    } else if (ev == EV_MOVE && m->dragging_vol) {
        set_volume_from(w, x);
    } else if (ev == EV_UP) {
        if (m->pressed && button_at(w, x, y) == m->pressed)
            press(w, m->pressed);
        m->pressed = 0;
        m->dragging_vol = false;
    }
    wm_invalidate();
}

static void key(window_t *w, int k, int mods)
{
    mp_t *m = w->data;
    if (k == ' ') press(w, 2);
    else if (k == KEY_UP && m->sel > 0) m->sel--;
    else if (k == KEY_DOWN && m->sel < m->ntracks - 1) m->sel++;
    else if (k == KEY_ENTER) play(m, m->sel);
    else if (k == KEY_F5) scan(m);
    else return;
    wm_invalidate();
}

static void destroy(window_t *w)
{
    mp_t *m = w->data;
    stop(m);
    kfree(m);
}

window_t *mediaplayer_launch(const char *arg)
{
    window_t *w = wm_create("Media Player", ICON_MUSIC);
    if (!w)
        return NULL;
    mp_t *m = kzalloc(sizeof *m);
    if (!m) {
        wm_close(w);
        return NULL;
    }
    w->data = m;
    m->playing = -1;
    if (!fs_is_dir(MUSIC_DIR))
        fs_mkdir(MUSIC_DIR);
    scan(m);
    w->bg = 0x1F1F1F;
    w->min_w = 420;
    w->min_h = 300;
    w->want_moves = true;
    w->on_paint = paint;
    w->on_mouse = mouse;
    w->on_key = key;
    w->on_tick = tick;
    w->on_destroy = destroy;
    wm_set_client_size(w, 560, 400);
    wm_center(w);
    if (arg && !strcasecmp(arg, "/play")) {
        play(m, 0);                         /* the first tune at once */
    } else if (arg && *arg) {               /* opened with a file: play it */
        for (int i = 0; i < m->ntracks; i++)
            if (!strcasecmp(m->paths[i], arg))
                play(m, i);
        if (m->playing < 0 && m->ntracks < MAX_TRACKS) {
            strlcpy(m->names[m->ntracks], fs_basename(arg), sizeof m->names[0]);
            strlcpy(m->paths[m->ntracks], arg, sizeof m->paths[0]);
            play(m, m->ntracks++);
        }
    }
    return w;
}
