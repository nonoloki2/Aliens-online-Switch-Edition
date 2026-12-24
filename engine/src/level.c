#include "level.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MISC_TEX_TABLE 22896   /* tabela fixa de texturas no MISC.DAT (104 bytes por entrada) */
#define MISC_TEX_REC 104
#define LIGHT_RADIUS 420.0f
#define SUBDIV 16.0f           /* passo da malha para iluminação por vértice */

/* Luz global do WORLD.DAT [light]: escala de 0 a 32, como os 33 níveis das tabelas .COL */
static float g_amb_in = 0.25f, g_amb_out = 0.6f, g_gain = 1.0f;

static int16_t rd16(const uint8_t *p) { return (int16_t)(p[0] | (p[1] << 8)); }
static int32_t rd32s(const uint8_t *p) { return (int32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24)); }

static void copy_field(char *dst, size_t cap, const uint8_t *src, size_t n)
{
    size_t k = 0;
    for (size_t i = 0; i < n && k + 1 < cap; i++) {
        if (src[i] == ' ' || src[i] == 0)
            break;
        dst[k++] = (char)src[i];
    }
    dst[k] = 0;
}

static void parse_misc(AoLevel *lv, const uint8_t *m, size_t size)
{
    for (int i = 0; i < AO_MAX_TEX; i++) {
        size_t o = MISC_TEX_TABLE + (size_t)i * MISC_TEX_REC;
        if (o + MISC_TEX_REC > size)
            break;
        AoTexDef *t = &lv->tex[i];
        copy_field(t->name, sizeof(t->name), m + o, 20);
        for (int f = 0; f < 4; f++)
            copy_field(t->frames[f], sizeof(t->frames[f]), m + o + 20 + f * 10, 10);
        t->anim_ms = rd32s(m + o + 68);
        t->nframes = rd32s(m + o + 76);
        t->colortable = rd32s(m + o + 88);
        if (t->nframes < 1)
            t->nframes = t->frames[0][0] ? 1 : 0;
        if (t->nframes > 4)
            t->nframes = 4;
    }
}

static void parse_grid(AoLevel *lv, const uint8_t *g, size_t size)
{
    const size_t cells = AO_GRID * AO_GRID * 38;
    for (int y = 0; y < AO_GRID; y++)
        for (int x = 0; x < AO_GRID; x++) {
            const uint8_t *p = g + 4 + ((size_t)y * AO_GRID + x) * 38;
            AoCell *c = &lv->cells[y][x];
            c->wall0 = p[0];
            c->flr0 = p[2];
            c->ceil0t = p[4];
            c->floor0 = rd16(p + 6);
            c->ceil0 = rd16(p + 8);
            c->floor1 = rd16(p + 10);
            c->fshape = p[12];
            c->f7 = rd16(p + 14);
            c->f8 = p[16];
            c->f9 = p[18];
            c->cshape = p[20];
            c->wall1 = p[22];
            c->flr1 = p[24];
            c->ceil1t = p[26];
            c->ceil1 = rd16(p + 28);
            c->texoff = rd16(p + 30);
            c->f16 = p[32];
            c->f17 = p[34];
            c->f18 = p[36];
        }
    lv->nlights = 0;
    for (size_t o = 4 + cells; o + 16 <= size && lv->nlights < AO_MAX_LIGHTS; o += 16) {
        int type = rd32s(g + o);
        if (!type)
            continue;
        AoLight *l = &lv->lights[lv->nlights++];
        l->type = type;
        l->x = (float)rd32s(g + o + 4);
        l->y = (float)rd32s(g + o + 8);
        l->z = (float)rd32s(g + o + 12);
    }
}

int ao_cell_spaces(const AoLevel *lv, int x, int y, float lo[2], float hi[2])
{
    if (x < 0 || y < 0 || x >= AO_GRID || y >= AO_GRID)
        return 0;
    const AoCell *c = &lv->cells[y][x];
    int n = 0;
    float c0 = c->ceil0 == AO_SKY_H ? AO_SKY_Z : c->ceil0;
    float c1 = c->ceil1 == AO_SKY_H ? AO_SKY_Z : c->ceil1;
    if (c0 > c->floor0) {
        lo[n] = c->floor0;
        hi[n] = c0;
        n++;
    }
    if (c1 > c->floor1 && c->ceil0 != AO_SKY_H) {
        lo[n] = c->floor1;
        hi[n] = c1;
        n++;
    }
    return n;
}

