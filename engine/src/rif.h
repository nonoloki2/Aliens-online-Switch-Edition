#ifndef AO_RIF_H
#define AO_RIF_H

#include <stddef.h>
#include <stdint.h>

/* Leitor dos arquivos .rif do AvP (do usuário, lidos do cartão em tempo de execução):
 * descomprime "REBCRIF1" e percorre a árvore de chunks. */

typedef struct {
    char id[9];
    const uint8_t *data;
    size_t size;
} AoChunk;

uint8_t *ao_rif_load(const char *path, size_t *size);
int ao_rif_next(const uint8_t *base, size_t end, size_t *off, AoChunk *c);
int ao_rif_dump(const char *path, int maxdepth);

#endif
