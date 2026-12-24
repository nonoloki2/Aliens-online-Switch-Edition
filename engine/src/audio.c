#include "audio.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "SDL.h"
#include "data.h"

#define MIX_RATE 48000
#define MAX_VOICES 32
#define REF_DIST 128.0f     /* até 2 células o som não atenua */
#define MAX_DIST 3200.0f    /* 50 m */

struct AoSound {
    float *pcm;   /* mono, MIX_RATE */
    int len;
};

typedef struct {
    AoSound *snd;
    double pos;
    float rate, volume;
    float gl, gr;          /* ganhos atuais (aplicados no mixer) */
    float tl, tr;          /* ganhos alvo (suavizados para não estalar) */
    int loop, handle, spatial;
    float at[3];
} Voice;

static SDL_AudioDeviceID g_dev;
static Voice g_voice[MAX_VOICES];
static int g_next_handle = 1;
static float g_lpos[3], g_lyaw;

static void gains_for(Voice *v)
{
    if (!v->spatial) {
        v->tl = v->tr = v->volume;
        return;
    }
    float dx = v->at[0] - g_lpos[0], dy = v->at[1] - g_lpos[1], dz = v->at[2] - g_lpos[2];
    float d = sqrtf(dx * dx + dy * dy + dz * dz);
    float att = d <= REF_DIST ? 1.0f : REF_DIST / d;
    if (d > MAX_DIST)
        att = 0;
    else if (d > MAX_DIST * 0.7f)
        att *= (MAX_DIST - d) / (MAX_DIST * 0.3f);
    /* lado: produto com o vetor "direita" da câmera (yaw 0 = +x, direita = +y) */
    float side = 0;
    if (d > 1.0f)
        side = (-sinf(g_lyaw) * dx + cosf(g_lyaw) * dy) / d;
    float pan = side * 0.8f;
    v->tl = v->volume * att * sqrtf(0.5f * (1.0f - pan));
    v->tr = v->volume * att * sqrtf(0.5f * (1.0f + pan));
}

static void mix(void *ud, Uint8 *stream, int bytes)
{
    int16_t *out = (int16_t *)stream;
    int frames = bytes / 4;
    static float acc[4096 * 2];
    if (frames > 4096)
        frames = 4096;
    memset(acc, 0, sizeof(float) * frames * 2);
    for (int i = 0; i < MAX_VOICES; i++) {
        Voice *v = &g_voice[i];
        if (!v->snd)
            continue;
        const float *pcm = v->snd->pcm;
        int len = v->snd->len;
        float gl = v->gl, gr = v->gr;
        float sl = (v->tl - gl) / frames, sr = (v->tr - gr) / frames;
        double p = v->pos;
        for (int f = 0; f < frames; f++) {
            int ip = (int)p;
            if (ip >= len - 1) {
                if (v->loop) {
                    p -= len - 1;
                    ip = (int)p;
                } else {
                    v->snd = NULL;
                    break;
                }
            }
            float fr = (float)(p - ip);
            float s = pcm[ip] + (pcm[ip + 1] - pcm[ip]) * fr;
            gl += sl;
            gr += sr;
            acc[f * 2] += s * gl;
            acc[f * 2 + 1] += s * gr;
            p += v->rate;
        }
        v->pos = p;
        v->gl = v->tl;
        v->gr = v->tr;
    }
    for (int f = 0; f < frames * 2; f++) {
        /* limitador suave para várias armas ao mesmo tempo */
        float x = acc[f];
        x = x / (1.0f + fabsf(x) * 0.25f);
        int s = (int)(x * 32767.0f);
        out[f] = (int16_t)(s > 32767 ? 32767 : s < -32768 ? -32768 : s);
    }
}

int ao_audio_init(void)
{
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) {
        ao_log("áudio: SDL_INIT_AUDIO falhou: %s", SDL_GetError());
        return -1;
    }
    SDL_AudioSpec want = {0}, have;
    want.freq = MIX_RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = mix;
    g_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (!g_dev) {
        ao_log("áudio: dispositivo não abriu: %s", SDL_GetError());
        return -1;
    }
    SDL_PauseAudioDevice(g_dev, 0);
    ao_log("áudio: %d Hz, %d canais, buffer %d", have.freq, have.channels, have.samples);
    return 0;
}

void ao_audio_shutdown(void)
{
    if (g_dev)
        SDL_CloseAudioDevice(g_dev);
    g_dev = 0;
}

