#ifndef AO_RENDER_H
#define AO_RENDER_H

#include "level.h"

typedef enum { AO_LOOK_VOODOO = 0, AO_LOOK_MODERN = 1 } AoLook;

typedef struct {
    float pos[3];   /* olho: x, y do mapa, z altura */
    float yaw, pitch;
    float fov;      /* graus, vertical */
} AoCamera;

typedef struct {
    AoLook look;
    float supersample;   /* 2.0 no Voodoo (como no AvP aprovado), 1.0 no moderno */
    float bloom;         /* intensidade do halo */
    float bloom_thresh;
    float fog_start, fog_end, fog_max;
} AoRenderCfg;

int ao_render_init(int gles);
void ao_render_load_level(const AoLevel *lv);
void ao_render_frame(const AoLevel *lv, const AoCamera *cam, const AoRenderCfg *cfg, int w, int h, unsigned time_ms);
/* Lê a tela atual (após ao_render_frame) e grava BMP de 24 bits. */
int ao_render_screenshot(const char *path, int w, int h);
void ao_render_cfg_default(AoRenderCfg *cfg, AoLook look);

#endif
