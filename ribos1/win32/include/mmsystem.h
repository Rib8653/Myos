/* RibOS - multimedia (winmm.dll): PlaySound, the waveOut functions and the
 * multimedia timer functions programs use for timing. */
#pragma once
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef WINMMAPI
#define WINMMAPI DECLSPEC_IMPORT
#endif

typedef UINT MMRESULT;
DECLARE_HANDLE(HWAVEOUT);
typedef HWAVEOUT *LPHWAVEOUT;
#define MMSYSERR_NOERROR     0
#define MMSYSERR_ERROR       1
#define MMSYSERR_BADDEVICEID 2
#define MMSYSERR_INVALHANDLE 5
#define MMSYSERR_NODRIVER    6
#define MMSYSERR_NOMEM       7
#define MMSYSERR_INVALPARAM  11
#define WAVERR_BADFORMAT     32
#define WAVE_MAPPER          ((UINT)-1)
#define WAVE_FORMAT_PCM      1
#define CALLBACK_NULL        0x00000000
#define CALLBACK_WINDOW      0x00010000
#define CALLBACK_THREAD      0x00020000
#define CALLBACK_FUNCTION    0x00030000
#define CALLBACK_EVENT       0x00050000
#define WOM_OPEN  0x3BB
#define WOM_CLOSE 0x3BC
#define WOM_DONE  0x3BD
#define MM_WOM_OPEN  WOM_OPEN
#define MM_WOM_CLOSE WOM_CLOSE
#define MM_WOM_DONE  WOM_DONE
#define WHDR_DONE     0x00000001
#define WHDR_PREPARED 0x00000002
#define WHDR_BEGINLOOP 0x00000004
#define WHDR_ENDLOOP  0x00000008
#define WHDR_INQUEUE  0x00000010

typedef struct {
    WORD wFormatTag, nChannels; DWORD nSamplesPerSec, nAvgBytesPerSec; WORD nBlockAlign, wBitsPerSample, cbSize;
} WAVEFORMATEX, *LPWAVEFORMATEX;
typedef const WAVEFORMATEX *LPCWAVEFORMATEX;
typedef struct wavehdr_tag {
    LPSTR lpData; DWORD dwBufferLength, dwBytesRecorded; DWORD_PTR dwUser; DWORD dwFlags, dwLoops;
    struct wavehdr_tag *lpNext; DWORD_PTR reserved;
} WAVEHDR, *LPWAVEHDR;
typedef struct { WORD wMid, wPid; UINT vDriverVersion; CHAR szPname[32]; DWORD dwFormats; WORD wChannels, wReserved1; DWORD dwSupport; } WAVEOUTCAPSA, *LPWAVEOUTCAPSA;
typedef struct { UINT wType; union { DWORD ms, sample, cb, ticks; } u; } MMTIME, *LPMMTIME;
#define TIME_MS      0x0001
#define TIME_SAMPLES 0x0002
#define TIME_BYTES   0x0004
typedef struct { UINT wPeriodMin, wPeriodMax; } TIMECAPS, *LPTIMECAPS;

#define SND_SYNC      0x0000
#define SND_ASYNC     0x0001
#define SND_NODEFAULT 0x0002
#define SND_MEMORY    0x0004
#define SND_LOOP      0x0008
#define SND_NOSTOP    0x0010
#define SND_PURGE     0x0040
#define SND_ALIAS     0x00010000
#define SND_FILENAME  0x00020000
#define SND_RESOURCE  0x00040004

WINMMAPI BOOL     WINAPI PlaySoundA(LPCSTR sound, HMODULE mod, DWORD flags);
WINMMAPI BOOL     WINAPI PlaySoundW(LPCWSTR sound, HMODULE mod, DWORD flags);
WINMMAPI BOOL     WINAPI sndPlaySoundA(LPCSTR sound, UINT flags);
WINMMAPI UINT     WINAPI waveOutGetNumDevs(void);
WINMMAPI MMRESULT WINAPI waveOutGetDevCapsA(UINT_PTR id, LPWAVEOUTCAPSA caps, UINT size);
WINMMAPI MMRESULT WINAPI waveOutOpen(LPHWAVEOUT out, UINT id, LPCWAVEFORMATEX fmt, DWORD_PTR cb, DWORD_PTR inst, DWORD flags);
WINMMAPI MMRESULT WINAPI waveOutPrepareHeader(HWAVEOUT h, LPWAVEHDR hdr, UINT size);
WINMMAPI MMRESULT WINAPI waveOutUnprepareHeader(HWAVEOUT h, LPWAVEHDR hdr, UINT size);
WINMMAPI MMRESULT WINAPI waveOutWrite(HWAVEOUT h, LPWAVEHDR hdr, UINT size);
WINMMAPI MMRESULT WINAPI waveOutReset(HWAVEOUT h);
WINMMAPI MMRESULT WINAPI waveOutPause(HWAVEOUT h);
WINMMAPI MMRESULT WINAPI waveOutRestart(HWAVEOUT h);
WINMMAPI MMRESULT WINAPI waveOutClose(HWAVEOUT h);
WINMMAPI MMRESULT WINAPI waveOutGetPosition(HWAVEOUT h, LPMMTIME t, UINT size);
WINMMAPI MMRESULT WINAPI waveOutSetVolume(HWAVEOUT h, DWORD v);
WINMMAPI MMRESULT WINAPI waveOutGetVolume(HWAVEOUT h, LPDWORD v);
WINMMAPI DWORD    WINAPI timeGetTime(void);
WINMMAPI MMRESULT WINAPI timeBeginPeriod(UINT ms);
WINMMAPI MMRESULT WINAPI timeEndPeriod(UINT ms);
WINMMAPI MMRESULT WINAPI timeGetDevCaps(LPTIMECAPS tc, UINT size);
#ifdef UNICODE
#define PlaySound PlaySoundW
#else
#define PlaySound PlaySoundA
#endif

#ifdef __cplusplus
}
#endif