float ao_floor_at(const AoLevel *lv, float x, float y, float z, float *ceil_out)
{
    float lo[2], hi[2];
    int n = ao_cell_spaces(lv, (int)floorf(x / AO_CELL), (int)floorf(y / AO_CELL), lo, hi);
    float best = -1e9f, bc = -1e9f;
    for (int i = 0; i < n; i++) {
        /* o corpo pertence ao espaço cujo piso está abaixo dos pés (com degrau) e cujo teto está acima */
        if (lo[i] <= z + 40.0f && hi[i] > z + 8.0f && lo[i] > best) {
            best = lo[i];
            bc = hi[i];
        }
    }
    if (ceil_out)
        *ceil_out = bc;
    return best;
}

/* ---------------- iluminação pré-calculada ---------------- */

typedef struct {
    float r, g, b;
} Rgb;

static Rgb light_color(int type)
{
    /* Os tipos de luz ainda não foram mapeados; cores neutras quentes/frias por paridade. */
    switch (type % 4) {
    case 0: return (Rgb){1.00f, 0.92f, 0.78f};
    case 1: return (Rgb){0.92f, 0.96f, 1.00f};
    case 2: return (Rgb){1.00f, 0.85f, 0.70f};
    default: return (Rgb){0.90f, 1.00f, 0.95f};
    }
}

static int point_open(const AoLevel *lv, float x, float y, float z)
{
    float lo[2], hi[2];
    int n = ao_cell_spaces(lv, (int)floorf(x / AO_CELL), (int)floorf(y / AO_CELL), lo, hi);
    for (int i = 0; i < n; i++)
        if (z >= lo[i] - 0.5f && z <= hi[i] + 0.5f)
            return 1;
    return 0;
}

int ao_point_open(const AoLevel *lv, float x, float y, float z) { return point_open(lv, x, y, z); }

float ao_trace(const AoLevel *lv, const float *from, const float *dir, float maxd, float *hit)
{
    /* passo de 4 unidades e refinamento binário no último trecho */
    float t = 0, step = 4.0f;
    while (t < maxd) {
        float nt = t + step;
        if (!point_open(lv, from[0] + dir[0] * nt, from[1] + dir[1] * nt, from[2] + dir[2] * nt)) {
            float a = t, b = nt;
            for (int i = 0; i < 6; i++) {
                float m = (a + b) * 0.5f;
                if (point_open(lv, from[0] + dir[0] * m, from[1] + dir[1] * m, from[2] + dir[2] * m))
                    a = m;
                else
                    b = m;
            }
            if (hit)
                for (int k = 0; k < 3; k++)
                    hit[k] = from[k] + dir[k] * a;
            return a;
        }
        t = nt;
    }
    if (hit)
        for (int k = 0; k < 3; k++)
            hit[k] = from[k] + dir[k] * maxd;
    return maxd;
}

/* Segmento de luz até o ponto passa só por ar? Amostragem ao longo do raio (passo 12). */
static int visible(const AoLevel *lv, const AoLight *l, float x, float y, float z)
{
    float dx = x - l->x, dy = y - l->y, dz = z - l->z;
    float d = sqrtf(dx * dx + dy * dy + dz * dz);
    int steps = (int)(d / 12.0f);
    for (int i = 1; i < steps; i++) {
        float t = (float)i / (float)steps;
        if (!point_open(lv, l->x + dx * t, l->y + dy * t, l->z + dz * t))
            return 0;
    }
    return 1;
}

typedef struct {
    short idx[64];
    int n;
} LightBin;

static LightBin *g_bins; /* 32x32 caixas de 4x4 células */

static void build_bins(const AoLevel *lv)
{
    g_bins = calloc(32 * 32, sizeof(LightBin));
    for (int i = 0; i < lv->nlights; i++) {
        const AoLight *l = &lv->lights[i];
        int bx0 = (int)((l->x - LIGHT_RADIUS) / 256.0f), bx1 = (int)((l->x + LIGHT_RADIUS) / 256.0f);
        int by0 = (int)((l->y - LIGHT_RADIUS) / 256.0f), by1 = (int)((l->y + LIGHT_RADIUS) / 256.0f);
        for (int by = by0; by <= by1; by++)
            for (int bx = bx0; bx <= bx1; bx++) {
                if (bx < 0 || by < 0 || bx >= 32 || by >= 32)
                    continue;
                LightBin *b = &g_bins[by * 32 + bx];
                if (b->n < 64)
                    b->idx[b->n++] = (short)i;
            }
    }
}

