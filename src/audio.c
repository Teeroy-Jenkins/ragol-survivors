// Sound: PSO background music streamed from the disc's CRI ADX files (assets/*.adx) and
// synthesized sound effects. Everything is mixed at 48 kHz stereo (the Xbox driver's fixed rate).
// The main thread decodes music into a ring buffer (audio_update); the SDL audio thread mixes the
// ring with up to MAX_VOICES effect voices.
#include "common.h"
#include "chime_ephinea.h"

#define OUT_RATE 48000
#define RING 32768               // stereo frames (~0.68 s)
#define MAX_VOICES 24

#ifndef NXDK
static SDL_AudioDeviceID s_dev;
#endif
static int s_ok;
static volatile u32 s_mix_calls; static char s_err[96] = "-";

// ------------------------------------------------------------------ music ring
static i16 s_ring[RING * 2];
static volatile u32 s_rd, s_wr;     // frame counters (wrap freely)
static volatile int s_music_vol = 150, s_music_target = 150;   // 0..256 (fades: pause, death)
// player volume settings 0..10 -> master gains (256 = unity on the master, the in-run music bus sits at 150).
// Default and top level is 10. APU (s_apu): xemu's slider scales the output like any game, so 10 plays the
// music at PSO's own level (150 * 437 / 256 = unity on the ADX stream). AC97 fallback: xemu's Volume slider
// does not reach it, so 10 = 40/256, the level the user found loud enough there.
static const short s_level_gain[11] = { 0, 8, 20, 36, 60, 96, 128, 160, 192, 224, 256 };
static const short s_level_gain_apu[11] = { 0, 19, 27, 39, 55, 78, 110, 155, 219, 309, 437 };   // -3 dB a step
static volatile int s_music_master = 40, s_sfx_master = 40;
static int s_music_level = 10, s_sfx_level = 10, s_apu;
void audio_set_levels(int music, int sfx)
{
    s_music_level = CLAMP(music, 0, 10); s_sfx_level = CLAMP(sfx, 0, 10);
    if (s_apu) { s_music_master = s_level_gain_apu[s_music_level]; s_sfx_master = s_level_gain_apu[s_sfx_level]; }
    else {                                              // AC97: 256 * 40 / 256 = 40 at level 10
        s_music_master = s_level_gain[s_music_level] * 40 >> 8;
        s_sfx_master = s_level_gain[s_sfx_level] * 40 >> 8;
    }
}
int audio_music_level(void) { return s_music_level; }
int audio_sfx_level(void) { return s_sfx_level; }

// ------------------------------------------------------------------ ADX stream
typedef struct {
    FILE *f;
    int ch, rate, coef1, coef2;
    u32 data_off, total, loop_on, loop_start, loop_end;
    u32 pos;                        // next sample index to decode
    int hist[2][2];
    i16 pcm[2][32]; int pcm_n, pcm_i;   // current decoded frame
    i16 h[4][2];                    // resampler history: h[1] = sample before the output point, h[2] after
    u32 frac;                       // 16.16 position between prev and cur
    u32 step;
    u8 buf[4096]; int buf_n, buf_i;
} Adx;
static Adx s_adx;
static char s_music_name[32];

