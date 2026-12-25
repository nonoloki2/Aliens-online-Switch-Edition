#ifndef AO_RENDER_H
#define AO_RENDER_H

#include <stdint.h>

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

/* Partícula aditiva virada para a câmera (faíscas, chamas, clarão do cano). */
typedef struct {
    float pos[3];   /* x, y do mapa, z altura */
    float size;     /* raio em unidades do mundo */
    float r, g, b;  /* cor já multiplicada pela intensidade */
    float soft;     /* 0 = disco duro, 1 = bem difuso */
} AoParticle;

int ao_render_init(int gles);
/* Lista de partículas do próximo quadro (copiada). */
void ao_render_particles(const AoParticle *p, int n);
/* Clarão de tela inteira (ex.: disparo) somado antes do halo: rgb 0..1. */
void ao_render_flash(float r, float g, float b);
void ao_render_load_level(const AoLevel *lv);
void ao_render_frame(const AoLevel *lv, const AoCamera *cam, const AoRenderCfg *cfg, int w, int h, unsigned time_ms);
/* Lê a tela atual (após ao_render_frame) e grava BMP de 24 bits. */
int ao_render_screenshot(const char *path, int w, int h);
void ao_render_cfg_default(AoRenderCfg *cfg, AoLook look);
/* Arma em primeira pessoa: imagem PCX (fundo = índice 0). Devolve id ou -1. */
int ao_render_overlay_load(const char *path);
/* Mesma coisa a partir de RGBA em memória (alfa 0 = transparente; o buffer é alterado). */
int ao_render_overlay_rgba(uint8_t *rgba, int w, int h);
void ao_render_overlay_size(int id, int *w, int *h);
/* Enfileira para o próximo quadro: x, y = canto inferior esquerdo numa tela virtual
 * de 640x480 (centrada na horizontal), escala, e cor multiplicada (luz do local). */
void ao_render_overlay(int id, float x, float y, float scale, float r, float g, float b);
/* Triângulos do cenário desenhados no último quadro (após o descarte). */
int ao_render_stat_tris(void);

#endif