static int g_fullbright = -1;

static void shade(const AoLevel *lv, float x, float y, float z, float nx, float ny, float nz, float ambient, AoVertex *v)
{
    if (g_fullbright < 0) {
        const char *e = getenv("AO_FULLBRIGHT");
        g_fullbright = e && *e == '1';
    }
    if (g_fullbright) {
        /* depuração: luz plana com leve sombreamento por orientação */
        uint8_t k = (uint8_t)(nz > 0.5f ? 128 : (nz < -0.5f ? 90 : (nx != 0 ? 110 : 100)));
        v->r = v->g = v->b = k;
        v->a = 255;
        return;
    }
    Rgb acc = {ambient, ambient, ambient * 1.05f};
    int bx = (int)(x / 256.0f), by = (int)(y / 256.0f);
    if (bx >= 0 && by >= 0 && bx < 32 && by < 32) {
        const LightBin *b = &g_bins[by * 32 + bx];
        for (int k = 0; k < b->n; k++) {
            const AoLight *l = &lv->lights[b->idx[k]];
            float lx = l->x - x, ly = l->y - y, lz = l->z - z;
            float d = sqrtf(lx * lx + ly * ly + lz * lz);
            if (d >= LIGHT_RADIUS || d < 0.01f)
                continue;
            float ndl = (lx * nx + ly * ny + lz * nz) / d;
            if (ndl <= 0.0f)
                continue;
            /* recua o ponto 1 unidade na normal para não se autossombrear */
            if (!visible(lv, l, x + nx * 1.5f, y + ny * 1.5f, z + nz * 1.5f))
                continue;
            float f = 1.0f - d / LIGHT_RADIUS;
            f = f * f * (0.35f + 0.65f * ndl) * 1.25f * g_gain;
            Rgb c = light_color(l->type);
            acc.r += c.r * f;
            acc.g += c.g * f;
            acc.b += c.b * f;
        }
    }
    /* 255 = brilho 2.0: deixa margem para luz forte (o shader multiplica por 2) */
    float s = 127.5f;
    v->r = (uint8_t)fminf(acc.r * s, 255.0f);
    v->g = (uint8_t)fminf(acc.g * s, 255.0f);
    v->b = (uint8_t)fminf(acc.b * s, 255.0f);
    v->a = 255;
}

/* ---------------- geração de malha ---------------- */

static int g_texw[AO_MAX_TEX], g_texh[AO_MAX_TEX];

static void push(AoBatch *b, const AoVertex *v)
{
    if (b->count == b->cap) {
        b->cap = b->cap ? b->cap * 2 : 1024;
        b->v = realloc(b->v, (size_t)b->cap * sizeof(AoVertex));
    }
    b->v[b->count++] = *v;
}

/* Posição do mundo (x, y do mapa, z altura) -> vértice OpenGL (X, Y=altura, Z=y do mapa). */
static AoVertex mkv(float x, float y, float z, float u, float v)
{
    AoVertex r;
    r.x = x;
    r.y = z;
    r.z = y;
    r.u = u;
    r.v = v;
    r.r = r.g = r.b = r.a = 255;
    return r;
}

static float cell_ambient(const AoCell *c)
{
    int sky = c->ceil0 == AO_SKY_H || c->ceil1 == AO_SKY_H;
    return sky ? g_amb_out : g_amb_in;
}

