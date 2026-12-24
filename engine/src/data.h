#ifndef AO_DATA_H
#define AO_DATA_H

#include <stddef.h>
#include <stdint.h>

/* Registro de mensagens: vai para stdout e para o arquivo de log da plataforma. */
void ao_log(const char *fmt, ...);
void ao_log_open(const char *path);

/* Pasta com os arquivos originais do jogo (ex.: "ALIENS 221"). */
extern char g_datadir[512];

/* Lê um arquivo inteiro; devolve NULL se não existir. O chamador libera com free(). */
uint8_t *ao_read_file(const char *path, size_t *size);

/* Pacote MPAK (GRIDS/GRIDnn.PCK). */
typedef struct {
    char name[64];
    uint32_t off, size;
} AoPackEntry;

typedef struct {
    uint8_t *data;
    size_t size;
    int count;
    AoPackEntry *entries;
} AoPack;

int ao_pack_open(AoPack *p, const char *path);
void ao_pack_close(AoPack *p);
/* Procura por nome sem diferenciar maiúsculas; aceita "/" ou "\\". */
const uint8_t *ao_pack_find(const AoPack *p, const char *name, size_t *size);

/* Imagem PCX de 8 bits com paleta de 256 cores. */
typedef struct {
    int w, h;
    uint8_t *pixels;     /* w*h índices */
    uint8_t pal[768];
} AoPcx;

int ao_pcx_decode(AoPcx *img, const uint8_t *data, size_t size);
void ao_pcx_free(AoPcx *img);
/* Converte para RGBA; a cor-chave magenta (255,0,255) vira alfa 0. */
uint8_t *ao_pcx_rgba(const AoPcx *img, int *has_alpha);

#endif
