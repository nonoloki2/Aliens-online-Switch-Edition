#include "weapon.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "data.h"

/* ---- sons (padrão do AvP: início + laço enquanto segura + fim ao soltar) ---- */
enum {
    S_PULSE_START, S_PULSE_LOOP, S_PULSE_END, S_PULSE_EMPTY,
    S_SMART1, S_SMART2, S_SMART3,
    S_FLAME_START, S_FLAME_LOOP, S_FLAME_END,
    S_ALIEN_DEATH,
    S_COUNT
};
static const char *SND_FILE[S_COUNT] = {
    "pulse_start.wav", "pulse_loop.wav", "pulse_end.wav", "pulse_empty.wav",
    "smart1.wav", "smart2.wav", "smart3.wav",
    "flame_start.wav", "flame_loop.wav", "flame_end.wav",
    "alien_death.wav",
};
static AoSound *g_snd[S_COUNT];

/* afinação por arma (semitons) e o multiplicador de velocidade correspondente */
static int g_tune[AO_WPN_COUNT];
static float tune_rate(int w) { return powf(2.0f, g_tune[w] / 12.0f); }

typedef struct {
    const char *name;
    float interval;   /* segundos entre disparos (lança-chamas: entre jatos de partículas) */
    float spread;     /* radianos */
    float range;
} WeaponDef;

static const WeaponDef DEF[AO_WPN_COUNT] = {
    {"Pulse rifle M41A", 1.0f / 11.0f, 0.020f, 4000.0f},
    {"Smart gun M56", 1.0f / 13.0f, 0.012f, 4000.0f},
    {"Lança-chamas M240", 1.0f / 60.0f, 0.10f, 420.0f},
};

/* ---- efeitos ---- */
typedef struct {
    float p[3], v[3];
    float life, max_life, size, grow;
    int kind;   /* 0 faísca, 1 chama, 2 fumaça, 3 traçante */
} Fx;

#define MAX_FX 1536
static Fx g_fx[MAX_FX];
static int g_nfx;

static int g_cur, g_held, g_loop_h;
static float g_cool, g_flash, g_kick;

static float frand(void) { return (float)rand() / (float)RAND_MAX; }

void ao_weapons_init(void)
{
    char path[640];
    int ok = 0;
    for (int i = 0; i < S_COUNT; i++) {
        snprintf(path, sizeof(path), "%s/avp_sounds/%s", g_datadir, SND_FILE[i]);
        if (i <= S_PULSE_EMPTY)   /* pulse rifle: exatamente como o OpenAL do AvP toca */
            g_snd[i] = ao_sound_load_avp(path, i == S_PULSE_LOOP);
        else
            g_snd[i] = i == S_FLAME_LOOP ? ao_sound_load_loop(path) : ao_sound_load(path);
        if (g_snd[i])
            ok++;
        else
            ao_log("arma: som %s ausente (rode tools/avp_sounds.py)", path);
    }
    ao_log("armas: %d de %d sons do AvP carregados", ok, S_COUNT);
}

void ao_sfx_alien_death(const float *pos)
{
    /* um pouco de variação para os gritos não soarem idênticos (±1 semitom) */
    float semis = ((rand() & 255) - 128) / 128.0f;
    ao_sound_play(g_snd[S_ALIEN_DEATH], 0, 1.0f, powf(2.0f, semis / 12.0f), pos);
}

const char *ao_weapons_name(int id) { return (id >= 0 && id < AO_WPN_COUNT) ? DEF[id].name : "?"; }
int ao_weapons_current(void) { return g_cur; }

void ao_weapons_stop(void)
{
    ao_sound_stop(g_loop_h);
    g_loop_h = 0;
    g_held = 0;
    g_nfx = 0;
}

void ao_weapons_select(int id)
{
    if (id < 0 || id >= AO_WPN_COUNT || id == g_cur)
        return;
    ao_sound_stop(g_loop_h);
    g_loop_h = 0;
    g_held = 0;
    g_cur = id;
    g_cool = 0.25f;   /* tempo de troca */
    ao_log("arma: %s", DEF[id].name);
}

void ao_weapons_cycle(int dir) { ao_weapons_select((g_cur + AO_WPN_COUNT + dir) % AO_WPN_COUNT); }

