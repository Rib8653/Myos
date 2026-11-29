/* Tones: a Windows console program that plays sound through winmm.dll.
 * It builds a short WAV file in memory (an A at 440 Hz) and plays it with
 * PlaySound, then plays a C with Beep. */
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#define RATE 22050
#define SAMPLES (RATE / 2)

static unsigned char wav[44 + SAMPLES * 2];

static void put32(unsigned char *p, DWORD v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static void put16(unsigned char *p, WORD v) { p[0] = v; p[1] = v >> 8; }

int main(void)
{
    memcpy(wav, "RIFF", 4); put32(wav + 4, 36 + SAMPLES * 2);
    memcpy(wav + 8, "WAVEfmt ", 8); put32(wav + 16, 16);
    put16(wav + 20, WAVE_FORMAT_PCM); put16(wav + 22, 1);
    put32(wav + 24, RATE); put32(wav + 28, RATE * 2);
    put16(wav + 32, 2); put16(wav + 34, 16);
    memcpy(wav + 36, "data", 4); put32(wav + 40, SAMPLES * 2);
    for (int i = 0; i < SAMPLES; i++)
        put16(wav + 44 + i * 2, (WORD)(short)(12000 * sin(2 * 3.14159265 * 440 * i / RATE)));

    printf("Sound devices: %u\n", waveOutGetNumDevs());
    printf("Playing A (440 Hz) with PlaySound...\n");
    if (!PlaySoundA((LPCSTR)wav, NULL, SND_MEMORY | SND_SYNC))
        printf("PlaySound failed\n");
    printf("Playing C (523 Hz) with Beep...\n");
    Beep(523, 400);
    printf("Done.\n");
    return 0;
}
