#include "weapon.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "at.h"
#include "audio.h"
#include "data.h"

/* ---- sons (padrão do AvP: início + laço enquanto segura + fim ao soltar) ---- */
enum {
    S_PULSE_START, S_PULSE_LOOP, S_PULSE_END, S_PULSE_EMPTY,
    S_SMART1, S_SMART2, S_SMART3,
    S_FLAME_START, S_FLAME_LOOP, S_FLAME_END,
    S_ALIEN_DEATH,
    S_SG_FIRE, S_SG_PUMP,
    S_COUNT
};
static const char *SND_FILE[S_COUNT] = {
    "avp_sounds/pulse_start.wav", "avp_sounds/pulse_loop.wav", "avp_sounds/pulse_end.wav", "avp_sounds/pulse_empty.wav",
    "avp_sounds/smart1.wav", "avp_sounds/smart2.wav", "avp_sounds/smart3.wav",
    "avp_sounds/flame_start.wav", "avp_sounds/flame_loop.wav", "avp_sounds/flame_end.wav",
    "avp_sounds/alien_death.wav",
    "alien_trilogy/shotgun_fire.wav", "alien_trilogy/shotgun_pump.wav",
};
static AoSound *g_snd[S_COUNT];

typedef struct {
    const char *name;
    float interval;   /* segundos entre disparos (lança-chamas: entre jatos de partículas) */
    float spread;     /* radianos */
    float range;
    float mag;        /* munição por pente/tanque (0 = sem pente) */
    float use;        /* gasto por segundo segurando (lança-chamas); 0 = 1 por disparo */
    float reload;     /* segundos de recarga */
    float swap;       /* segundos para sacar */
} WeaponDef;

/* Arma na tela com as imagens do próprio jogo (<dados>/OVERLAYS): quadro 0 parada,
 * 1 disparando, e os demais a animação de sacar (do mais baixo/perto ao mais alto). */
#define OV_MAX 8
static const char *OV_FILE[AO_WPN_COUNT][OV_MAX] = {
    {"Rifle1.pcx", "Rifle 2.pcx", "RIFLE6.PCX", "RIFLE5.PCX", "RIFLE4.PCX", "RIFLE3.PCX"},
    {"SMART1.PCX", "SMART2.PCX", "SMART7.PCX", "SMART6.PCX", "SMART5.PCX", "SMART4.PCX", "SMART3.PCX"},
    {"LAUNCH1.PCX", "LAUNCH2.PCX", "LAUNCH7.PCX", "LAUNCH6.PCX", "LAUNCH5.PCX", "LAUNCH4.PCX", "LAUNCH3.PCX"},
    {NULL},   /* shotgun: só a do Alien Trilogy (a do Aliens Online foi substituída) */
};
static int g_ov[AO_WPN_COUNT][OV_MAX], g_nov[AO_WPN_COUNT];
static float g_raise;   /* 1 -> 0 durante a animação de sacar */

/* Shotgun do Alien Trilogy (SHOTGUN.B16): seção 0 = parada, seção 1 = 5 quadros
 * (2 de clarão, 3 do pump). Passo 0 = parada; 1..7 = disparo com os quadros
 * 0,1,2,3,4,3,2 da seção 1. Deslocamentos do canto superior esquerdo em relação
 * ao ponto de apoio (centro, embaixo), em pixels da tela original de 320x200. */
#define SG_STEPS 8
/* duração de cada passo do disparo, como no original: a arma anda uma vez a cada
 * 2 interrupções do relógio de 1193182/17109 Hz (34,87 Hz) e cada quadro dura 2 */
#define SG_TICK (2.0f * 2.0f * 17109.0f / 1193182.0f)
#define SG_PUMP_STEP 4      /* o som do pump entra neste passo */
static const int SG_IDLE_DIM[1][2] = {{84, 80}};
static const int SG_FIRE_DIM[5][2] = {{72, 104}, {76, 92}, {72, 84}, {64, 84}, {76, 92}};
static const signed char SG_IMG[SG_STEPS] = {0, 1, 2, 3, 4, 5, 4, 3};   /* 0 parada, 1..5 seção 1 */
static const signed char SG_OFF[SG_STEPS][2] = {
    {-37, -76}, {-26, -100}, {-29, -90}, {-24, -81}, {-21, -82}, {-37, -87}, {-21, -82}, {-24, -81}};
static int g_sg_img[6], g_sg_ok;
static float g_sg_t = -1.0f;   /* tempo desde o disparo; < 0 = parada */