static u32 be32(const u8 *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static u16 be16(const u8 *p) { return (u16)(p[0] << 8 | p[1]); }

static void adx_close(void) { if (s_adx.f) fclose(s_adx.f); memset(&s_adx, 0, sizeof s_adx); }

static void adx_seek_sample(u32 sample)
{
    Adx *a = &s_adx;
    u32 frame = sample / 32;
    fseek(a->f, (long)(a->data_off + frame * 18 * a->ch), SEEK_SET);
    a->buf_n = a->buf_i = 0;
    a->pos = frame * 32;
    a->pcm_n = a->pcm_i = 0;
    // skip into the frame: decode it and drop the first samples
    a->pcm_i = (int)(sample % 32);
    a->pcm_n = -1;                  // marks "decode, then keep pcm_i"
}

static int adx_byte_block(u8 *out, int n)
{
    Adx *a = &s_adx;
    for (int k = 0; k < n; k++) {
        if (a->buf_i >= a->buf_n) {
            a->buf_n = (int)fread(a->buf, 1, sizeof a->buf, a->f); a->buf_i = 0;
            if (a->buf_n <= 0) return 0;
        }
        out[k] = a->buf[a->buf_i++];
    }
    return 1;
}

// decode the next 32-sample frame for every channel; 0 at end of data
static int adx_frame(void)
{
    Adx *a = &s_adx;
    if (a->pos >= a->total || (a->loop_on && a->pos >= a->loop_end)) {
        if (a->loop_on) adx_seek_sample(a->loop_start); else adx_seek_sample(0);
    }
    int keep = a->pcm_n == -1 ? a->pcm_i : 0;
    for (int c = 0; c < a->ch; c++) {
        u8 fr[18];
        if (!adx_byte_block(fr, 18)) return 0;
        int scale = (be16(fr) & 0x1FFF) + 1;     // CRI ADX: stored scale + 1
        for (int i = 0; i < 32; i++) {
            int nib = (fr[2 + i / 2] >> ((i & 1) ? 0 : 4)) & 15;
            if (nib & 8) nib -= 16;
            int s = nib * scale + ((a->coef1 * a->hist[c][0] + a->coef2 * a->hist[c][1]) >> 12);
            s = CLAMP(s, -32768, 32767);
            a->hist[c][1] = a->hist[c][0]; a->hist[c][0] = s;
            a->pcm[c][i] = (i16)s;
        }
    }
    if (a->ch == 1) memcpy(a->pcm[1], a->pcm[0], sizeof a->pcm[0]);
    a->pos += 32;
    a->pcm_n = 32; a->pcm_i = keep;
    // never play past the loop end inside the last frame
    if (a->loop_on && a->pos > a->loop_end) a->pcm_n = 32 - (int)(a->pos - a->loop_end);
    if (a->pos > a->total) a->pcm_n = 32 - (int)(a->pos - a->total);
    if (a->pcm_n <= a->pcm_i) a->pcm_n = a->pcm_i + 1;
    return 1;
}

static int adx_next(i16 *l, i16 *r)
{
    Adx *a = &s_adx;
    if (a->pcm_i >= a->pcm_n || a->pcm_n == -1) if (!adx_frame()) return 0;
    *l = a->pcm[0][a->pcm_i]; *r = a->pcm[1][a->pcm_i]; a->pcm_i++;
    return 1;
}

static int adx_open(const char *name)
{
    adx_close();
    Adx *a = &s_adx;
    a->f = fopen(asset_path(name), "rb");
    if (!a->f) return 0;
    u8 h[0x30];
    if (fread(h, 1, sizeof h, a->f) != sizeof h || be16(h) != 0x8000 || h[4] != 3) { adx_close(); return 0; }
    a->data_off = be16(h + 2) + 4;
    a->ch = h[7]; a->rate = (int)be32(h + 8); a->total = be32(h + 12);
    if (a->ch < 1 || a->ch > 2 || a->rate < 8000) { adx_close(); return 0; }
    int cutoff = be16(h + 16);
    if (h[0x12] == 3) { a->loop_on = be32(h + 0x18); a->loop_start = be32(h + 0x1C); a->loop_end = be32(h + 0x24); }
    else if (h[0x12] == 4 && a->data_off >= 0x3C) {
        u8 h4[12]; fseek(a->f, 0x24, SEEK_SET);
        if (fread(h4, 1, 12, a->f) == 12) { a->loop_on = be32(h4); a->loop_start = be32(h4 + 4); }
        fseek(a->f, 0x30, SEEK_SET);
        if (fread(h4, 1, 4, a->f) == 4) a->loop_end = be32(h4);
    }
    if (a->loop_on && (a->loop_end <= a->loop_start || a->loop_end > a->total)) a->loop_on = 0;
    double x = sqrt(2.0) - cos(2.0 * 3.14159265358979 * cutoff / a->rate), y = sqrt(2.0) - 1.0;
    double z = (x - sqrt((x + y) * (x - y))) / y;
    a->coef1 = (int)floor(z * 8192.0); a->coef2 = (int)floor(-z * z * 4096.0);
    a->step = (u32)((double)a->rate / OUT_RATE * 65536.0);
    adx_seek_sample(0);
    i16 l, r;
    if (!adx_next(&l, &r)) { adx_close(); return 0; }
    for (int k = 0; k < 4; k++) { a->h[k][0] = l; a->h[k][1] = r; }
    return 1;
}

// ------------------------------------------------------------------ effects
typedef struct { i16 *pcm; int len; } Sfx;
static Sfx s_sfx[NUM_SFX];
typedef struct { const i16 *pcm; int len; uint64_t pos; u32 step; int vol, pan; } Voice;   // pos/step 16.16 (pos 64-bit: a u32 wrapped at 65536 samples = 1.37 s, so longer effects like the Ephinea chime looped forever)
static Voice s_voice[MAX_VOICES];
static u32 s_last_play[NUM_SFX];

static float frand_s(u32 *s) { *s ^= *s << 13; *s ^= *s >> 17; *s ^= *s << 5; return (*s >> 8) * (2.0f / 16777216.0f) - 1; }

static i16 *sfx_alloc(int id, float secs)
{
    s_sfx[id].len = (int)(secs * OUT_RATE);
    s_sfx[id].pcm = (i16 *)calloc(s_sfx[id].len, sizeof(i16));
    return s_sfx[id].pcm;
}

static float env(float t, float a, float d) { return t < a ? t / a : expf(-(t - a) / d); }
static float sq(float ph) { return ph - floorf(ph) < 0.5f ? 1.0f : -1.0f; }
static float tri(float ph) { float f = ph - floorf(ph); return f < 0.5f ? 4 * f - 1 : 3 - 4 * f; }

static void put(i16 *p, int i, float v) { v *= 16000;   // synth peak ~ half scale: SFX sit under the music
 p[i] = (i16)CLAMP(v, -32767, 32767); }

static int s_sfx_limit = 32767;         // effect bus ceiling (= the warning chime's peak)
static float sfx_peak(int id) { float m = 0; for (int i = 0; i < s_sfx[id].len; i++) { float v = fabsf((float)s_sfx[id].pcm[i]); if (v > m) m = v; } return m; }
static float sfx_loud_rms(int id)      // RMS of the loudest 20 ms window
{
    int w = OUT_RATE / 50, n = s_sfx[id].len; float best = 0;
    for (int a = 0; a < n; a += w / 2) { double sum = 0; int e = a + w < n ? a + w : n;
        for (int i = a; i < e; i++) sum += (double)s_sfx[id].pcm[i] * s_sfx[id].pcm[i];
        float r = (float)sqrt(sum / w); if (r > best) best = r; }
    return best;
}

static void synth_all(void)
{
    u32 seed = 12345; i16 *p; int n; float ph, lp;
    // hit: soft filtered tick + thump
    p = sfx_alloc(SFX_HIT, 0.06f); n = s_sfx[SFX_HIT].len; lp = 0; ph = 0;
    for (int i = 0; i < n; i++) { float t = (float)i / OUT_RATE; lp += (frand_s(&seed) - lp) * 0.35f; ph += (180 - t * 1500) / OUT_RATE;
        put(p, i, (lp * 0.7f + sinf(ph * 2 * PI_F) * 0.6f) * env(t, 0.001f, 0.015f) * 0.55f); }
    // kill: short downward pop
    p = sfx_alloc(SFX_KILL, 0.09f); n = s_sfx[SFX_KILL].len; ph = 0;
    for (int i = 0; i < n; i++) { float t = (float)i / OUT_RATE; ph += (520 - t * 4000) / OUT_RATE;
        put(p, i, (sq(ph) * 0.35f + frand_s(&seed) * 0.15f) * env(t, 0.002f, 0.03f) * 0.6f); }
    // gem: bright "ting"
    p = sfx_alloc(SFX_GEM, 0.12f); n = s_sfx[SFX_GEM].len;
    for (int i = 0; i < n; i++) { float t = (float)i / OUT_RATE;
        put(p, i, (sinf(2 * PI_F * 1760 * t) * 0.6f + sinf(2 * PI_F * 2640 * t) * 0.3f) * env(t, 0.002f, 0.035f) * 0.5f); }
    // meseta: two quick coins
    p = sfx_alloc(SFX_MESETA, 0.16f); n = s_sfx[SFX_MESETA].len;
    for (int i = 0; i < n; i++) { float t = (float)i / OUT_RATE, f = t < 0.05f ? 1975 : 2637, tt = t < 0.05f ? t : t - 0.05f;
        put(p, i, tri(f * t) * 0.35f * env(tt, 0.001f, 0.04f)); }
    // level up: rising arpeggio
    p = sfx_alloc(SFX_LEVELUP, 0.7f); n = s_sfx[SFX_LEVELUP].len;
    { static const float notes[] = { 523.3f, 659.3f, 784.0f, 1046.5f, 1318.5f };
      for (int i = 0; i < n; i++) { float t = (float)i / OUT_RATE; int k = (int)(t / 0.08f); if (k > 4) k = 4; float tt = t - k * 0.08f;
          float e = k < 4 ? env(tt, 0.003f, 0.06f) : env(tt, 0.003f, 0.18f);
          put(p, i, (tri(notes[k] * t) * 0.5f + sq(notes[k] * t * 2) * 0.12f) * e * 0.7f); } }
    // menu move / confirm / back
    p = sfx_alloc(SFX_MOVE, 0.04f); n = s_sfx[SFX_MOVE].len;
    for (int i = 0; i < n; i++) { float t = (float)i / OUT_RATE; put(p, i, tri(1400 * t) * 0.3f * env(t, 0.001f, 0.012f)); }
    p = sfx_alloc(SFX_CONFIRM, 0.14f); n = s_sfx[SFX_CONFIRM].len;
    for (int i = 0; i < n; i++) { float t = (float)i / OUT_RATE, f = t < 0.05f ? 1046 : 1568;
        put(p, i, tri(f * t) * 0.5f * env(t < 0.05f ? t : t - 0.05f, 0.002f, 0.04f)); }
    p = sfx_alloc(SFX_BACK, 0.12f); n = s_sfx[SFX_BACK].len;
    for (int i = 0; i < n; i++) { float t = (float)i / OUT_RATE, f = t < 0.05f ? 784 : 523;
        put(p, i, tri(f * t) * 0.45f * env(t < 0.05f ? t : t - 0.05f, 0.002f, 0.035f)); }
    // hurt: low buzz
    p = sfx_alloc(SFX_HURT, 0.2f); n = s_sfx[SFX_HURT].len; ph = 0;
    for (int i = 0; i < n; i++) { float t = (float)i / OUT_RATE; ph += (160 - t * 300) / OUT_RATE; float saw = (ph - floorf(ph)) * 2 - 1;
        put(p, i, (saw * 0.5f + frand_s(&seed) * 0.25f) * env(t, 0.002f, 0.06f) * 0.7f); }
    // blast: noise rumble
    p = sfx_alloc(SFX_BLAST, 0.45f); n = s_sfx[SFX_BLAST].len; lp = 0; ph = 0;
    for (int i = 0; i < n; i++) { float t = (float)i / OUT_RATE; lp += (frand_s(&seed) - lp) * (0.25f - t * 0.4f > 0.03f ? 0.25f - t * 0.4f : 0.03f);
        ph += (90 - t * 120) / OUT_RATE; put(p, i, (lp * 1.6f + sinf(ph * 2 * PI_F) * 0.5f) * env(t, 0.003f, 0.11f) * 0.7f); }
    // shot: gun click
    p = sfx_alloc(SFX_SHOT, 0.07f); n = s_sfx[SFX_SHOT].len; ph = 0;
    for (int i = 0; i < n; i++) { float t = (float)i / OUT_RATE; ph += (1300 - t * 12000) / OUT_RATE;
        put(p, i, (sq(ph) * 0.25f + frand_s(&seed) * 0.35f) * env(t, 0.0005f, 0.015f) * 0.5f); }
    // slash: airy swish
    p = sfx_alloc(SFX_SLASH, 0.13f); n = s_sfx[SFX_SLASH].len; lp = 0;
    { float hp = 0; for (int i = 0; i < n; i++) { float t = (float)i / OUT_RATE, x = frand_s(&seed); float k = 0.08f + t * 3; if (k > 0.6f) k = 0.6f;
          lp += (x - lp) * k; hp = x - lp; put(p, i, hp * 0.8f * env(t, 0.03f, 0.03f) * 0.6f); } }
    // zap: lightning crackle
    p = sfx_alloc(SFX_ZAP, 0.2f); n = s_sfx[SFX_ZAP].len;
    { float f = 800; for (int i = 0; i < n; i++) { float t = (float)i / OUT_RATE; if (i % 240 == 0) f = 300 + (frand_s(&seed) + 1) * 900;
          put(p, i, (sq(f * t) * 0.3f + frand_s(&seed) * 0.3f) * env(t, 0.001f, 0.06f) * 0.6f); } }
    // fire: whoosh
    p = sfx_alloc(SFX_FIRE, 0.22f); n = s_sfx[SFX_FIRE].len; lp = 0;
    for (int i = 0; i < n; i++) { float t = (float)i / OUT_RATE; lp += (frand_s(&seed) - lp) * 0.12f;
        put(p, i, lp * 1.8f * env(t, 0.02f, 0.07f) * 0.6f); }
    // ice: glassy chime
    p = sfx_alloc(SFX_ICE, 0.25f); n = s_sfx[SFX_ICE].len;
    for (int i = 0; i < n; i++) { float t = (float)i / OUT_RATE;
        put(p, i, (sinf(2 * PI_F * 2093 * t) * 0.4f + sinf(2 * PI_F * 3136 * t + sinf(t * 90) * 2) * 0.3f + frand_s(&seed) * 0.1f) * env(t, 0.002f, 0.06f) * 0.5f); }
    // heal: rising shimmer
    p = sfx_alloc(SFX_HEAL, 0.45f); n = s_sfx[SFX_HEAL].len; ph = 0;
    for (int i = 0; i < n; i++) { float t = (float)i / OUT_RATE; ph += (600 + t * 1600) / OUT_RATE;
        put(p, i, (sinf(ph * 2 * PI_F) * 0.4f + sinf(ph * 3 * 2 * PI_F) * 0.15f) * (0.6f + 0.4f * sinf(t * 80)) * env(t, 0.05f, 0.12f) * 0.55f); }
    // red box: bell sequence (rare drop)
    p = sfx_alloc(SFX_RARE, 1.3f); n = s_sfx[SFX_RARE].len;
    { static const float nt[] = { 1318.5f, 1975.5f, 2637.0f };
      for (int i = 0; i < n; i++) { float t = (float)i / OUT_RATE, v = 0;
          for (int k = 0; k < 3; k++) { float tt = t - k * 0.12f; if (tt < 0) continue;
              v += (sinf(2 * PI_F * nt[k] * tt) + sinf(2 * PI_F * nt[k] * 2.76f * tt) * 0.3f) * env(tt, 0.002f, 0.35f); }
          put(p, i, v * 0.3f); } }
    // photon blast: sweep + rumble
    p = sfx_alloc(SFX_PB, 1.0f); n = s_sfx[SFX_PB].len; ph = 0; lp = 0;
    for (int i = 0; i < n; i++) { float t = (float)i / OUT_RATE; ph += (200 + t * 900) / OUT_RATE; lp += (frand_s(&seed) - lp) * 0.1f;
        put(p, i, (sq(ph) * 0.2f + tri(ph * 1.5f) * 0.25f + lp * 0.8f) * env(t, 0.05f, 0.3f) * 0.7f); }
    // death: long falling tone
    p = sfx_alloc(SFX_DEATH, 1.2f); n = s_sfx[SFX_DEATH].len; ph = 0;
    for (int i = 0; i < n; i++) { float t = (float)i / OUT_RATE; ph += (440 * expf(-t * 1.6f)) / OUT_RATE;
        put(p, i, (tri(ph) * 0.5f + sq(ph * 0.5f) * 0.15f) * env(t, 0.01f, 0.4f) * 0.7f); }
    // warning (boss / quit confirm): three soft low two-note chimes, sine only (the old square-wave
    // siren at 880 Hz was ear-piercing)
    p = sfx_alloc(SFX_WARNING, 1.3f); n = s_sfx[SFX_WARNING].len;
    for (int i = 0; i < n; i++) { float t = (float)i / OUT_RATE, v = 0;
        for (int k = 0; k < 3; k++) { float tt = t - k * 0.4f; if (tt < 0) continue;
            float f = tt < 0.15f ? 523.3f : 392.0f, ts = tt < 0.15f ? tt : tt - 0.15f;
            v += (sinf(2 * PI_F * f * tt) + sinf(2 * PI_F * f * 2 * tt) * 0.15f) * env(ts, 0.01f, 0.08f); }
        put(p, i, v * 0.4f); }
    // box break: wooden crack
    p = sfx_alloc(SFX_BOX, 0.15f); n = s_sfx[SFX_BOX].len; lp = 0;
    for (int i = 0; i < n; i++) { float t = (float)i / OUT_RATE; lp += (frand_s(&seed) - lp) * 0.3f;
        put(p, i, (lp + sinf(2 * PI_F * 220 * t) * 0.4f) * env(t, 0.001f, 0.03f) * 0.7f); }
    // red box drop: the Ephinea rare chime (src/chime_ephinea.h, tools/chime.js), Catmull-Rom resampled
    // from CHIME_RATE to the mix rate; the loudness cap below brings it to the effect level
    p = sfx_alloc(SFX_RAREDROP, (float)CHIME_LEN / CHIME_RATE); n = s_sfx[SFX_RAREDROP].len;
    for (int i = 0; i < n; i++) {
        double x = (double)i * CHIME_RATE / OUT_RATE; int j = (int)x; float f = (float)(x - j), s[4];
        for (int k = 0; k < 4; k++) { int q = CLAMP(j - 1 + k, 0, CHIME_LEN - 1); s[k] = s_chime_pcm[q]; }
        float v = s[1] + 0.5f * f * (s[2] - s[0] + f * (2 * s[0] - 5 * s[1] + 4 * s[2] - s[3] + f * (3 * (s[1] - s[2]) + s[3] - s[0])));
        p[i] = (i16)CLAMP(v, -32767, 32767);
    }

    // Loudness cap: the user set the soft warning chime as the reference volume. Every effect whose
    // loudest 20 ms is louder (RMS) or whose peak is higher than the chime's is scaled down to it.
    float ref_rms = sfx_loud_rms(SFX_WARNING), ref_pk = sfx_peak(SFX_WARNING);
    s_sfx_limit = (int)ref_pk;
    for (int id = 0; id < NUM_SFX; id++) {
        float r = sfx_loud_rms(id), pk = sfx_peak(id), g = 1;
        if (r > ref_rms) g = ref_rms / r;
        if (pk * g > ref_pk) g = ref_pk / pk;
        if (g < 1) for (int i = 0; i < s_sfx[id].len; i++) s_sfx[id].pcm[i] = (i16)(s_sfx[id].pcm[i] * g);
    }
}

// ------------------------------------------------------------------ mixer (audio thread)
static void mix(void *ud, Uint8 *stream, int len)
{
    (void)ud; s_mix_calls++;
    unsigned long long pt = prof_t();   // perf overlay: the mixer's share of the CPU (Xbox: it runs in a thread on the frame's core)
    i16 *out = (i16 *)stream; int frames = len / 4;
    for (int i = 0; i < frames; i++) {
        int l = 0, r = 0;
        if (s_wr - s_rd > 0) {
            u32 k = s_rd % RING;
            int mv = s_music_vol * s_music_master >> 8;
            l = s_ring[k * 2] * mv >> 8; r = s_ring[k * 2 + 1] * mv >> 8;
            s_rd++;
        }
        if (s_music_vol < s_music_target && (i & 63) == 0) s_music_vol++;
        else if (s_music_vol > s_music_target && (i & 15) == 0) s_music_vol--;
        int sl = 0, sr = 0;
        for (int v = 0; v < MAX_VOICES; v++) {
            Voice *vo = &s_voice[v];
            if (!vo->pcm) continue;
            int idx = (int)(vo->pos >> 16);
            if (idx >= vo->len) { vo->pcm = NULL; continue; }
            int s = vo->pcm[idx] * vo->vol >> 8;
            sl += s * (256 - vo->pan) >> 8; sr += s * (256 + vo->pan) >> 8;
            vo->pos += vo->step;
        }
        // limiter: many effects at once never get louder than one warning chime (instant attack, ~40 ms release)
        static int lim_env;
        int a = sl < 0 ? -sl : sl, b = sr < 0 ? -sr : sr; if (b > a) a = b;
        if (a > lim_env) lim_env = a; else lim_env -= (lim_env - a) >> 11;
        if (lim_env > s_sfx_limit) { sl = (int)((long long)sl * s_sfx_limit / lim_env); sr = (int)((long long)sr * s_sfx_limit / lim_env); }
        l += sl * s_sfx_master >> 8; r += sr * s_sfx_master >> 8;
        // output limiter: loud settings duck smoothly instead of clipping (instant attack, ~40 ms release)
        static int out_env;
        a = l < 0 ? -l : l; b = r < 0 ? -r : r; if (b > a) a = b;
        if (a > out_env) out_env = a; else out_env -= (out_env - a) >> 11;
        if (out_env > 31000) { l = (int)((long long)l * 31000 / out_env); r = (int)((long long)r * 31000 / out_env); }
        out[i * 2] = (i16)CLAMP(l, -32767, 32767);
        out[i * 2 + 1] = (i16)CLAMP(r, -32767, 32767);
    }
    prof_add(PF_MIX, pt);
}

// ------------------------------------------------------------------ output
#ifdef NXDK
// Own AC97 driver on the Xbox. nxdk's SDL audio driver waits for an interrupt that only fires once
// both the analog and the S/PDIF DMA have finished a buffer; under xemu the S/PDIF side never
// reports, so the SDL audio thread mixed one buffer and then waited forever (no sound at all).
// Here a thread polls the analog DMA position (CIV) instead and refills finished buffers.
#include <hal/audio.h>
#include <windows.h>
#include <xboxkrnl/xboxkrnl.h>
#define HW_BUFS 6
#define HW_FRAMES 512                       // 10.7 ms per buffer, 64 ms queued (rides out a save write)
static u8 *s_hw[HW_BUFS];
static int s_desc_buf[32];                  // which buffer each of the 32 AC97 descriptors plays
static SDL_mutex *s_lock;
static void lock(void) { SDL_LockMutex(s_lock); }
static void unlock(void) { SDL_UnlockMutex(s_lock); }
extern AC97_DEVICE ac97Device;              // nxdk hal/audio.c (its descriptor tables + next index)

static int s_next;                          // next descriptor to submit (= ac97Device.nextDescriptor)
static int s_ep;                            // EP output running (see ep_open): the AC97 plays its FIFO, not s_hw
static void ep_submit(void);
static void hw_submit(int b)
{
    lock(); mix(NULL, s_hw[b], HW_FRAMES * 4); unlock();
    s_desc_buf[s_next] = b;
    XAudioProvideSamples(s_hw[b], HW_FRAMES * 4, FALSE);
    s_next = (s_next + 1) & 31;
}

// Keeps HW_BUFS buffers queued from the playing descriptor (CIV) on; a buffer is reused once the
// descriptor that last played it is behind CIV. Only the last valid index (LVI) is ever written after start:
// writing LVI restarts a halted engine by itself. Never set the run bit again or reset the bus master
// while it runs: that makes the AC97 jump past LVI into stale descriptors (an old buffer looping = the
// repeating beep) and xemu can abort on it.
static DWORD WINAPI audio_thread(LPVOID arg)
{
    (void)arg;
    volatile u8 *pb = (volatile u8 *)0xFEC00000;
    for (;;) {
        Sleep(2);
        int civ = pb[0x114] & 31;
        int queued = (s_next - civ) & 31;   // descriptors civ .. next-1 (the playing one included)
        if (queued > HW_BUFS) continue;     // CIV read mid-update: try again next tick
        while (queued < HW_BUFS) { if (s_ep) ep_submit(); else hw_submit(s_desc_buf[(s_next - HW_BUFS) & 31]); queued++; }
    }
    return 0;
}

// ---- APU output (preferred). Real games play through the MCPX APU, and xemu applies its Volume
// slider only there (apu/monitor.c: SDL stream gain on the APU monitor output); the AC97 path is not
// scaled, which is why the game ignored the slider. One looping stereo 16-bit voice plays a ring
// buffer at 48 kHz; a thread reads the voice's play position (CBO) and mixes ahead of it.
// xemu hears VP voices without any DSP microcode when its "Use DSP" option is off (the default:
// monitor point MON_VP). Register layout from xemu hw/xbox/mcpx/apu/apu_regs.h.
#define APU_BASE 0xFE800000u
#define APU_REG(o) (*(volatile u32 *)(APU_BASE + (o)))
#define APU_VOICE 64                            // first 2D voice (0..63 are 3D/HRTF voices)
#define APU_RING 8192                           // stereo frames in the voice's looping buffer (170 ms)
#define APU_AHEAD 3072                          // frames kept mixed ahead of the play position (64 ms)
#define APU_CHUNK 256
// The voice is NOT looped over the ring: xemu wraps a looping voice at EBO in the middle of a 32-sample
// read now and then, and that put a click into the output once per ring lap (every 170.7 ms, measured
// with tools/looprec). Instead the voice plays a 16M-frame linear buffer whose SGE table maps every
// 4 KB page onto the ring's 8 pages again and again, so the play position only wraps once every
// 5.8 minutes, and 2^24 frames is a whole number of ring laps (that wrap is seamless).
#define APU_LINEAR_FRAMES 0x1000000u                     // EBO + 1 (EBO is 24 bits)
#define APU_SGE_PAGES (APU_LINEAR_FRAMES * 4 / 0x1000)    // 16384 entries x 8 bytes = 128 KB
static u8 *s_apu_mem;                           // voices (0x80 each) + ring
static u32 *s_apu_sge;                          // SGE table (own contiguous block)
static i16 *s_apu_ring;
static volatile u32 *s_apu_v;                   // our voice's 0x80-byte block
static u32 s_apu_w;                             // next frame to write (ring index)
static u32 apu_cbo(void) { return s_apu_v[0x58 / 4] & 0xFFFFFF; }
static DWORD WINAPI apu_thread(LPVOID arg)
{
    (void)arg;
    for (;;) {
        Sleep(2);
        for (;;) {
            u32 cbo = apu_cbo() % APU_RING;
            if (s_ep) {   // the EP reads the same ring (ep_open): stay ahead of whichever reader is further along
                u32 e = (*(volatile u32 *)(APU_BASE + 0x50000 + 0xA000 + 0x104 * 4) & 0xFFFFFF) / 4 % APU_RING;
                if ((e - cbo + APU_RING) % APU_RING < APU_RING / 2) cbo = e;
            }
            u32 ahead = (s_apu_w - cbo + APU_RING) % APU_RING;
            // the player overtook the mixer (thread starved): restart a little ahead of it instead of
            // waiting a whole lap with stale audio in the ring
            if (ahead > APU_RING - APU_CHUNK * 4) { s_apu_w = (cbo + APU_CHUNK) / APU_CHUNK * APU_CHUNK % APU_RING; continue; }
            if (ahead >= APU_AHEAD) break;
            lock(); mix(NULL, (Uint8 *)(s_apu_ring + s_apu_w * 2), APU_CHUNK * 4); unlock();
            s_apu_w = (s_apu_w + APU_CHUNK) % APU_RING;
        }
    }
    return 0;
}
static int apu_open(void)
{
    const u32 voices = (APU_VOICE + 1) * 0x80, ring = APU_RING * 4;
    s_apu_mem = (u8 *)MmAllocateContiguousMemoryEx(voices + ring + 0x1000, 0, 0xFFFFFFFF, 0x1000, PAGE_READWRITE | PAGE_WRITECOMBINE);
    s_apu_sge = (u32 *)MmAllocateContiguousMemoryEx(APU_SGE_PAGES * 8, 0, 0xFFFFFFFF, 0x1000, PAGE_READWRITE);
    if (!s_apu_mem || !s_apu_sge) return 0;
    memset(s_apu_mem, 0, voices + ring + 0x1000);
    s_apu_ring = (i16 *)(((uintptr_t)s_apu_mem + voices + 0xFFF) & ~(uintptr_t)0xFFF);
    u8 *sg = (u8 *)s_apu_sge;
    for (u32 p = 0; p < APU_SGE_PAGES; p++) {          // SGE: one entry (phys addr, control) per 4 KB page, cycling over the ring
        s_apu_sge[p * 2] = (u32)MmGetPhysicalAddress((u8 *)s_apu_ring + (p % (ring / 0x1000)) * 0x1000);
        s_apu_sge[p * 2 + 1] = 0;
    }
    s_apu_v = (volatile u32 *)(s_apu_mem + APU_VOICE * 0x80);
    // voice: all 8 bins to mixbin 0 (front left/right in DirectSound), only volumes 0/1 open (0 = 0 dB, 0xFFF = off)
    s_apu_v[0x00 / 4] = 0;                                          // CFG_VBIN
    s_apu_v[0x04 / 4] = (1u << 16) | (1u << 25) | (1u << 27) | (1u << 28) | (1u << 30);   // CFG_FMT: 2 samples per block (one stereo frame = 4 bytes; 0 makes the APU step 2 bytes a frame), loop, stereo, S16, 16-bit container
    s_apu_v[0x18 / 4] = 0;                                          // CFG_MISC: filter bypass
    s_apu_v[0x20 / 4] = 0;                                          // CUR_PSL_START: BA (linear, through the SGE table)
    s_apu_v[0x24 / 4] = 0;                                          // CUR_PSH_SAMPLE: LBO
    s_apu_v[0x5C / 4] = APU_LINEAR_FRAMES - 1;                      // PAR_NEXT: EBO (last sample of the linear buffer)
    s_apu_v[0x60 / 4] = 0x000F000F;                                 // TAR_VOLA: vol0 = vol1 = 0 dB, vol6/7 low nibbles off
    s_apu_v[0x64 / 4] = 0xFFFFFFFF; s_apu_v[0x68 / 4] = 0xFFFFFFFF; // TAR_VOLB/C: vol2..7 off
    s_apu_v[0x7C / 4] = 0x0000FFFF;                                 // TAR_PITCH_LINK: pitch 0 (48 kHz), no next voice
    for (s_apu_w = 0; s_apu_w < APU_AHEAD; s_apu_w += APU_CHUNK) mix(NULL, (Uint8 *)(s_apu_ring + s_apu_w * 2), APU_CHUNK * 4);
    // empty voice lists (registers reset to 0 = "voice 0", not the 0xFFFF end marker)
    for (u32 o = 0x2054; o <= 0x2074; o += 4) APU_REG(o) = 0xFFFF;
    APU_REG(0x202C) = (u32)MmGetPhysicalAddress(s_apu_mem);         // VPVADDR
    APU_REG(0x2030) = (u32)MmGetPhysicalAddress(sg);                // VPSGEADDR
    APU_REG(0x1100) = 0;                                            // FECTL: methods free running
    APU_REG(0x20000 + 0x120) = 1u << 16;                            // SET_ANTECEDENT_VOICE: top of the 2D list
    APU_REG(0x20000 + 0x124) = APU_VOICE;                           // VOICE_ON
    APU_REG(0x2000) = 0x10;                                         // SECTL: XCNTMODE on (starts the frame clock)
    // is it playing? CBO moves 48 frames per ms
    u32 c0 = apu_cbo(); Sleep(60);
    u32 c1 = apu_cbo();
    if (c1 == c0) {
        APU_REG(0x20000 + 0x128) = APU_VOICE;                       // VOICE_OFF
        APU_REG(0x2000) = 0;
        snprintf(s_err, sizeof s_err, "apu stalled");
        return 0;
    }
    HANDLE h = CreateThread(NULL, 0, apu_thread, NULL, 0, NULL);
    if (!h) return 0;
    SetThreadPriority(h, THREAD_PRIORITY_HIGHEST);
    snprintf(s_err, sizeof s_err, "apu");
    return 1;
}

// ---- EP (encode processor) output: the route retail games use on real hardware (2026-12-11).
// On an Xbox the VP voice above only feeds the GP DSP's mix buffers; nothing reaches the speakers unless
// DSP microcode carries the mix on to an output FIFO that the AC97 plays (DirectSound's GP/EP images do).
// Here a tiny EP program does that: every EP frame (256 samples) it DMAs the next 1 KB block of the same
// ring the VP voice plays (EP scratch space maps onto the ring pages) into its X memory and on into output
// FIFO 0, and the AC97 plays FIFO 0's memory. xemu then behaves exactly as with retail games:
//   "Use DSP" off: it taps the VP voice (Volume slider) and writes silence into FIFO 0 (AC97 plays silence);
//   "Use DSP" on:  it runs this program and sends FIFO 0 to its output (Volume slider), FIFO memory silent.
// Real hardware: AC97 plays FIFO 0. Nothing is ever heard twice. Details from xemu hw/xbox/mcpx/apu (dsp_dma.c,
// gp_ep.c, interp): bootstrap copies scratch 0..8 KB into P memory when EPRST releases; X:$FFFFC4 bit 0 =
// idle until the next frame (the program MUST reach it every frame - with "Use DSP" on xemu runs the EP until
// it idles, so a stuck program would stall its audio thread); the DMA poll is bounded for the same reason.
#define EP_BLOCK 1024                           // bytes per EP frame (256 stereo S16 frames; xemu requires exactly this)
#define EP_FIFO_BLOCKS 8                        // output FIFO 0 ring = 8 KB, played by the AC97
#define EP_PROG_BYTES 0x2000                    // scratch 0..8 KB: the program image (bootstrap size)
#define EP_RING_PAGES (APU_RING * 4 / 0x1000)   // scratch 8 KB..: the VP ring's pages again
#define EP_PMEM(a) (*(volatile u32 *)(APU_BASE + 0x50000 + 0xA000 + (a) * 4))
#define EP_NODE1 0x100                          // P addresses of the two DMA nodes (DMA node space P = 0x2800 + addr); apu_thread reads word 4 at 0x104
#define EP_NODE2 0x110
static u32 *s_ep_prog;                          // program image (P words, 24-bit in 32)
static u8 *s_ep_fifo;                           // output FIFO 0 memory
static u32 *s_ep_sge;                           // scratch SGE (EP_RING_PAGES + 3 entries) then FIFO SGE (3 entries)
static int s_ep_blk;                            // next FIFO block to hand the AC97
static int ep_open(void)
{
    const int nscr = 2 + EP_RING_PAGES;
    s_ep_prog = (u32 *)MmAllocateContiguousMemoryEx(EP_PROG_BYTES, 0, 0xFFFFFFFF, 0x1000, PAGE_READWRITE);
    s_ep_fifo = (u8 *)MmAllocateContiguousMemoryEx(EP_FIFO_BLOCKS * EP_BLOCK, 0, 0xFFFFFFFF, 0x1000, PAGE_READWRITE | PAGE_WRITECOMBINE);
    s_ep_sge = (u32 *)MmAllocateContiguousMemoryEx(0x1000, 0, 0xFFFFFFFF, 0x1000, PAGE_READWRITE);
    if (!s_ep_prog || !s_ep_fifo || !s_ep_sge) return 0;
    memset(s_ep_prog, 0, EP_PROG_BYTES); memset(s_ep_fifo, 0, EP_FIFO_BLOCKS * EP_BLOCK); memset(s_ep_sge, 0, 0x1000);
    // where the EP starts reading: the block the VP voice is playing (already mixed, behind the write head)
    u32 start = (apu_cbo() % APU_RING) * 4 & ~(u32)(EP_BLOCK - 1);
    static const u32 prog[] = {
        0x08F494, 0x2800 + EP_NODE1,    // 00 movep #node1,x:$FFFFD4    DMA next block
        0x08F496, 0x000001,             // 02 movep #1,x:$FFFFD6        DMA start
        0x0A96A5, 0x00000E,             // 04 jset #5,x:$FFFFD6,$0E     wait for STOPPED (bounded: 5 polls)
        0x0A96A5, 0x00000E,
        0x0A96A5, 0x00000E,
        0x0A96A5, 0x00000E,
        0x0A96A5, 0x00000E,
        0x08F485, 0x000082,             // 0E movep #$82,x:$FFFFC5      clear DMA EOL + frame interrupts
        0x08F484, 0x000001,             // 10 movep #1,x:$FFFFC4        idle until the next EP frame
        0x0C0000,                       // 12 jmp $0000
    };
    memcpy(s_ep_prog, prog, sizeof prog);
    // node 1: scratch ring (circular, offset written back) -> X:$100, 512 x 16-bit (count, step 1)
    const u32 n1[7] = { 0x2800 + EP_NODE2, 0x0045D0, 0x200, 0x100, start, EP_PROG_BYTES, APU_RING * 4 - 1 };
    // node 2: X:$100 -> output FIFO 0, 512 x 16-bit, end of list
    const u32 n2[7] = { 0x004000, 0x004402, 0x200, 0x100, 0, 0, 0 };
    memcpy(s_ep_prog + EP_NODE1, n1, sizeof n1); memcpy(s_ep_prog + EP_NODE2, n2, sizeof n2);
    // scratch SGE: program pages, then the ring pages; one spare entry repeats the last page (MAXSGE read as
    // "last index" by xemu, possibly as a count on hardware: either way every index it may touch is valid)
    u32 *ss = s_ep_sge, *fs = s_ep_sge + 2 * (nscr + 1);
    for (int p = 0; p <= nscr; p++) {
        int q = p < nscr ? p : nscr - 1;
        ss[p * 2] = (u32)MmGetPhysicalAddress(q < 2 ? (u8 *)s_ep_prog + q * 0x1000 : (u8 *)s_apu_ring + (q - 2) * 0x1000);
    }
    const int nf = EP_FIFO_BLOCKS * EP_BLOCK / 0x1000;
    for (int p = 0; p <= nf; p++) fs[p * 2] = (u32)MmGetPhysicalAddress(s_ep_fifo + (p < nf ? p : nf - 1) * 0x1000);
    __asm__ __volatile__("sfence");
    APU_REG(0x50000 + 0xFFFC) = 0;                                  // EPRST: hold the EP in reset
    APU_REG(0x2048) = (u32)MmGetPhysicalAddress(ss);                // EPSADDR
    APU_REG(0x20DC) = nscr;                                         // EPSMAXSGE
    APU_REG(0x204C) = (u32)MmGetPhysicalAddress(fs);                // EPFADDR
    APU_REG(0x20E0) = nf;                                           // EPFMAXSGE
    APU_REG(0x4024) = 0;                                            // EPOFBASE0
    APU_REG(0x4028) = EP_FIFO_BLOCKS * EP_BLOCK;                    // EPOFEND0
    APU_REG(0x402C) = 0;                                            // EPOFCUR0
    APU_REG(0x50000 + 0xFFFC) = 3;                                  // EPRST: run (bootstrap loads the program)
    // running? its read offset (node 1 word 4, written back) moves one block per EP frame (5.3 ms)
    Sleep(40);
    if ((EP_PMEM(EP_NODE1 + 4) & 0xFFFFFF) == start) {
        APU_REG(0x50000 + 0xFFFC) = 0;
        return 0;                                                   // no EP: VP only (as before 2026-12-11)
    }
    // the AC97 plays FIFO 0 four blocks (21 ms) behind the EP's write position
    s_ep_blk = (int)((APU_REG(0x402C) & 0xFFFFFF) / EP_BLOCK + EP_FIFO_BLOCKS - 4) % EP_FIFO_BLOCKS;
    return 1;
}
static void ep_submit(void)
{
    s_desc_buf[s_next] = 0;
    XAudioProvideSamples(s_ep_fifo + s_ep_blk * EP_BLOCK, EP_BLOCK, FALSE);
    s_ep_blk = (s_ep_blk + 1) % EP_FIFO_BLOCKS;
    s_next = (s_next + 1) & 31;
}

static int out_open(void)
{
    s_lock = SDL_CreateMutex();
    if (apu_open()) {
        s_apu = 1; audio_set_levels(s_music_level, s_sfx_level);
        if (ep_open()) {   // real-hardware route: the AC97 plays the EP's output FIFO (silent in xemu, which taps the APU)
            XAudioInit(16, 2, NULL, NULL);
            s_ep = 1; s_next = ac97Device.nextDescriptor;
            for (int b = 0; b < HW_BUFS; b++) ep_submit();
            XAudioPlay();
            HANDLE h = CreateThread(NULL, 0, audio_thread, NULL, 0, NULL);
            if (h) SetThreadPriority(h, THREAD_PRIORITY_HIGHEST);
            snprintf(s_err, sizeof s_err, "apu+ep");
        }
        return 1;
    }
    XAudioInit(16, 2, NULL, NULL);
    for (int b = 0; b < HW_BUFS; b++) {
        s_hw[b] = (u8 *)MmAllocateContiguousMemoryEx(HW_FRAMES * 4, 0, 0xFFFFFFFF, 0, PAGE_READWRITE | PAGE_WRITECOMBINE);
        if (!s_hw[b]) { snprintf(s_err, sizeof s_err, "no dma memory"); return 0; }
    }
    s_next = ac97Device.nextDescriptor;
    for (int b = 0; b < HW_BUFS; b++) hw_submit(b);
    XAudioPlay();
    HANDLE h = CreateThread(NULL, 0, audio_thread, NULL, 0, NULL);
    if (!h) { snprintf(s_err, sizeof s_err, "no thread"); return 0; }
    SetThreadPriority(h, THREAD_PRIORITY_HIGHEST);
    snprintf(s_err, sizeof s_err, "ac97");
    return 1;
}
#else
static void lock(void) { SDL_LockAudioDevice(s_dev); }
static void unlock(void) { SDL_UnlockAudioDevice(s_dev); }
static int out_open(void)
{
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) { snprintf(s_err, sizeof s_err, "init: %s", SDL_GetError()); return 0; }
    SDL_AudioSpec want, have;
    memset(&want, 0, sizeof want);
    want.freq = OUT_RATE; want.format = AUDIO_S16LSB; want.channels = 2; want.samples = 1024; want.callback = mix;
    s_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (!s_dev) { snprintf(s_err, sizeof s_err, "open: %s", SDL_GetError()); return 0; }
    SDL_PauseAudioDevice(s_dev, 0);
    return 1;
}
#endif

