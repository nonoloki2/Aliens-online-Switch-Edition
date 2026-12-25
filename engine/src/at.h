#ifndef AO_AT_H
#define AO_AT_H

#include <stddef.h>
#include <stdint.h>

/* Leitor das imagens .B16 do Alien Trilogy (PC, 1996) do próprio usuário.
 * O arquivo é um IFF "FORM": seções Fnnn com quadros comprimidos (LZ com uma
 * flag por bit, índice 0 = transparente) e uma paleta C000 de 256 cores de 16 bits.
 * Os quadros não guardam largura/altura: quem chama informa (dims). */

typedef struct {
    int w, h;
    uint8_t *rgba;
} AoAtImage;

/* Decodifica a seção `section`. dims[i] = {largura, altura} do quadro i (o último
 * vale para os seguintes). Devolve quantos quadros entraram em out (<= max), ou -1. */
int ao_at_b16_load(const char *path, int section, const int (*dims)[2], int ndims, AoAtImage *out, int max);
void ao_at_image_free(AoAtImage *im);

#endif
