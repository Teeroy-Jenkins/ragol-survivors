// Dev tool: records the default output device (WASAPI loopback) for N seconds and prints the
// RMS level per half second, so audio from xemu can be checked without listening.
// Build (MINGW64): gcc -O2 tools/looprec.c -o tools/looprec.exe -lole32 -luuid
// Usage: looprec SECS [out.wav]
#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <stdio.h>
#include <math.h>

int main(int argc, char **argv)
{
    double secs = argc > 1 ? atof(argv[1]) : 5;
    FILE *wav = argc > 2 ? fopen(argv[2], "wb") : NULL;
    CoInitialize(NULL);
    IMMDeviceEnumerator *en; IMMDevice *dev; IAudioClient *ac; IAudioCaptureClient *cap;
    if (FAILED(CoCreateInstance(&CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, &IID_IMMDeviceEnumerator, (void **)&en))) return 1;
    if (FAILED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(en, eRender, eConsole, &dev))) return 2;
    if (FAILED(IMMDevice_Activate(dev, &IID_IAudioClient, CLSCTX_ALL, NULL, (void **)&ac))) return 3;
    WAVEFORMATEX *fmt; IAudioClient_GetMixFormat(ac, &fmt);
    if (FAILED(IAudioClient_Initialize(ac, AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, 10000000, 0, fmt, NULL))) return 4;
    IAudioClient_GetService(ac, &IID_IAudioCaptureClient, (void **)&cap);
    IAudioClient_Start(ac);
    int ch = fmt->nChannels, rate = fmt->nSamplesPerSec;
    printf("mix format %d Hz %d ch %d bit\n", rate, ch, fmt->wBitsPerSample);
    long total = (long)(secs * rate), got = 0, win = rate / 2, wn = 0; double acc = 0, peak = 0;
    if (wav) { char z[44] = {0}; fwrite(z, 1, 44, wav); }
    while (got < total) {
        Sleep(10);
        UINT32 n;
        while (SUCCEEDED(IAudioCaptureClient_GetNextPacketSize(cap, &n)) && n) {
            BYTE *d; DWORD fl; UINT32 fr;
            IAudioCaptureClient_GetBuffer(cap, &d, &fr, &fl, NULL, NULL);
            float *f = (float *)d;
            for (UINT32 i = 0; i < fr; i++) {
                float v = (fl & AUDCLNT_BUFFERFLAGS_SILENT) ? 0 : f[i * ch];
                acc += v * v; if (fabs(v) > peak) peak = fabs(v);
                if (wav) { short s = (short)(v * 32767); fwrite(&s, 2, 1, wav); }
                if (++wn == win) { printf("%5.1fs rms %.4f peak %.3f\n", (double)got / rate, sqrt(acc / win), peak); acc = 0; peak = 0; wn = 0; }
                got++;
            }
            IAudioCaptureClient_ReleaseBuffer(cap, fr);
        }
        fflush(stdout);
    }
    if (wav) {
        unsigned hd[11]; long bytes = got * 2;
        memcpy(hd, "RIFF", 4); hd[1] = 36 + bytes; memcpy(hd + 2, "WAVEfmt ", 8); hd[4] = 16;
        hd[5] = 1 | (1 << 16); hd[6] = rate; hd[7] = rate * 2; hd[8] = 2 | (16 << 16); memcpy(hd + 9, "data", 4); hd[10] = bytes;
        fseek(wav, 0, SEEK_SET); fwrite(hd, 4, 11, wav); fclose(wav);
    }
    return 0;
}