// ------------------------------------------------------------------ API
void audio_init(void)
{
    synth_all();
    s_ok = out_open();
}

void audio_sfx_ex(int id, int vol, float pitch, int pan)
{
    if (!s_ok || id < 0 || id >= NUM_SFX || !s_sfx[id].pcm) return;
    // the same effect at most once every 35 ms (hit/kill spam in big swarms)
    u32 now = SDL_GetTicks();
    if (now - s_last_play[id] < 35 && s_last_play[id]) return;
    s_last_play[id] = now;
    lock();
    int best = -1; uint64_t oldest = 0;
    for (int v = 0; v < MAX_VOICES; v++) {
        if (!s_voice[v].pcm) { best = v; break; }
        if (s_voice[v].pos >= oldest) { oldest = s_voice[v].pos; best = v; }
    }
    Voice *vo = &s_voice[best];
    vo->pcm = s_sfx[id].pcm; vo->len = s_sfx[id].len; vo->pos = 0;
    vo->step = (u32)(pitch * 65536.0f); vo->vol = CLAMP(vol, 0, 512); vo->pan = CLAMP(pan, -200, 200);
    unlock();
}

void audio_sfx(int id) { audio_sfx_ex(id, 256, 1.0f, 0); }

void audio_music(const char *name)
{
#ifndef NXDK
    static char logged[32];   // test: which song starts (also in bot runs, which have no sound)
    if (getenv("RS_MUSICLOG") && strcmp(logged, name ? name : "none")) { snprintf(logged, sizeof logged, "%s", name ? name : "none"); printf("music %s\n", logged); }
#endif
    if (!s_ok) return;
    if (name && !strcmp(name, s_music_name) && s_adx.f) return;
    lock();
    s_rd = s_wr = 0;                  // drop what was buffered
    unlock();
    s_music_name[0] = 0;
    if (!name) { adx_close(); return; }
    if (adx_open(name)) snprintf(s_music_name, sizeof s_music_name, "%s", name);
    s_music_vol = 0;                  // fade in
}