static Fx *spawn(int kind)
{
    if (g_nfx >= MAX_FX)
        return NULL;
    Fx *f = &g_fx[g_nfx++];
    memset(f, 0, sizeof(*f));
    f->kind = kind;
    return f;
}

static void dir_from(float yaw, float pitch, float spread, float d[3])
{
    float a = frand() * 6.2831853f, r = sqrtf(frand()) * spread;
    float ya = yaw + cosf(a) * r, pa = pitch + sinf(a) * r;
    d[0] = cosf(ya) * cosf(pa);
    d[1] = sinf(ya) * cosf(pa);
    d[2] = sinf(pa);
}

/* boca do cano: um pouco à direita e abaixo do olho */
static void muzzle(const float *eye, float yaw, float pitch, float m[3])
{
    float f[3] = {cosf(yaw) * cosf(pitch), sinf(yaw) * cosf(pitch), sinf(pitch)};
    float r[2] = {-sinf(yaw), cosf(yaw)};
    m[0] = eye[0] + f[0] * 34 + r[0] * 8;
    m[1] = eye[1] + f[1] * 34 + r[1] * 8;
    m[2] = eye[2] + f[2] * 34 - 9;
}

static void hitscan(const AoLevel *lv, const float *eye, float yaw, float pitch, float spread, float range, int smart)
{
    float d[3], hit[3], m[3];
    dir_from(yaw, pitch, spread, d);
    float t = ao_trace(lv, eye, d, range, hit);
    muzzle(eye, yaw, pitch, m);
    /* traçante */
    Fx *tr = spawn(3);
    if (tr) {
        memcpy(tr->p, m, sizeof(m));
        float speed = 9000.0f;
        float len = sqrtf((hit[0] - m[0]) * (hit[0] - m[0]) + (hit[1] - m[1]) * (hit[1] - m[1]) + (hit[2] - m[2]) * (hit[2] - m[2]));
        for (int k = 0; k < 3; k++)
            tr->v[k] = (hit[k] - m[k]) / (len > 1 ? len : 1) * speed;
        tr->max_life = tr->life = len / speed;
        tr->size = smart ? 1.6f : 1.3f;
    }
    if (t >= range)
        return;
    /* faíscas no impacto, voltando um pouco para fora da parede */
    int n = 5 + rand() % 4;
    for (int i = 0; i < n; i++) {
        Fx *f = spawn(0);
        if (!f)
            break;
        for (int k = 0; k < 3; k++) {
            f->p[k] = hit[k] - d[k] * 2;
            f->v[k] = (-d[k] * 0.6f + (frand() - 0.5f) * 1.6f) * 260.0f;
        }
        f->v[2] += 80.0f;
        f->max_life = f->life = 0.18f + frand() * 0.22f;
        f->size = 1.2f + frand() * 1.0f;
    }
    Fx *puff = spawn(2);
    if (puff) {
        for (int k = 0; k < 3; k++)
            puff->p[k] = hit[k] - d[k] * 4;
        puff->v[2] = 20.0f;
        puff->max_life = puff->life = 0.5f;
        puff->size = 4.0f;
        puff->grow = 18.0f;
    }
}

static void flame_burst(const float *eye, float yaw, float pitch)
{
    float m[3];
    muzzle(eye, yaw, pitch, m);
    for (int i = 0; i < 2; i++) {
        Fx *f = spawn(1);
        if (!f)
            return;
        float d[3];
        dir_from(yaw, pitch, DEF[AO_WPN_FLAME].spread, d);
        float sp = 520.0f + frand() * 160.0f;
        memcpy(f->p, m, sizeof(m));
        for (int k = 0; k < 3; k++)
            f->v[k] = d[k] * sp;
        f->max_life = f->life = 0.55f + frand() * 0.25f;
        f->size = 1.2f;
        f->grow = 24.0f + frand() * 10.0f;
    }
}

static int g_smart_h, g_smart_last = -1;

/* Igual ao psndproj.c do AvP: o próximo disparo só começa quando o anterior acaba
 * (um canal só), nunca repete o mesmo dos três em seguida, altura ±1 semitom. */