/* Cadência, pente, recarga e troca: TemplateWeapon/TemplateAmmo do AvP do usuário
 * (equipmnt.c, build do Switch: smart gun 800 e tanque 1200 a pedido dele).
 * Os tempos do AvP são taxas 16.16: 65536 = 1 s, 65536*8 = 1/8 s. A shotgun segue
 * o Alien Trilogy, que não tem pente nem recarga. */
static const WeaponDef DEF[AO_WPN_COUNT] = {
    {"Pulse rifle M41A", 60.0f / 1000.0f, 0.020f, 4000.0f, 99, 0, 1.0f, 1.0f / 8.0f},
    {"Smart gun M56", 1.0f / 50.0f, 0.012f, 4000.0f, 800, 0, 1.0f, 1.0f / 4.0f},
    {"Lança-chamas M240", 1.0f / 60.0f, 0.0f, 12.0f * 52.0f / 1.6f, 1200, 15.0f, 1.0f, 1.0f},
    {"Shotgun", SG_TICK * (SG_STEPS - 1), 0.0f, 4000.0f, 0, 0, 0, 0.35f},
};
static float g_ammo[AO_WPN_COUNT] = {99, 800, 1200, 0};
static float g_reload;   /* > 0 = recarregando */
/* Valores do Alien Trilogy (levantados do executável pelo AlienTrilogyResurrection):
 * o projétil se parte em 8 fragmentos no impacto; dano 160 na primeira metade do
 * voo e 80 na segunda; atravessa e acerta todas as criaturas no caminho, com caixa
 * de acerto dobrada. O dano entra quando houver aliens. */
#define SG_FRAGMENTS 8
#define SG_DAMAGE_FRESH 160
#define SG_DAMAGE_DECAYED 80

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
        snprintf(path, sizeof(path), "%s/%s", g_datadir, SND_FILE[i]);
        if (i <= S_PULSE_EMPTY)   /* pulse rifle: exatamente como o OpenAL do AvP toca */
            g_snd[i] = ao_sound_load_avp(path, i == S_PULSE_LOOP);
        else
            g_snd[i] = i == S_FLAME_LOOP ? ao_sound_load_loop(path) : ao_sound_load(path);
        if (g_snd[i])
            ok++;
        else
            ao_log("arma: som %s ausente (rode tools/%s)", path,
                   i >= S_SG_FIRE ? "alien_trilogy.py" : "avp_sounds.py");
    }
    ao_log("armas: %d de %d sons carregados", ok, S_COUNT);
}

void ao_weapons_init_view(void)
{
    char path[640];
    for (int w = 0; w < AO_WPN_COUNT; w++) {
        g_nov[w] = 0;
        for (int i = 0; i < OV_MAX && OV_FILE[w][i]; i++) {
            snprintf(path, sizeof(path), "%s/OVERLAYS/%s", g_datadir, OV_FILE[w][i]);
            int id = ao_render_overlay_load(path);
            if (id < 0)
                break;
            g_ov[w][g_nov[w]++] = id;
        }
    }
    /* shotgun do Alien Trilogy, se o usuário extraiu */
    AoAtImage im[6];
    snprintf(path, sizeof(path), "%s/alien_trilogy/SHOTGUN.B16", g_datadir);
    int n0 = ao_at_b16_load(path, 0, SG_IDLE_DIM, 1, im, 1);
    int n1 = n0 == 1 ? ao_at_b16_load(path, 1, SG_FIRE_DIM, 5, im + 1, 5) : -1;
    g_sg_ok = n0 == 1 && n1 == 5;
    for (int i = 0; i < (n0 > 0 ? n0 : 0) + (n1 > 0 ? n1 : 0); i++) {
        if (g_sg_ok)
            g_sg_img[i] = ao_render_overlay_rgba(im[i].rgba, im[i].w, im[i].h);
        ao_at_image_free(&im[i]);
    }
    for (int i = 0; g_sg_ok && i < 6; i++)
        if (g_sg_img[i] < 0)
            g_sg_ok = 0;
    if (!g_sg_ok)
        ao_log("ERRO arma na tela: shotgun do Alien Trilogy não encontrada em %s", path);
    ao_log("arma na tela: %d/%d/%d quadros, shotgun %s", g_nov[0], g_nov[1], g_nov[2],
           g_sg_ok ? "ok" : "AUSENTE");
    g_raise = 1.0f;
}

