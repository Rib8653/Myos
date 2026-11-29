/* RibOS - winmm.dll: sound for Windows programs, through the kernel's sound
 * queue (SYS_SOUND_WRITE: 48 kHz 16-bit stereo). Whatever a program plays
 * is converted to that as it goes. PlaySound plays WAV files, WAV resources
 * and WAVs in memory, at once or in the background (on a thread); waveOut
 * plays buffers in order on a feeding thread and reports each one done the
 * way the program asked (a callback function, a window message, an event).
 * The timer functions are here too. */
#define WINMMAPI __declspec(dllexport)
#include "w32.h"
#include <mmsystem.h>

int memcmp(const void *a, const void *b, size_t n);     /* w32mem.c */

#define BLOCK 2400                              /* frames converted at a time: 50 ms */

static DWORD now(void) { return GetTickCount(); }
EXPORT DWORD WINAPI timeGetTime(void) { return now(); }
EXPORT MMRESULT WINAPI timeBeginPeriod(UINT ms) { return MMSYSERR_NOERROR; }
EXPORT MMRESULT WINAPI timeEndPeriod(UINT ms) { return MMSYSERR_NOERROR; }
EXPORT MMRESULT WINAPI timeGetDevCaps(LPTIMECAPS tc, UINT size)
{
    if (!tc || size < sizeof *tc)
        return MMSYSERR_INVALPARAM;
    tc->wPeriodMin = 1;
    tc->wPeriodMax = 1000000;
    return MMSYSERR_NOERROR;
}

static bool have_sound(void) { return SYS1(SYS_SOUND_QUEUED, 0) >= 0; }

/* convert PCM in any of the usual formats to 48 kHz stereo and queue it all
 * (waiting for room); stop early if *cancel turns true */
typedef struct { const uint8_t *data; uint32_t bytes; int channels, bits; uint32_t rate; } pcm_t;

static void queue_pcm(const pcm_t *p, volatile LONG *cancel)
{
    if (!p->rate || (p->bits != 8 && p->bits != 16) || p->channels < 1 || p->channels > 2)
        return;
    int16_t out[BLOCK * 2];
    uint32_t in_frames = p->bytes / (p->channels * p->bits / 8);
    uint64_t total = (uint64_t)in_frames * 48000 / p->rate, done = 0;
    while (done < total && !(cancel && *cancel)) {
        int n = (int)(total - done < BLOCK ? total - done : BLOCK);
        for (int i = 0; i < n; i++) {
            uint32_t src = (uint32_t)((done + i) * p->rate / 48000);
            for (int c = 0; c < 2; c++) {
                int ch = p->channels == 2 ? c : 0;
                const uint8_t *s = p->data + (src * p->channels + ch) * (p->bits / 8);
                out[i * 2 + c] = p->bits == 16 ? (int16_t)(s[0] | s[1] << 8) : (int16_t)((s[0] - 128) << 8);
            }
        }
        int at = 0;
        while (at < n && !(cancel && *cancel)) {
            sl_t taken = SYS2(SYS_SOUND_WRITE, out + at * 2, n - at);
            if (taken < 0)
                return;
            at += (int)taken;
            if (at < n)
                Sleep(10);                      /* the queue is full: wait for it to play */
        }
        done += n;
    }
}

static void wait_played(volatile LONG *cancel)
{
    while (SYS1(SYS_SOUND_QUEUED, 0) > 0 && !(cancel && *cancel))
        Sleep(10);
}

/* ---- PlaySound -------------------------------------------------------------------------------- */