static void smart_sound_tick(void)
{
    if (g_smart_h && ao_sound_playing(g_smart_h))
        return;
    int r = rand() % 3;
    if (r == g_smart_last)
        r = (r + 1) % 3;
    g_smart_last = r;
    float semis = ((rand() & 255) - 128) / 128.0f;
    g_smart_h = ao_sound_play(g_snd[S_SMART1 + r], 0, 1.0f, powf(2.0f, semis / 12.0f) * tune_rate(AO_WPN_SMART), NULL);
}

static void trigger_down(void)
{
    float t = tune_rate(g_cur);
    switch (g_cur) {
    case AO_WPN_PULSE:
        ao_sound_play(g_snd[S_PULSE_START], 0, 1.0f, t, NULL);
        g_loop_h = ao_sound_play(g_snd[S_PULSE_LOOP], AO_SND_LOOP, 1.0f, t, NULL);
        break;
    case AO_WPN_FLAME:
        ao_sound_play(g_snd[S_FLAME_START], 0, 1.0f, t, NULL);
        g_loop_h = ao_sound_play(g_snd[S_FLAME_LOOP], AO_SND_LOOP, 1.0f, t, NULL);
        break;
    default:
        break;
    }
}

static void trigger_up(void)
{
    float t = tune_rate(g_cur);
    ao_sound_stop(g_loop_h);
    g_loop_h = 0;
    if (g_cur == AO_WPN_PULSE)
        ao_sound_play(g_snd[S_PULSE_END], 0, 1.0f, t, NULL);
    else if (g_cur == AO_WPN_FLAME)
        ao_sound_play(g_snd[S_FLAME_END], 0, 1.0f, t, NULL);
}

static const char *TUNE_KEY[AO_WPN_COUNT] = {"pulse", "smart", "flame"};

void ao_weapons_tune_load(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f)
        return;
    char k[32];
    int v;
    while (fscanf(f, "%31s %d", k, &v) == 2)
        for (int w = 0; w < AO_WPN_COUNT; w++)
            if (!strcmp(k, TUNE_KEY[w]) && v >= -12 && v <= 12)
                g_tune[w] = v;
    fclose(f);
    ao_log("afinação: pulse %+d, smart %+d, flame %+d semitons", g_tune[0], g_tune[1], g_tune[2]);
}

void ao_weapons_tune(int dir, const char *path)
{
    int v = g_tune[g_cur] + dir;
    if (v < -12 || v > 12)
        return;
    g_tune[g_cur] = v;
    FILE *f = fopen(path, "w");
    if (f) {
        for (int w = 0; w < AO_WPN_COUNT; w++)
            fprintf(f, "%s %d\n", TUNE_KEY[w], g_tune[w]);
        fclose(f);
    }
    ao_log("afinação: %s %+d semitons", DEF[g_cur].name, v);
    /* amostra do som na nova altura */
    if (!g_held) {
        float t = tune_rate(g_cur);
        AoSound *s = g_cur == AO_WPN_PULSE ? g_snd[S_PULSE_START] : g_cur == AO_WPN_SMART ? g_snd[S_SMART1] : g_snd[S_FLAME_START];
        ao_sound_play(s, 0, 1.0f, t, NULL);
    }
}