/* Lê um inteiro de um INI do pacote ([secao] chave=valor, ';' comenta). */
static int ini_int(const AoLevel *lv, const char *file, const char *section, const char *key, int def)
{
    size_t sz;
    const uint8_t *d = ao_pack_find(&lv->pack, file, &sz);
    if (!d)
        return def;
    size_t sl = strlen(section), kl = strlen(key);
    int in = 0;
    size_t i = 0;
    while (i < sz) {
        size_t e = i;
        while (e < sz && d[e] != '\n' && d[e] != '\r')
            e++;
        size_t a = i;
        while (a < e && (d[a] == ' ' || d[a] == '\t'))
            a++;
        if (a < e && d[a] == '[')
            in = (e - a > sl + 1) && !strncmp((const char *)d + a + 1, section, sl) && d[a + 1 + sl] == ']';
        else if (in && e - a > kl && !strncmp((const char *)d + a, key, kl)) {
            size_t b = a + kl;
            while (b < e && d[b] == ' ')
                b++;
            if (b < e && d[b] == '=') {
                char tmp[32];
                size_t n = e - b - 1 < sizeof(tmp) - 1 ? e - b - 1 : sizeof(tmp) - 1;
                memcpy(tmp, d + b + 1, n);
                tmp[n] = 0;
                return atoi(tmp);
            }
        }
        i = e + 1;
    }
    return def;
}

static void read_world_light(const AoLevel *lv)
{
    int amb = ini_int(lv, "WORLD.DAT", "light", "ambient", 8);
    int out = ini_int(lv, "WORLD.DAT", "light", "outdoor", 20);
    int inten = ini_int(lv, "WORLD.DAT", "light", "intensity", 96);
    /* um pouco acima do original: a tela do Switch e a TV escurecem o que no CRT era visível */
    g_amb_in = 0.06f + amb / 32.0f;
    g_amb_out = 0.06f + out / 32.0f;
    g_gain = inten / 96.0f;
    ao_log("luz do mapa: ambiente %d, externa %d, intensidade %d", amb, out, inten);
}

/* Malha adaptativa: a face é amostrada numa grade de SUBDIV unidades (cada vértice
 * sombreado uma vez só), e um retângulo da grade vira um único quad quando a luz de
 * todos os pontos internos cabe na interpolação bilinear dos cantos (tolerância
 * LIGHT_TOL em 0..255). Só subdivide onde há sombra ou borda de luz. */
#define LIGHT_TOL 5

static int region_flat(const AoVertex *g, int stride, int i0, int j0, int i1, int j1)
{
    const AoVertex *c00 = &g[j0 * stride + i0], *c10 = &g[j0 * stride + i1];
    const AoVertex *c01 = &g[j1 * stride + i0], *c11 = &g[j1 * stride + i1];
    for (int j = j0; j <= j1; j++)
        for (int i = i0; i <= i1; i++) {
            float u = (float)(i - i0) / (i1 - i0), v = (float)(j - j0) / (j1 - j0);
            const AoVertex *p = &g[j * stride + i];
#define BIL(ch) ((1 - u) * (1 - v) * c00->ch + u * (1 - v) * c10->ch + (1 - u) * v * c01->ch + u * v * c11->ch)
            if (fabsf(p->r - BIL(r)) > LIGHT_TOL || fabsf(p->g - BIL(g)) > LIGHT_TOL || fabsf(p->b - BIL(b)) > LIGHT_TOL)
                return 0;
#undef BIL
        }
    return 1;
}

static void emit_region(AoBatch *b, const AoVertex *g, int stride, int i0, int j0, int i1, int j1, const int *order)
{
    if ((i1 - i0 > 1 || j1 - j0 > 1) && !region_flat(g, stride, i0, j0, i1, j1)) {
        if (i1 - i0 >= j1 - j0) {
            int im = (i0 + i1) / 2;
            emit_region(b, g, stride, i0, j0, im, j1, order);
            emit_region(b, g, stride, im, j0, i1, j1, order);
        } else {
            int jm = (j0 + j1) / 2;
            emit_region(b, g, stride, i0, j0, i1, jm, order);
            emit_region(b, g, stride, i0, jm, i1, j1, order);
        }
        return;
    }
    const AoVertex *q[4] = {&g[j0 * stride + i0], &g[j0 * stride + i1], &g[j1 * stride + i1], &g[j1 * stride + i0]};
    for (int k = 0; k < 6; k++)
        push(b, q[order[k]]);
}

static long g_tri_full;   /* triângulos que a grade cheia teria (estatística) */