static bool parse_wav(const uint8_t *f, uint32_t size, pcm_t *p)
{
    if (size < 44 || memcmp(f, "RIFF", 4) || memcmp(f + 8, "WAVE", 4))
        return false;
    const uint8_t *q = f + 12, *end = f + size;
    w_memset(p, 0, sizeof *p);
    int format = 0;
    while (q + 8 <= end) {
        uint32_t len = q[4] | q[5] << 8 | q[6] << 16 | (uint32_t)q[7] << 24;
        if (!memcmp(q, "fmt ", 4) && len >= 16) {
            format = q[8] | q[9] << 8;
            p->channels = q[10] | q[11] << 8;
            p->rate = q[12] | q[13] << 8 | q[14] << 16 | (uint32_t)q[15] << 24;
            p->bits = q[22] | q[23] << 8;
        } else if (!memcmp(q, "data", 4)) {
            p->data = q + 8;
            p->bytes = (uint32_t)((uint64_t)len < (uint64_t)(end - p->data) ? len : (uint64_t)(end - p->data));
            break;
        }
        q += 8 + len + (len & 1);
    }
    return format == WAVE_FORMAT_PCM && p->data;
}

/* a short two-note chime for system sounds (SND_ALIAS) and MessageBeep */
static uint8_t *chime(uint32_t *size, int hz)
{
    int n = 48000 * 3 / 10;
    uint8_t *w = HeapAlloc(GetProcessHeap(), 0, 44 + n * 2);
    if (!w)
        return NULL;
    w_memcpy(w, "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x01\0\x80\xbb\0\0\0\x77\x01\0\x02\0\x10\0data", 40);
    *(uint32_t *)(w + 40) = n * 2;
    *(uint32_t *)(w + 4) = 36 + n * 2;
    int16_t *s = (int16_t *)(w + 44);
    double ph = 0;
    for (int i = 0; i < n; i++) {
        double f = i < n / 2 ? hz : hz * 1.25, env = 1.0 - (double)(i % (n / 2)) / (n / 2);
        ph += f / 48000.0;
        if (ph >= 1)
            ph -= 1;
        double x = ph * 6.283185307;            /* a sine from its series, enough for a chime */
        while (x > 3.14159265)
            x -= 6.283185307;
        double sn = x - x * x * x / 6 + x * x * x * x * x / 120 - x * x * x * x * x * x * x / 5040;
        s[i] = (int16_t)(sn * env * 8000);
    }
    *size = 44 + n * 2;
    return w;
}

typedef struct { uint8_t *wav; uint32_t size; bool owned, loop; } job_t;
static volatile LONG bg_cancel;
static HANDLE bg_thread;

static DWORD WINAPI play_job(LPVOID arg)
{
    job_t *j = arg;
    pcm_t p;
    if (parse_wav(j->wav, j->size, &p)) {
        do
            queue_pcm(&p, &bg_cancel);
        while (j->loop && !bg_cancel);
        wait_played(&bg_cancel);
    }
    if (j->owned)
        HeapFree(GetProcessHeap(), 0, j->wav);
    HeapFree(GetProcessHeap(), 0, j);
    return 0;
}

static void stop_background(void)
{
    if (bg_thread) {
        bg_cancel = 1;
        SYS1(SYS_SOUND_QUEUED, 1);
        WaitForSingleObject(bg_thread, 2000);
        CloseHandle(bg_thread);
        bg_thread = NULL;
        bg_cancel = 0;
    }
}