void audio_music_volume(int vol) { s_music_target = CLAMP(vol, 0, 256); }

// main thread: keep the music ring full
static int fill_ring(void)
{
    Adx *a = &s_adx;
    while (s_wr - s_rd < RING - 64) {
        // linear resample to 48 kHz
        // 4-point cubic (Catmull-Rom) resample to 48 kHz: linear interpolation dulled the highs and added
        // aliasing (most of all on the 32 kHz Forest track), and its (cur - prev) * frac product could overflow
        while (a->frac >= 65536) {
            a->frac -= 65536;
            memmove(a->h[0], a->h[1], sizeof a->h[0] * 3);
            if (!adx_next(&a->h[3][0], &a->h[3][1])) { adx_close(); s_music_name[0] = 0; return 0; }
        }
        float t = a->frac * (1.0f / 65536);
        u32 k = s_wr % RING;
        for (int c = 0; c < 2; c++) {
            float p0 = a->h[0][c], p1 = a->h[1][c], p2 = a->h[2][c], p3 = a->h[3][c];
            float v = p1 + 0.5f * t * (p2 - p0 + t * (2 * p0 - 5 * p1 + 4 * p2 - p3 + t * (3 * (p1 - p2) + p3 - p0)));
            s_ring[k * 2 + c] = (i16)CLAMP((int)v, -32768, 32767);
        }
        __asm__ volatile("" ::: "memory");   // ring data before the index the mixer reads
        s_wr++;
        a->frac += a->step;
    }
    return 1;
}