/* Piso ou teto horizontal de uma célula. up=1 piso, 0 teto. */
static void emit_flat(AoLevel *lv, int cx, int cy, float h, int tex, int up, float ambient)
{
    if (tex <= 0 || tex >= AO_MAX_TEX)
        tex = 0;
    AoBatch *b = &lv->batch[tex];
    float tw = g_texw[tex] ? (float)g_texw[tex] : 128.0f, th = g_texh[tex] ? (float)g_texh[tex] : 128.0f;
    enum { N = (int)(AO_CELL / SUBDIV) };
    AoVertex g[(N + 1) * (N + 1)];
    float nz = up ? 1.0f : -1.0f;
    for (int j = 0; j <= N; j++)
        for (int i = 0; i <= N; i++) {
            float x = cx * AO_CELL + i * SUBDIV, y = cy * AO_CELL + j * SUBDIV;
            AoVertex *v = &g[j * (N + 1) + i];
            *v = mkv(x, y, h, x * 2 / tw, y * 2 / th);
            shade(lv, v->x, v->z, h, 0, 0, nz, ambient, v);
        }
    /* Em OpenGL (X, Y=altura, Z=y do mapa), (x0,y0)->(x1,y0)->(x1,y1) gira em sentido
     * horário visto de cima; a face da frente (CCW) aponta para baixo. */
    static const int o[6] = {0, 1, 2, 0, 2, 3};
    static const int ou[6] = {0, 2, 1, 0, 3, 2};
    emit_region(b, g, N + 1, 0, 0, N, N, up ? ou : o);
    g_tri_full += N * N * 2;
}

/* Parede vertical na borda entre a célula A e a vizinha, olhando para dentro de A. */
static void emit_wall(AoLevel *lv, float ax, float ay, float bx, float by, float z0, float z1,
                      int tex, float texoff, float nx, float ny, float ambient)
{
    if (tex <= 0 || tex >= AO_MAX_TEX)
        tex = 0;
    AoBatch *b = &lv->batch[tex];
    float tw = g_texw[tex] ? (float)g_texw[tex] : 128.0f, th = g_texh[tex] ? (float)g_texh[tex] : 128.0f;
    float len = sqrtf((bx - ax) * (bx - ax) + (by - ay) * (by - ay));
    /* coordenada horizontal contínua no mundo para a textura não emendar entre células */
    float s0 = (nx != 0.0f) ? ay : ax;
    float sdir = (nx != 0.0f) ? ((by > ay) ? 1.0f : -1.0f) : ((bx > ax) ? 1.0f : -1.0f);
    int nh = (int)(len / SUBDIV);
    if (nh < 1)
        nh = 1;
    int nv = (int)ceilf((z1 - z0) / SUBDIV);
    if (nv < 1)
        nv = 1;
    if (nv > 96)
        nv = 96;
    int stride = nh + 1;
    AoVertex *g = malloc(sizeof(AoVertex) * (size_t)stride * (nv + 1));
    for (int j = 0; j <= nv; j++) {
        float z = z0 + (z1 - z0) * j / nv;
        for (int i = 0; i <= nh; i++) {
            float t = (float)i / nh;
            float x = ax + (bx - ax) * t, y = ay + (by - ay) * t;
            AoVertex *v = &g[j * stride + i];
            *v = mkv(x, y, z, (s0 + sdir * len * t) * 2 / tw, (texoff - z) * 2 / th);
            shade(lv, x, y, z, nx, ny, 0, ambient, v);
        }
    }
    /* orientação: a frente deve apontar para (nx, ny).
     * normal OpenGL de (q0,q1,q2) = e x up, com e=(ex,0,ey) e up=(0,1,0) -> (-ey, 0, ex) */
    float ex = bx - ax, ey = by - ay;
    int front = -ey * nx + ex * ny > 0;
    static const int o[6] = {0, 1, 2, 0, 2, 3};
    static const int r[6] = {0, 2, 1, 0, 3, 2};
    emit_region(b, g, stride, 0, 0, nh, nv, front ? o : r);
    g_tri_full += (long)nh * nv * 2;
    free(g);
}
static int wall_tex_for(const AoCell *n, const AoCell *a, float z)
{
    int t;
    if (z >= n->floor1 && n->ceil1 != AO_SKY_H && n->ceil1 <= n->floor1 && n->wall1)
        t = n->wall1;
    else if (z >= n->ceil0 && n->ceil0 != AO_SKY_H && n->wall1)
        t = n->wall1;
    else
        t = n->wall0;
    if (!t)
        t = n->wall0 ? n->wall0 : (n->wall1 ? n->wall1 : a->wall0);
    return t;
}