static void draw_shotgun_at(float moving, float t)
{
    int step = g_sg_t < 0 ? 0 : 1 + (int)(g_sg_t / SG_TICK);
    if (step >= SG_STEPS)
        step = 0;
    int id = g_sg_img[(int)SG_IMG[step]], iw, ih;
    ao_render_overlay_size(id, &iw, &ih);
    const float s = 2.6f;
    /* ponto de apoio: centro embaixo da tela virtual 640x480 (origem embaixo) */
    float ax = 320.0f + sinf(t * 6.0f) * 6.0f * moving;
    float ay = -fabsf(cosf(t * 6.0f)) * 5.0f * moving - g_raise * 90.0f * s;
    float kick = g_kick > 0 ? g_kick * 6.0f : 0.0f;
    float x = ax + SG_OFF[step][0] * s;
    float y = ay - (SG_OFF[step][1] + ih) * s - kick;
    ao_render_overlay(id, x, y, s, 1.0f, 1.0f, 1.0f);
}

/* Desenha a arma atual. moving = 0..1 (balanço ao andar), t = tempo em segundos. */
void ao_weapons_draw(float moving, float t)
{
    if (g_cur == AO_WPN_SHOTGUN) {
        if (g_sg_ok)
            draw_shotgun_at(moving, t);
        return;
    }
    int w = g_cur, n = g_nov[w];
    if (n < 1)
        return;
    int frame = 0;
    if (g_raise > 0 && n > 2) {
        int k = (int)((1.0f - g_raise) * (n - 2));
        frame = 2 + (k < n - 2 ? k : n - 3);
    } else if (g_flash > 0.35f && n > 1 && w != AO_WPN_FLAME) {
        frame = 1;
    } else if (g_held && w == AO_WPN_FLAME && n > 1) {
        frame = ((int)(t * 20.0f) & 1);   /* chama tremulando */
    }
    int id = g_ov[w][frame], iw, ih, w0, h0;
    ao_render_overlay_size(id, &iw, &ih);
    ao_render_overlay_size(g_ov[w][0], &w0, &h0);
    const float s = 1.7f;
    /* canto direito da arma parada fixo; o cano aponta para o centro da tela */
    float right = 330.0f + w0 * s;
    float bx = sinf(t * 6.0f) * 6.0f * moving, by = -fabsf(cosf(t * 6.0f)) * 5.0f * moving;
    float kick = g_kick > 0 ? g_kick * 4.0f : 0.0f;
    ao_render_overlay(id, right - iw * s + bx + kick, by - kick, s, 1.0f, 1.0f, 1.0f);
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
    g_sg_t = -1.0f;
    g_cool = DEF[id].swap;   /* tempo de sacar do AvP */
    g_raise = 1.0f;
    g_reload = 0;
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

/* nsparks < 0 = quantidade padrão; tracer = desenhar o traço do projétil */
static void hitscan_ex(const AoLevel *lv, const float *eye, float yaw, float pitch, float spread, float range, int smart,
                       int tracer, int nsparks)
{
    float d[3], hit[3], m[3];
    dir_from(yaw, pitch, spread, d);
    float t = ao_trace(lv, eye, d, range, hit);
    muzzle(eye, yaw, pitch, m);
    /* traçante */
    Fx *tr = tracer ? spawn(3) : NULL;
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
    int n = nsparks >= 0 ? nsparks : 5 + rand() % 4;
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

static void hitscan(const AoLevel *lv, const float *eye, float yaw, float pitch, float spread, float range, int smart)
{
    hitscan_ex(lv, eye, yaw, pitch, spread, range, smart, 1, -1);
}

/* Lança-chamas igual ao do AvP do usuário (bh_weap.c, build do Switch, e5932f9):
 * uma chama a cada 1/120 s, para a frente a ((rand&511)+1100)*16 mm/s
 * (17,6 a 25,8 m/s), para os lados ±512 mm/s, vida de 0,5 s: o jato chega a ~12 m. */
#define UNITS_PER_M (EYE_UNITS / 1.6f)
#define EYE_UNITS 52.0f
static void flame_burst(const float *eye, float yaw, float pitch)
{
    float m[3];
    muzzle(eye, yaw, pitch, m);
    float f3[3] = {cosf(yaw) * cosf(pitch), sinf(yaw) * cosf(pitch), sinf(pitch)};
    float r3[3] = {-sinf(yaw), cosf(yaw), 0.0f};
    float u3[3] = {-cosf(yaw) * sinf(pitch), -sinf(yaw) * sinf(pitch), cosf(pitch)};
    for (int i = 0; i < 2; i++) {   /* 2 a cada 1/60 s = 120 por segundo */
        Fx *f = spawn(1);
        if (!f)
            return;
        float fwd = (float)(((rand() & 511) + 1100) * 16) / 1000.0f * UNITS_PER_M;
        float side = (float)((rand() & 1023) - 512) / 1000.0f * UNITS_PER_M;
        float up = (float)((rand() & 1023) - 512) / 1000.0f * UNITS_PER_M;
        memcpy(f->p, m, sizeof(m));
        for (int k = 0; k < 3; k++)
            f->v[k] = f3[k] * fwd + r3[k] * side + u3[k] * up;
        f->max_life = f->life = 0.5f;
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
    g_smart_h = ao_sound_play(g_snd[S_SMART1 + r], 0, 1.0f, powf(2.0f, semis / 12.0f), NULL);
}

static void trigger_down(void)
{
    switch (g_cur) {
    case AO_WPN_PULSE:
        ao_sound_play(g_snd[S_PULSE_START], 0, 1.0f, 1.0f, NULL);
        g_loop_h = ao_sound_play(g_snd[S_PULSE_LOOP], AO_SND_LOOP, 1.0f, 1.0f, NULL);
        break;
    case AO_WPN_FLAME:
        ao_sound_play(g_snd[S_FLAME_START], 0, 1.0f, 1.0f, NULL);
        g_loop_h = ao_sound_play(g_snd[S_FLAME_LOOP], AO_SND_LOOP, 1.0f, 1.0f, NULL);
        break;
    default:
        break;
    }
}

static void trigger_up(void)
{
    ao_sound_stop(g_loop_h);
    g_loop_h = 0;
    if (g_cur == AO_WPN_PULSE)
        ao_sound_play(g_snd[S_PULSE_END], 0, 1.0f, 1.0f, NULL);
    else if (g_cur == AO_WPN_FLAME)
        ao_sound_play(g_snd[S_FLAME_END], 0, 1.0f, 1.0f, NULL);
}

int ao_weapons_update(const AoLevel *lv, const float *eye, float yaw, float pitch, int trigger, float dt,
                      AoParticle *out, int max)
{
    const WeaponDef *w = &DEF[g_cur];
    if (g_cool > 0)
        g_cool -= dt;
    if (g_raise > 0)
        g_raise -= dt / w->swap;
    /* recarga: no AvP o fuzileiro recarrega sozinho quando o pente acaba */
    if (g_reload > 0) {
        g_reload -= dt;
        if (g_reload <= 0) {
            g_reload = 0;
            g_ammo[g_cur] = w->mag;
        }
        trigger = 0;
    }
    const int pressed = trigger && !g_held && g_cool <= 0;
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
            ao_sound_set_rate(g_loop_h, powf(2.0f, ((rand() & 63) - 32) / 1536.0f));
        }
    } else {
        pitch_timer = 0.125f;
    }
    /* shotgun como no Alien Trilogy: dispara ao APERTAR (segurar não repete) e só
     * parada, então a própria animação dita a cadência; um projétil por tiro, sem
     * traço desenhado, que se parte em 8 fragmentos onde bate */
    if (g_sg_t >= 0) {
        float prev = g_sg_t;
        g_sg_t += dt;
        float pump = (SG_PUMP_STEP - 1) * SG_TICK;
        if (prev < pump && g_sg_t >= pump)
            ao_sound_play(g_snd[S_SG_PUMP], 0, 1.0f, 1.0f, NULL);
        if (g_sg_t >= (SG_STEPS - 1) * SG_TICK)
            g_sg_t = -1.0f;
    }
    if (g_cur == AO_WPN_SHOTGUN) {
        if (pressed && g_sg_t < 0) {
            hitscan_ex(lv, eye, yaw, pitch, 0.0f, w->range, 0, 0, SG_FRAGMENTS);
            ao_sound_play(g_snd[S_SG_FIRE], 0, 1.0f, 1.0f, NULL);
            g_sg_t = 0.0f;
            g_flash = 1.0f;
            g_kick = 1.0f;
        }
    } else if (g_held) {
        while (g_cool <= 0) {
            g_cool += w->interval;
            float cost = w->use > 0 ? w->use * w->interval : 1.0f;
            if (g_ammo[g_cur] < cost) {
                /* pente vazio: solta o gatilho e recarrega */
                g_held = 0;
                trigger_up();
                if (g_cur == AO_WPN_PULSE)
                    ao_sound_play(g_snd[S_PULSE_EMPTY], 0, 1.0f, 1.0f, NULL);
                g_reload = w->reload;
                g_cool = 0;
                break;
            }
            g_ammo[g_cur] -= cost;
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
                /* sem arrasto: a chama do AvP segue reta até acabar a vida */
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