static BOOL play(const void *sound, HMODULE mod, DWORD flags, BOOL wide)
{
    if ((flags & SND_PURGE) || !sound) {
        stop_background();
        return TRUE;
    }
    if (!have_sound())
        return FALSE;
    job_t *j = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *j);
    if (!j)
        return FALSE;
    j->loop = (flags & SND_LOOP) != 0;
    char name[260] = "";
    if ((uintptr_t)sound >= 0x10000 && !(flags & SND_MEMORY)) {
        if (wide)
            w_to_utf8(sound, -1, name, sizeof name);
        else
            w_strncpy0(name, sound, sizeof name);
    }
    if (flags & SND_MEMORY) {
        j->wav = (uint8_t *)sound;
        j->size = 0x7FFFFFFF;
        const uint8_t *m = sound;
        if (!memcmp(m, "RIFF", 4))
            j->size = 8 + (m[4] | m[5] << 8 | m[6] << 16 | (uint32_t)m[7] << 24);
    } else if ((flags & SND_RESOURCE) == SND_RESOURCE) {
        HRSRC r = wide ? FindResourceW(mod, sound, L"WAVE") : FindResourceA(mod, sound, "WAVE");
        if (r) {
            j->wav = LockResource(LoadResource(mod, r));
            j->size = SizeofResource(mod, r);
        }
    } else if (!(flags & SND_ALIAS) && name[0]) {
        HANDLE f = CreateFileA(name, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD size = GetFileSize(f, NULL), got = 0;
            j->wav = HeapAlloc(GetProcessHeap(), 0, size ? size : 1);
            if (j->wav && ReadFile(f, j->wav, size, &got, NULL)) {
                j->size = got;
                j->owned = TRUE;
            }
            CloseHandle(f);
        }
    }
    if (!j->wav && !(flags & SND_NODEFAULT)) {      /* system sounds, or the default for one not found */
        j->wav = chime(&j->size, !w_stricmp(name, "SystemHand") ? 330 : !w_stricmp(name, "SystemQuestion") ? 660 : 523);
        j->owned = TRUE;
    }
    if (!j->wav) {
        HeapFree(GetProcessHeap(), 0, j);
        return FALSE;
    }
    if (!(flags & SND_NOSTOP))
        stop_background();
    if (flags & (SND_ASYNC | SND_LOOP)) {
        bg_thread = CreateThread(NULL, 0, play_job, j, 0, NULL);
        return bg_thread != NULL;
    }
    play_job(j);
    return TRUE;
}

EXPORT BOOL WINAPI PlaySoundA(LPCSTR s, HMODULE m, DWORD f) { return play(s, m, f, FALSE); }
EXPORT BOOL WINAPI PlaySoundW(LPCWSTR s, HMODULE m, DWORD f) { return play(s, m, f, TRUE); }
EXPORT BOOL WINAPI sndPlaySoundA(LPCSTR s, UINT f) { return play(s, NULL, f | SND_FILENAME, FALSE); }
EXPORT BOOL WINAPI sndPlaySoundW(LPCWSTR s, UINT f) { return play(s, NULL, f | SND_FILENAME, TRUE); }

/* ---- waveOut -------------------------------------------------------------------------------- */

#define WMAGIC_OUT 0x574F5554u
typedef struct {
    uint32_t magic;
    WAVEFORMATEX fmt;
    DWORD flags;
    DWORD_PTR callback, inst;
    WAVEHDR *head, *tail;                       /* buffers waiting to play */
    CRITICAL_SECTION lock;
    HANDLE thread;
    volatile LONG closing, paused, reset;
    uint64_t frames_played;
} wout_t;

static wout_t *WO(HWAVEOUT h) { wout_t *w = (wout_t *)h; return w && w->magic == WMAGIC_OUT ? w : NULL; }

static void notify(wout_t *w, UINT msg, DWORD_PTR p1)
{
    switch (w->flags & 0x70000) {
    case CALLBACK_FUNCTION: {
        void (CALLBACK *fn)(HWAVEOUT, UINT, DWORD_PTR, DWORD_PTR, DWORD_PTR) = (void *)w->callback;
        if (fn)
            fn((HWAVEOUT)w, msg, w->inst, p1, 0);
        break;
    }
    case CALLBACK_WINDOW:
        PostMessageA((HWND)w->callback, msg, (WPARAM)w, (LPARAM)p1);
        break;
    case CALLBACK_EVENT:
        SetEvent((HANDLE)w->callback);
        break;
    }
}

