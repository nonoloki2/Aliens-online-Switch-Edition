#include "audio.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "SDL.h"
#include "data.h"

#define MIX_RATE 48000
#define MAX_VOICES 32
#define REF_DIST 128.0f     /* até 2 células o som não atenua */
#define MAX_DIST 3200.0f    /* 50 m */

struct AoSound {
    float *pcm;   /* mono; MIX_RATE, ou a taxa original no modo "como o AvP" */
    int len;
    float step;   /* amostras de pcm por amostra de saída (1 = já em MIX_RATE) */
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
            if (ip >= len - 3) {
                if (v->loop) {
                    p -= len - 3;
                    ip = (int)p;
                } else {
                    v->snd = NULL;
                    break;
                }
            }
            /* Hermite cúbico (como o resampler "cubic" do OpenAL Soft usado no AvP) */
            float fr = (float)(p - ip);
            float y0 = ip > 0 ? pcm[ip - 1] : v->loop ? pcm[len - 4] : pcm[ip], y1 = pcm[ip], y2 = pcm[ip + 1], y3 = pcm[ip + 2];
            float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            float s = ((c3 * fr + c2) * fr + c1) * fr + y1;
            gl += sl;
            gr += sr;
            acc[f * 2] += s * gl;
            acc[f * 2 + 1] += s * gr;
            p += v->rate * v->snd->step;
        }
        v->pos = p;
        v->gl = v->tl;
        v->gr = v->tr;
    }
    for (int f = 0; f < frames * 2; f++) {
        /* ganho 2D do AvP (VOLUME_PLAT2DSCALE = 96/128) e limitador só acima de 0,9 */
        float x = acc[f] * 0.75f, ax = fabsf(x);
        if (ax > 0.9f)
            x = (x > 0 ? 1.0f : -1.0f) * (0.9f + 0.1f * tanhf((ax - 0.9f) * 10.0f));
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

/* Passa-baixa Butterworth de 2 polos (biquad), aplicado duas vezes = 4ª ordem.
 * Os sons do AvP são de 8 bits a 10–16 kHz: sem isso o reamostrador deixa imagens
 * espectrais e o chiado de quantização acima da banda original ("estridente"). */
static void lowpass(float *x, int n, float fc, float fs)
{
    if (fc >= fs * 0.45f)
        return;
    float w = 2.0f * 3.14159265f * fc / fs, cw = cosf(w), al = sinf(w) / (2.0f * 0.7071068f);
    float a0 = 1.0f + al;
    float b0 = (1.0f - cw) * 0.5f / a0, b1 = (1.0f - cw) / a0, b2 = b0;
    float a1 = -2.0f * cw / a0, a2 = (1.0f - al) / a0;
    for (int pass = 0; pass < 2; pass++) {
        float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        for (int i = 0; i < n; i++) {
            float y = b0 * x[i] + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = x[i];
            y2 = y1; y1 = y;
            x[i] = y;
        }
    }
}

/* Laços (pulse rifle, lança-chamas) são processados como sinal periódico: o arquivo
 * é repetido 3 vezes, convertido e filtrado, e fica só a cópia do meio. Assim o
 * reamostrador e o filtro não criam emenda, e não há rampa nem zeros no ponto do laço
 * (com 0,34 s de laço isso estalava ~3 vezes por segundo). */
static AoSound *load(const char *path, int loop, int raw)
{
    SDL_AudioSpec spec;
    Uint8 *buf;
    Uint32 len;
    if (!SDL_LoadWAV(path, &spec, &buf, &len))
        return NULL;
    if (raw) {
        /* Como o OpenAL Soft do nosso AvP: a amostra fica na taxa original e o mixer
         * reamostra direto com interpolação cúbica, sem filtro nenhum. Mantém o brilho
         * (inclusive o "chiado" de 8 bits) que faz parte do som do pulse rifle. */
        SDL_AudioStream *st = SDL_NewAudioStream(spec.format, spec.channels, spec.freq, AUDIO_F32SYS, 1, spec.freq);
        if (!st) {
            SDL_FreeWAV(buf);
            return NULL;
        }
        SDL_AudioStreamPut(st, buf, (int)len);
        SDL_AudioStreamFlush(st);
        SDL_FreeWAV(buf);
        int n = SDL_AudioStreamAvailable(st) / 4;
        AoSound *s = malloc(sizeof(AoSound));
        s->len = n + 3;
        s->step = (float)spec.freq / MIX_RATE;
        s->pcm = calloc((size_t)n + 4, sizeof(float));
        if (n > 0)
            SDL_AudioStreamGet(st, s->pcm, n * 4);
        SDL_FreeAudioStream(st);
        if (loop && n >= 3)
            for (int i = 0; i < 3; i++)
                s->pcm[n + i] = s->pcm[i];
        return s;
    }
    /* SDL_AudioStream usa sinc com janela (bem melhor que o SDL_AudioCVT) */
    SDL_AudioStream *st = SDL_NewAudioStream(spec.format, spec.channels, spec.freq, AUDIO_F32SYS, 1, MIX_RATE);
    if (!st) {
        SDL_FreeWAV(buf);
        return NULL;
    }
    int reps = loop ? 3 : 1;
    for (int r = 0; r < reps; r++)
        SDL_AudioStreamPut(st, buf, (int)len);
    SDL_AudioStreamFlush(st);
    SDL_FreeWAV(buf);
    int total = SDL_AudioStreamAvailable(st) / 4;
    float *tmp = calloc((size_t)total + 1, sizeof(float));
    if (total > 0)
        SDL_AudioStreamGet(st, tmp, total * 4);
    SDL_FreeAudioStream(st);
    /* corte só acima de 0,48 da taxa de origem: tira o chiado de quantização sem abafar */
    lowpass(tmp, total, spec.freq * 0.48f, MIX_RATE);
    int n = total, off = 0;
    if (loop) {
        n = (int)((double)(len / (SDL_AUDIO_BITSIZE(spec.format) / 8 * spec.channels)) * MIX_RATE / spec.freq + 0.5);
        off = n;
        if (off + n > total)
            n = total - off;
    }
    AoSound *s = malloc(sizeof(AoSound));
    s->len = n + 3;
    s->step = 1.0f;
    s->pcm = calloc((size_t)n + 4, sizeof(float));
    memcpy(s->pcm, tmp + off, sizeof(float) * (size_t)(n > 0 ? n : 0));
    free(tmp);
    /* 8 bits sem sinal deixam um pequeno deslocamento DC: remove */
    double dc = 0;
    for (int i = 0; i < n; i++)
        dc += s->pcm[i];
    if (n)
        dc /= n;
    for (int i = 0; i < n; i++)
        s->pcm[i] -= (float)dc;
    if (loop && n >= 3) {
        /* o interpolador lê 3 amostras à frente: no laço elas são o começo */
        for (int i = 0; i < 3; i++)
            s->pcm[n + i] = s->pcm[i];
    } else {
        /* rampa de 2 ms no fim contra estalos */
        int ramp = MIX_RATE / 500;
        for (int i = 0; i < ramp && i < n / 2; i++)
            s->pcm[n - 1 - i] *= (float)i / ramp;
    }
    return s;
}

AoSound *ao_sound_load(const char *path) { return load(path, 0, 0); }
AoSound *ao_sound_load_loop(const char *path) { return load(path, 1, 0); }
AoSound *ao_sound_load_avp(const char *path, int loop) { return load(path, loop, 1); }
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
    if (!s)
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

void ao_sound_set_rate(int handle, float rate)
{
    SDL_LockAudioDevice(g_dev);
    Voice *v = find(handle);
    if (v)
        v->rate = rate > 0 ? rate : 1.0f;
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

int ao_audio_record(const char *path, float seconds, void (*tick)(float dt))
{
    /* teste sem dispositivo: roda o mixer em blocos de 1/60 s e grava WAV 16 bits estéreo */
    int frames = MIX_RATE / 60, blocks = (int)(seconds * 60);
    FILE *f = fopen(path, "wb");
    if (!f)
        return -1;
    int16_t *blk = malloc((size_t)frames * 4);
    uint32_t data = (uint32_t)blocks * frames * 4, riff = 36 + data, fmt = 16, rate = MIX_RATE, br = MIX_RATE * 4;
    uint16_t pcm = 1, ch = 2, align = 4, bits = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmt, 4, 1, f);
    fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&rate, 4, 1, f); fwrite(&br, 4, 1, f);
    fwrite(&align, 2, 1, f); fwrite(&bits, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f);
    for (int b = 0; b < blocks; b++) {
        tick(1.0f / 60.0f);
        mix(NULL, (Uint8 *)blk, frames * 4);
        fwrite(blk, 4, (size_t)frames, f);
    }
    free(blk);
    fclose(f);
    return 0;
}