AoSound *ao_sound_load(const char *path)
{
    SDL_AudioSpec spec;
    Uint8 *buf;
    Uint32 len;
    if (!SDL_LoadWAV(path, &spec, &buf, &len))
        return NULL;
    SDL_AudioCVT cvt;
    if (SDL_BuildAudioCVT(&cvt, spec.format, spec.channels, spec.freq, AUDIO_F32SYS, 1, MIX_RATE) < 0) {
        SDL_FreeWAV(buf);
        return NULL;
    }
    cvt.len = (int)len;
    cvt.buf = SDL_malloc((size_t)len * cvt.len_mult + 16);
    memcpy(cvt.buf, buf, len);
    SDL_FreeWAV(buf);
    if (cvt.needed && SDL_ConvertAudio(&cvt) < 0) {
        SDL_free(cvt.buf);
        return NULL;
    }
    int n = (cvt.needed ? cvt.len_cvt : cvt.len) / 4;
    AoSound *s = malloc(sizeof(AoSound));
    s->len = n + 1;
    s->pcm = malloc(sizeof(float) * (n + 1));
    memcpy(s->pcm, cvt.buf, sizeof(float) * n);
    s->pcm[n] = n ? s->pcm[n - 1] : 0;
    SDL_free(cvt.buf);
    return s;
}

void ao_sound_free(AoSound *s)
{
    if (!s)
        return;
    SDL_LockAudioDevice(g_dev);
    for (int i = 0; i < MAX_VOICES; i++)
        if (g_voice[i].snd == s)
            g_voice[i].snd = NULL;
    SDL_UnlockAudioDevice(g_dev);
    free(s->pcm);
    free(s);
}

float ao_sound_seconds(const AoSound *s) { return s ? (float)s->len / MIX_RATE : 0; }

int ao_sound_play(AoSound *s, int flags, float volume, float rate, const float *pos)
{
    if (!s || !g_dev)
        return 0;
    SDL_LockAudioDevice(g_dev);
    int slot = -1;
    for (int i = 0; i < MAX_VOICES && slot < 0; i++)
        if (!g_voice[i].snd)
            slot = i;
    if (slot < 0) {
        /* rouba a voz mais antiga que não seja laço */
        int oldest = 0x7fffffff;
        for (int i = 0; i < MAX_VOICES; i++)
            if (!g_voice[i].loop && g_voice[i].handle < oldest) {
                oldest = g_voice[i].handle;
                slot = i;
            }
    }
    int h = 0;
    if (slot >= 0) {
        Voice *v = &g_voice[slot];
        memset(v, 0, sizeof(*v));
        v->snd = s;
        v->rate = rate > 0 ? rate : 1.0f;
        v->volume = volume;
        v->loop = flags & AO_SND_LOOP;
        v->handle = h = g_next_handle++;
        if (pos) {
            v->spatial = 1;
            memcpy(v->at, pos, sizeof(v->at));
        }
        gains_for(v);
        v->gl = v->tl;
        v->gr = v->tr;
    }
    SDL_UnlockAudioDevice(g_dev);
    return h;
}

static Voice *find(int h)
{
    if (!h)
        return NULL;
    for (int i = 0; i < MAX_VOICES; i++)
        if (g_voice[i].snd && g_voice[i].handle == h)
            return &g_voice[i];
    return NULL;
}

void ao_sound_stop(int handle)
{
    SDL_LockAudioDevice(g_dev);
    Voice *v = find(handle);
    if (v)
        v->snd = NULL;
    SDL_UnlockAudioDevice(g_dev);
}

int ao_sound_playing(int handle)
{
    SDL_LockAudioDevice(g_dev);
    int r = find(handle) != NULL;
    SDL_UnlockAudioDevice(g_dev);
    return r;
}

void ao_sound_set_pos(int handle, const float *pos)
{
    SDL_LockAudioDevice(g_dev);
    Voice *v = find(handle);
    if (v && v->spatial)
        memcpy(v->at, pos, sizeof(v->at));
    SDL_UnlockAudioDevice(g_dev);
}

void ao_audio_listener(const float *pos, float yaw)
{
    if (!g_dev)
        return;
    SDL_LockAudioDevice(g_dev);
    memcpy(g_lpos, pos, sizeof(g_lpos));
    g_lyaw = yaw;
    for (int i = 0; i < MAX_VOICES; i++)
        if (g_voice[i].snd)
            gains_for(&g_voice[i]);
    SDL_UnlockAudioDevice(g_dev);
}