static DWORD WINAPI feeder(LPVOID arg)
{
    wout_t *w = arg;
    while (!w->closing) {
        EnterCriticalSection(&w->lock);
        WAVEHDR *h = w->paused ? NULL : w->head;
        LeaveCriticalSection(&w->lock);
        if (!h) {
            Sleep(5);
            continue;
        }
        pcm_t p = { (const uint8_t *)h->lpData, h->dwBufferLength, w->fmt.nChannels, w->fmt.wBitsPerSample,
                    w->fmt.nSamplesPerSec };
        queue_pcm(&p, &w->reset);
        if (!w->reset)
            w->frames_played += h->dwBufferLength / w->fmt.nBlockAlign;
        EnterCriticalSection(&w->lock);
        if (w->head == h) {
            w->head = h->lpNext;
            if (!w->head)
                w->tail = NULL;
        }
        LeaveCriticalSection(&w->lock);
        h->dwFlags = (h->dwFlags & ~WHDR_INQUEUE) | WHDR_DONE;
        notify(w, WOM_DONE, (DWORD_PTR)h);
    }
    return 0;
}

EXPORT UINT WINAPI waveOutGetNumDevs(void) { return have_sound() ? 1 : 0; }
EXPORT MMRESULT WINAPI waveOutGetDevCapsA(UINT_PTR id, LPWAVEOUTCAPSA c, UINT size)
{
    if (!have_sound())
        return MMSYSERR_NODRIVER;
    if (!c || size < sizeof *c)
        return MMSYSERR_INVALPARAM;
    w_memset(c, 0, sizeof *c);
    w_strncpy0(c->szPname, "RibOS HD Audio", sizeof c->szPname);
    c->wChannels = 2;
    c->dwFormats = 0xFFF;
    c->dwSupport = 0x0C;                        /* volume, left and right */
    return MMSYSERR_NOERROR;
}

EXPORT MMRESULT WINAPI waveOutOpen(LPHWAVEOUT out, UINT id, LPCWAVEFORMATEX f, DWORD_PTR cb, DWORD_PTR inst, DWORD flags)
{
    if (!have_sound())
        return MMSYSERR_NODRIVER;
    if (id != WAVE_MAPPER && id != 0)
        return MMSYSERR_BADDEVICEID;
    if (!f || f->wFormatTag != WAVE_FORMAT_PCM || (f->wBitsPerSample != 8 && f->wBitsPerSample != 16) ||
        f->nChannels < 1 || f->nChannels > 2 || !f->nSamplesPerSec)
        return WAVERR_BADFORMAT;
    if (flags & 0x0001)                         /* WAVE_FORMAT_QUERY: only asking */
        return MMSYSERR_NOERROR;
    wout_t *w = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *w);
    if (!w)
        return MMSYSERR_NOMEM;
    w->magic = WMAGIC_OUT;
    w->fmt = *f;
    if (!w->fmt.nBlockAlign)
        w->fmt.nBlockAlign = (WORD)(f->nChannels * f->wBitsPerSample / 8);
    w->flags = flags;
    w->callback = cb;
    w->inst = inst;
    InitializeCriticalSection(&w->lock);
    w->thread = CreateThread(NULL, 0, feeder, w, 0, NULL);
    *out = (HWAVEOUT)w;
    notify(w, WOM_OPEN, 0);
    return MMSYSERR_NOERROR;
}