static void build_mesh(AoLevel *lv)
{
    static const int DX[4] = {1, -1, 0, 0}, DY[4] = {0, 0, 1, -1};
    for (int cy = 0; cy < AO_GRID; cy++)
        for (int cx = 0; cx < AO_GRID; cx++) {
            float lo[2], hi[2];
            int n = ao_cell_spaces(lv, cx, cy, lo, hi);
            if (!n)
                continue;
            const AoCell *c = &lv->cells[cy][cx];
            float amb = cell_ambient(c);
            for (int s = 0; s < n; s++) {
                int upper = (s == 1) || (n == 1 && lo[0] == c->floor1 && c->ceil0 <= c->floor0);
                emit_flat(lv, cx, cy, lo[s], upper ? c->flr1 : c->flr0, 1, amb);
                if (hi[s] < AO_SKY_Z - 1)
                    emit_flat(lv, cx, cy, hi[s], upper ? c->ceil1t : c->ceil0t, 0, amb);
            }
            for (int d = 0; d < 4; d++) {
                int nxc = cx + DX[d], nyc = cy + DY[d];
                float nlo[2], nhi[2];
                int nn = ao_cell_spaces(lv, nxc, nyc, nlo, nhi);
                const AoCell *nc = (nxc >= 0 && nyc >= 0 && nxc < AO_GRID && nyc < AO_GRID) ? &lv->cells[nyc][nxc] : c;
                /* aresta compartilhada */
                float ax, ay, bx, by;
                if (DX[d] == 1) { ax = bx = (cx + 1) * AO_CELL; ay = cy * AO_CELL; by = ay + AO_CELL; }
                else if (DX[d] == -1) { ax = bx = cx * AO_CELL; ay = cy * AO_CELL; by = ay + AO_CELL; }
                else if (DY[d] == 1) { ay = by = (cy + 1) * AO_CELL; ax = cx * AO_CELL; bx = ax + AO_CELL; }
                else { ay = by = cy * AO_CELL; ax = cx * AO_CELL; bx = ax + AO_CELL; }
                float wnx = (float)-DX[d], wny = (float)-DY[d];
                for (int s = 0; s < n; s++) {
                    /* intervalo de A menos a união dos intervalos de ar do vizinho */
                    float segs[8][2];
                    int ns = 1;
                    segs[0][0] = lo[s];
                    segs[0][1] = hi[s];
                    for (int k = 0; k < nn; k++) {
                        float out[8][2];
                        int no = 0;
                        for (int q = 0; q < ns; q++) {
                            float a0 = segs[q][0], a1 = segs[q][1];
                            if (nhi[k] <= a0 || nlo[k] >= a1) {
                                out[no][0] = a0; out[no][1] = a1; no++;
                                continue;
                            }
                            if (nlo[k] > a0) { out[no][0] = a0; out[no][1] = nlo[k]; no++; }
                            if (nhi[k] < a1) { out[no][0] = nhi[k]; out[no][1] = a1; no++; }
                        }
                        memcpy(segs, out, sizeof(out));
                        ns = no;
                    }
                    for (int q = 0; q < ns; q++) {
                        if (segs[q][1] - segs[q][0] < 0.5f)
                            continue;
                        float zm = 0.5f * (segs[q][0] + segs[q][1]);
                        int t = wall_tex_for(nc, c, zm);
                        emit_wall(lv, ax, ay, bx, by, segs[q][0], segs[q][1], t, (float)nc->texoff, wnx, wny, amb);
                    }
                }
            }
        }
}

static void read_texture_sizes(AoLevel *lv)
{
    for (int i = 0; i < AO_MAX_TEX; i++) {
        g_texw[i] = g_texh[i] = 0;
        if (!lv->tex[i].frames[0][0])
            continue;
        char path[64];
        snprintf(path, sizeof(path), "TEXTURES/%s.PCX", lv->tex[i].frames[0]);
        size_t sz;
        const uint8_t *d = ao_pack_find(&lv->pack, path, &sz);
        if (d && sz > 12) {
            g_texw[i] = (d[8] | (d[9] << 8)) - (d[4] | (d[5] << 8)) + 1;
            g_texh[i] = (d[10] | (d[11] << 8)) - (d[6] | (d[7] << 8)) + 1;
        }
    }
}