int ao_weapons_update(const AoLevel *lv, const float *eye, float yaw, float pitch, int trigger, float dt,
                      AoParticle *out, int max)
{
    const WeaponDef *w = &DEF[g_cur];
    if (g_cool > 0)
        g_cool -= dt;
    if (trigger && !g_held && g_cool <= 0) {
        g_held = 1;
        trigger_down();
        g_cool = 0;
    } else if (!trigger && g_held) {
        g_held = 0;
        trigger_up();
    }
    if (g_held && g_cur == AO_WPN_SMART)
        smart_sound_tick();
    /* AvP: a cada 1/8 s o laço do pulse rifle muda de altura em (rand&63)-32
     * (1536 unidades por oitava, ou seja ±1/4 de semitom) */
    static float pitch_timer;
    if (g_held && g_cur == AO_WPN_PULSE && g_loop_h) {
        pitch_timer -= dt;
        if (pitch_timer <= 0) {
            pitch_timer = 0.125f;
            ao_sound_set_rate(g_loop_h, powf(2.0f, ((rand() & 63) - 32) / 1536.0f) * tune_rate(AO_WPN_PULSE));
        }
    } else {
        pitch_timer = 0.125f;
    }
    if (g_held) {
        while (g_cool <= 0) {
            g_cool += w->interval;
            if (g_cur == AO_WPN_FLAME) {
                flame_burst(eye, yaw, pitch);
            } else {
                hitscan(lv, eye, yaw, pitch, w->spread, w->range, g_cur == AO_WPN_SMART);

                g_flash = 1.0f;
                g_kick = 1.0f;
            }
        }
    }

    /* simulação dos efeitos */
    for (int i = 0; i < g_nfx;) {
        Fx *f = &g_fx[i];
        f->life -= dt;
        int dead = f->life <= 0;
        if (!dead) {
            float np[3] = {f->p[0] + f->v[0] * dt, f->p[1] + f->v[1] * dt, f->p[2] + f->v[2] * dt};
            if (f->kind == 0) {
                f->v[2] -= 700.0f * dt;
                if (!ao_point_open(lv, np[0], np[1], np[2])) {
                    f->v[0] *= -0.3f; f->v[1] *= -0.3f; f->v[2] *= -0.3f;
                    np[0] = f->p[0]; np[1] = f->p[1]; np[2] = f->p[2];
                }
            } else if (f->kind == 1) {
                f->v[2] += 90.0f * dt;   /* chama sobe */
                float drag = 1.0f - 1.6f * dt;
                f->v[0] *= drag; f->v[1] *= drag;
                if (!ao_point_open(lv, np[0], np[1], np[2])) {
                    /* espalha na parede */
                    f->v[0] *= -0.15f; f->v[1] *= -0.15f; f->v[2] = fabsf(f->v[2]) * 0.3f + 40.0f;
                    np[0] = f->p[0]; np[1] = f->p[1]; np[2] = f->p[2];
                    f->grow *= 1.5f;
                }
                if (f->life < f->max_life * 0.25f && rand() % 6 == 0) {
                    Fx *s = spawn(2);
                    if (s) {
                        memcpy(s->p, f->p, sizeof(s->p));
                        s->v[2] = 60.0f;
                        s->max_life = s->life = 0.8f;
                        s->size = f->size * 0.8f;
                        s->grow = 10.0f;
                    }
                }
            }
            memcpy(f->p, np, sizeof(np));
            f->size += f->grow * dt;
            i++;
        }
        if (dead)
            g_fx[i] = g_fx[--g_nfx];
    }

    /* para o renderizador */
    int n = 0;
    for (int i = 0; i < g_nfx && n < max; i++) {
        Fx *f = &g_fx[i];
        float t = f->life / f->max_life;   /* 1 -> 0 */
        AoParticle *p = &out[n++];
        memcpy(p->pos, f->p, sizeof(p->pos));
        p->size = f->size;
        switch (f->kind) {
        case 0:
            p->r = 1.6f * t; p->g = 1.1f * t; p->b = 0.45f * t; p->soft = 0.2f;
            break;
        case 1: {
            /* branco-amarelo -> laranja -> vermelho escuro */
            float k = t * t;
            p->r = 1.3f * t + 0.15f; p->g = 0.95f * k + 0.08f * t; p->b = 0.35f * k * k;
            p->r *= 0.55f; p->g *= 0.55f; p->b *= 0.55f;
            p->soft = 1.0f;
            break;
        }
        case 2:
            p->r = p->g = p->b = 0.05f * t; p->soft = 1.0f;
            break;
        default:
            p->r = 1.4f; p->g = 1.2f; p->b = 0.7f; p->soft = 0.4f;
            break;
        }
    }
    /* clarão do cano */
    if (g_flash > 0 && n < max) {
        float m[3];
        muzzle(eye, yaw, pitch, m);
        AoParticle *p = &out[n++];
        memcpy(p->pos, m, sizeof(m));
        p->size = 1.8f + 1.2f * frand();
        p->r = 1.2f * g_flash; p->g = 0.85f * g_flash; p->b = 0.4f * g_flash;
        p->soft = 0.7f;
        ao_render_flash(0.10f * g_flash, 0.07f * g_flash, 0.03f * g_flash);
        g_flash -= dt * 22.0f;
    } else if (g_held && g_cur == AO_WPN_FLAME) {
        ao_render_flash(0.06f, 0.03f, 0.005f);
    } else {
        ao_render_flash(0, 0, 0);
    }
    if (g_kick > 0)
        g_kick -= dt * 12.0f;
    return n;
}