void audio_update(void)
{
    unsigned long long pt = prof_t();
    if (s_ok && s_adx.f) fill_ring();
    prof_add(PF_AUDIO, pt);
}

// PC test: decode an ADX through the same path to a 48 kHz WAV (checks the decoder/resampler)
void audio_dump_wav(const char *adx, const char *wav, int secs)
{
#ifndef NXDK
    if (!adx_open(adx)) { fprintf(stderr, "can't open %s\n", adx); return; }
    fprintf(stderr, "%s: %d ch, %d Hz, %u samples, loop %u (%u..%u)\n", adx, s_adx.ch, s_adx.rate,
            (unsigned)s_adx.total, (unsigned)s_adx.loop_on, (unsigned)s_adx.loop_start, (unsigned)s_adx.loop_end);
    FILE *f = fopen(wav, "wb");
    if (!f) return;
    u32 frames = (u32)secs * OUT_RATE, bytes = frames * 4;
    u8 hd[44] = { 'R', 'I', 'F', 'F' };
    *(u32 *)(hd + 4) = 36 + bytes; memcpy(hd + 8, "WAVEfmt ", 8); *(u32 *)(hd + 16) = 16;
    *(u16 *)(hd + 20) = 1; *(u16 *)(hd + 22) = 2; *(u32 *)(hd + 24) = OUT_RATE; *(u32 *)(hd + 28) = OUT_RATE * 4;
    *(u16 *)(hd + 32) = 4; *(u16 *)(hd + 34) = 16; memcpy(hd + 36, "data", 4); *(u32 *)(hd + 40) = bytes;
    fwrite(hd, 1, 44, f);
    double sum = 0; int peak = 0;
    for (u32 done = 0; done < frames;) {
        s_rd = s_wr = 0;
        if (!fill_ring()) break;
        u32 n = MINF(s_wr, frames - done);
        for (u32 i = 0; i < n * 2; i++) { int v = s_ring[i]; sum += (double)v * v; if (abs(v) > peak) peak = abs(v); }
        fwrite(s_ring, 4, n, f); done += n;
    }
    fclose(f);
    fprintf(stderr, "rms %.0f peak %d\n", sqrt(sum / (frames * 2.0)), peak);
    // effects too, one after another
    char p[300]; snprintf(p, sizeof p, "%s.sfx.wav", wav);
    synth_all();
    f = fopen(p, "wb"); if (!f) return;
    u32 tot = 0; for (int i = 0; i < NUM_SFX; i++) tot += s_sfx[i].len + OUT_RATE / 4;
    *(u16 *)(hd + 22) = 1; *(u32 *)(hd + 28) = OUT_RATE * 2; *(u16 *)(hd + 32) = 2;
    *(u32 *)(hd + 4) = 36 + tot * 2; *(u32 *)(hd + 40) = tot * 2;
    fwrite(hd, 1, 44, f);
    i16 *gap = (i16 *)calloc(OUT_RATE / 4, 2);
    for (int i = 0; i < NUM_SFX; i++) { fwrite(s_sfx[i].pcm, 2, s_sfx[i].len, f); fwrite(gap, 2, OUT_RATE / 4, f); }
    fclose(f); free(gap);
#else
    (void)adx; (void)wav; (void)secs;
#endif
}

int audio_follows_system_volume(void) { return s_apu; }
int audio_state(void) { return s_ok | (s_adx.f ? 2 : 0) | (int)(((s_wr - s_rd) * 16 / RING) << 2); }

const char *audio_debug(void) { static char b[160]; snprintf(b, sizeof b, "st %d mix %u %s", audio_state(), (unsigned)s_mix_calls, s_err); return b; }