/* Ponto de descida dos fuzileiros: WORLD.DAT [droppoint00] startx/starty (células) e starta (graus). */
static int spawn_from_world(AoLevel *lv)
{
    size_t sz;
    const uint8_t *w = ao_pack_find(&lv->pack, "WORLD.DAT", &sz);
    if (!w)
        return 0;
    char *txt = malloc(sz + 1);
    memcpy(txt, w, sz);
    txt[sz] = 0;
    int in_dp = 0, xm = -1, ym = -1, ang = 0;
    char *save = NULL;
    for (char *line = strtok_r(txt, "\r\n", &save); line; line = strtok_r(NULL, "\r\n", &save)) {
        char *sc = strchr(line, ';');
        if (sc)
            *sc = 0;
        while (*line == ' ' || *line == '\t')
            line++;
        if (*line == '[') {
            if (in_dp && xm >= 0 && ym >= 0)
                break;
            in_dp = !strncmp(line, "[droppoint", 10) && line[10] >= '0' && line[10] <= '9';
            continue;
        }
        if (!in_dp)
            continue;
        if (!strncmp(line, "startx=", 7)) xm = atoi(line + 7);
        else if (!strncmp(line, "starty=", 7)) ym = atoi(line + 7);
        else if (!strncmp(line, "starta=", 7)) ang = atoi(line + 7);
    }
    free(txt);
    if (xm < 0 || ym < 0 || xm >= AO_GRID || ym >= AO_GRID)
        return 0;
    /* starta: 0 = norte (-y), sentido horário; no motor yaw 0 = +x */
    lv->spawn_yaw = (float)ang - 90.0f;
    float x = (xm + 0.5f) * AO_CELL, y = (ym + 0.5f) * AO_CELL;
    float lo[2], hi[2];
    int n = ao_cell_spaces(lv, xm, ym, lo, hi);
    if (!n)
        return 0;
    lv->spawn[0] = x;
    lv->spawn[1] = y;
    lv->spawn[2] = lo[0];
    ao_log("spawn do WORLD.DAT: célula %d,%d", xm, ym);
    return 1;
}

static void pick_spawn(AoLevel *lv)
{
    if (spawn_from_world(lv))
        return;
    /* reserva: primeira luz em espaço aberto com pé-direito para um fuzileiro */
    for (int i = 0; i < lv->nlights; i++) {
        float c;
        float f = ao_floor_at(lv, lv->lights[i].x, lv->lights[i].y, lv->lights[i].z - 40.0f, &c);
        if (f > -1e8f && c - f >= 80.0f) {
            lv->spawn[0] = lv->lights[i].x;
            lv->spawn[1] = lv->lights[i].y;
            lv->spawn[2] = f;
            return;
        }
    }
    lv->spawn[0] = lv->spawn[1] = 64 * 64;
    lv->spawn[2] = 0;
}

int ao_level_load(AoLevel *lv, int num)
{
    memset(lv, 0, sizeof(*lv));
    lv->num = num;
    char path[600];
    snprintf(path, sizeof(path), "%s/GRIDS/GRID%02d.PCK", g_datadir, num);
    if (ao_pack_open(&lv->pack, path) != 0)
        return -1;
    size_t gs, ms;
    const uint8_t *g = ao_pack_find(&lv->pack, "GRID.DAT", &gs);
    const uint8_t *m = ao_pack_find(&lv->pack, "MISC.DAT", &ms);
    if (!g || gs < 4 + AO_GRID * AO_GRID * 38 || !m) {
        ao_log("level: GRID.DAT/MISC.DAT ausente em %s", path);
        return -1;
    }
    parse_grid(lv, g, gs);
    parse_misc(lv, m, ms);
    read_texture_sizes(lv);
    read_world_light(lv);
    build_bins(lv);
    g_tri_full = 0;
    build_mesh(lv);
    free(g_bins);
    g_bins = NULL;
    pick_spawn(lv);
    long tris = 0;
    for (int i = 0; i < AO_MAX_TEX; i++)
        tris += lv->batch[i].count / 3;
    ao_log("level %02d: %d luzes, %ld triângulos (grade cheia teria %ld)", num, lv->nlights, tris, g_tri_full);
    return 0;
}

void ao_level_free(AoLevel *lv)
{
    for (int i = 0; i < AO_MAX_TEX; i++)
        free(lv->batch[i].v);
    ao_pack_close(&lv->pack);
}