EXPORT MMRESULT WINAPI waveOutPrepareHeader(HWAVEOUT h, LPWAVEHDR hdr, UINT size)
{
    if (!WO(h) || !hdr)
        return MMSYSERR_INVALHANDLE;
    hdr->dwFlags |= WHDR_PREPARED;
    return MMSYSERR_NOERROR;
}
EXPORT MMRESULT WINAPI waveOutUnprepareHeader(HWAVEOUT h, LPWAVEHDR hdr, UINT size)
{
    if (!WO(h) || !hdr)
        return MMSYSERR_INVALHANDLE;
    if (hdr->dwFlags & WHDR_INQUEUE)
        return 33;                              /* WAVERR_STILLPLAYING */
    hdr->dwFlags &= ~WHDR_PREPARED;
    return MMSYSERR_NOERROR;
}
EXPORT MMRESULT WINAPI waveOutWrite(HWAVEOUT h, LPWAVEHDR hdr, UINT size)
{
    wout_t *w = WO(h);
    if (!w || !hdr)
        return MMSYSERR_INVALHANDLE;
    if (!(hdr->dwFlags & WHDR_PREPARED))
        return 34;                              /* WAVERR_UNPREPARED */
    hdr->dwFlags = (hdr->dwFlags & ~WHDR_DONE) | WHDR_INQUEUE;
    hdr->lpNext = NULL;
    w->reset = 0;
    EnterCriticalSection(&w->lock);
    if (w->tail)
        w->tail->lpNext = hdr;
    else
        w->head = hdr;
    w->tail = hdr;
    LeaveCriticalSection(&w->lock);
    return MMSYSERR_NOERROR;
}
EXPORT MMRESULT WINAPI waveOutPause(HWAVEOUT h) { wout_t *w = WO(h); if (!w) return MMSYSERR_INVALHANDLE; w->paused = 1; return 0; }
EXPORT MMRESULT WINAPI waveOutRestart(HWAVEOUT h) { wout_t *w = WO(h); if (!w) return MMSYSERR_INVALHANDLE; w->paused = 0; return 0; }
EXPORT MMRESULT WINAPI waveOutReset(HWAVEOUT h)
{
    wout_t *w = WO(h);
    if (!w)
        return MMSYSERR_INVALHANDLE;
    w->reset = 1;
    SYS1(SYS_SOUND_QUEUED, 1);
    /* every waiting buffer comes back, done */
    EnterCriticalSection(&w->lock);
    WAVEHDR *h2 = w->head;
    w->head = w->tail = NULL;
    LeaveCriticalSection(&w->lock);
    for (; h2; h2 = h2->lpNext) {
        h2->dwFlags = (h2->dwFlags & ~WHDR_INQUEUE) | WHDR_DONE;
        notify(w, WOM_DONE, (DWORD_PTR)h2);
    }
    w->frames_played = 0;
    w->paused = 0;
    return MMSYSERR_NOERROR;
}
EXPORT MMRESULT WINAPI waveOutClose(HWAVEOUT h)
{
    wout_t *w = WO(h);
    if (!w)
        return MMSYSERR_INVALHANDLE;
    waveOutReset(h);
    w->closing = 1;
    WaitForSingleObject(w->thread, 2000);
    CloseHandle(w->thread);
    notify(w, WOM_CLOSE, 0);
    w->magic = 0;
    HeapFree(GetProcessHeap(), 0, w);
    return MMSYSERR_NOERROR;
}
EXPORT MMRESULT WINAPI waveOutGetPosition(HWAVEOUT h, LPMMTIME t, UINT size)
{
    wout_t *w = WO(h);
    if (!w || !t)
        return MMSYSERR_INVALHANDLE;
    uint64_t f = w->frames_played;
    if (t->wType == TIME_MS)
        t->u.ms = (DWORD)(f * 1000 / w->fmt.nSamplesPerSec);
    else if (t->wType == TIME_BYTES)
        t->u.cb = (DWORD)(f * w->fmt.nBlockAlign);
    else {
        t->wType = TIME_SAMPLES;
        t->u.sample = (DWORD)f;
    }
    return MMSYSERR_NOERROR;
}
static DWORD volume = 0xFFFFFFFF;
EXPORT MMRESULT WINAPI waveOutSetVolume(HWAVEOUT h, DWORD v) { volume = v; return MMSYSERR_NOERROR; }
EXPORT MMRESULT WINAPI waveOutGetVolume(HWAVEOUT h, LPDWORD v) { if (v) *v = volume; return MMSYSERR_NOERROR; }
