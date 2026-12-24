#ifndef AO_LEVEL_H
#define AO_LEVEL_H

#include <stdint.h>
#include "data.h"

#define AO_GRID 128
#define AO_CELL 64            /* unidades do mundo por célula */
#define AO_SKY_H 32767        /* sentinela de céu aberto no GRID.DAT */
#define AO_SKY_Z 1600.0f      /* altura usada para paredes que sobem até o céu */
#define AO_MAX_TEX 256
#define AO_MAX_LIGHTS 1000

/* Campos de uma célula do GRID.DAT (38 bytes = 19 int16).
 * Cada célula tem até dois espaços de ar: sala [floor0, ceil0] e duto [floor1, ceil1];
 * o resto da coluna é sólido. Engenharia reversa do aliens.exe 2.21 (Raze, Kesmai). */
typedef struct {
    int16_t floor0;   /* f3  piso da sala */
    int16_t ceil0;    /* f4  teto da sala (32767 = céu) */
    int16_t floor1;   /* f5  piso do nível de cima (duto, telhado) */
    int16_t ceil1;    /* f14 teto do nível de cima (32767 = céu) */
    int16_t texoff;   /* f15 deslocamento vertical da textura de parede */
    int16_t f7;       /* f7  ainda em estudo (luz/água) */
    uint8_t wall0, flr0, ceil0t;   /* f0 f1 f2   texturas da sala */
    uint8_t wall1, flr1, ceil1t;   /* f11 f12 f13 texturas do nível de cima */
    uint8_t fshape, cshape;        /* f6 f10 formas de piso/teto (relevo) */
    uint8_t f8, f9, f16, f17, f18;
} AoCell;

typedef struct {
    char name[24];
    char frames[4][12];
    int nframes;
    int anim_ms;
    int colortable;
} AoTexDef;

typedef struct {
    int type;
    float x, y, z;
} AoLight;

typedef struct {
    float x, y, z;       /* y = altura (eixo de cima do OpenGL) */
    float u, v;
    uint8_t r, g, b, a;  /* luz pré-calculada */
} AoVertex;

typedef struct {
    AoVertex *v;
    int count, cap;
} AoBatch;

typedef struct {
    int num;
    AoPack pack;
    AoCell cells[AO_GRID][AO_GRID];   /* [y][x] */
    AoTexDef tex[AO_MAX_TEX];
    AoLight lights[AO_MAX_LIGHTS];
    int nlights;
    AoBatch batch[AO_MAX_TEX];        /* geometria agrupada por textura */
    float spawn[3];
    float spawn_yaw;   /* graus, convenção do WORLD.DAT (starta) */
} AoLevel;

int ao_level_load(AoLevel *lv, int num);
void ao_level_free(AoLevel *lv);

/* Espaços de ar de uma célula (até 2). Devolve quantos. */
int ao_cell_spaces(const AoLevel *lv, int x, int y, float lo[2], float hi[2]);

/* Altura do piso sob (x,y) para um corpo em z (pés); devolve -1e9 se sólido. */
float ao_floor_at(const AoLevel *lv, float x, float y, float z, float *ceil_out);

/* Ponto (x, y do mapa, z altura) está no ar? */
int ao_point_open(const AoLevel *lv, float x, float y, float z);

/* Raio pelo mapa: distância até a primeira parede/piso/teto (ou maxd). hit recebe o ponto. */
float ao_trace(const AoLevel *lv, const float *from, const float *dir, float maxd, float *hit);

#endif
