#include "rif.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "data.h"

/* Descompressão Huffman dos .rif do AvP ("REBCRIF1"), portada de win95/huffman.cpp
 * do código-fonte do AvP (o mesmo do nosso port do AvP para o Switch). */
#define MAX_DEPTH 11
#define EDXMASK ((((1 << (MAX_DEPTH + 1)) - 1) ^ 1) ^ -1)

typedef struct {
    char id[8];
    int32_t csize, usize;
    int32_t codelen[MAX_DEPTH];
    uint8_t assign[256];
} HuffPkg;

static int32_t g_table[1 << MAX_DEPTH];

static void make_table(const int32_t *depth, int depthmax, const uint8_t *list)
{
    int thisdepth, depthbit, repcount, repspace, lenbits, temp, count;
    int32_t *outp;
    int o = 0;
    const uint8_t *p;
    lenbits = 0;
    repcount = 1 << depthmax;
    repspace = 1;
    depthbit = 4;
    p = list + 255;
    for (;;) {
        do {
            lenbits++;
            depthbit <<= 1;
            repspace <<= 1;
            repcount >>= 1;
        } while (!(thisdepth = *depth++));
        do {
            temp = p < list ? 0xff : (lenbits | (*p-- << 8));
            outp = g_table + (o >> 2);
            count = repcount;
            do {
                *outp = temp;
                outp += repspace;
            } while (--count);
            temp = depthbit;
            do {
                temp >>= 1;
                if (temp & 3)
                    return;
                o ^= temp;
            } while (!(o & temp));
        } while (--thisdepth);
    }
}

static void huff_decode(uint8_t *dest, const uint32_t *source, int length)
{
    uint8_t *start = dest;
    int available = 0, reserve = 0, fill, wid = 0;
    uint32_t bits = 0, resbits = 0;
    const uint8_t *p;
    do {
        available += wid;
        fill = 31 - available;
        bits <<= fill;
        if (fill > reserve) {
            fill -= reserve;
            available += reserve;
            if (reserve)
                bits = (bits >> reserve) | (resbits << (32 - reserve));
            resbits = *source++;
            reserve = 32;
        }
        bits = (bits >> fill) | (resbits << (32 - fill));
        resbits >>= fill;
        reserve -= fill;
        available = 31;
        goto lpent;
        do {
            bits >>= wid;
            *dest++ = p[1];
        lpent:
            p = (const uint8_t *)(((const int16_t *)g_table) + (bits & ~EDXMASK));
        } while ((available -= (wid = *p)) >= 0 && (dest - start) != length);
    } while (available > -32 && (dest - start) != length);
}

uint8_t *ao_rif_load(const char *path, size_t *size)
{
    size_t n;
    uint8_t *d = ao_read_file(path, &n);
    if (!d)
        return NULL;
    if (n >= sizeof(HuffPkg) && !memcmp(d, "REBCRIF1", 8)) {
        HuffPkg h;
        memcpy(&h, d, sizeof(h));
        if (h.usize <= 0 || h.usize > 64 * 1024 * 1024) {
            free(d);
            return NULL;
        }
        uint8_t *u = calloc((size_t)h.usize + 16, 1);
        make_table(h.codelen, MAX_DEPTH, h.assign);
        /* os dados vêm logo após o cabeçalho; cópia alinhada para leitura em palavras */
        size_t clen = n - sizeof(HuffPkg);
        uint32_t *src = calloc(clen / 4 + 4, 4);
        memcpy(src, d + sizeof(HuffPkg), clen);
        huff_decode(u, src, h.usize);
        free(src);
        free(d);
        *size = (size_t)h.usize;
        return u;
    }
    *size = n;
    return d;
}

/* ---- percorrer chunks: {char id[8]; int32 size (inclui o cabeçalho de 12); dados} ---- */

int ao_rif_next(const uint8_t *base, size_t end, size_t *off, AoChunk *c)
{
    if (*off + 12 > end)
        return 0;
    int32_t sz;
    memcpy(c->id, base + *off, 8);
    c->id[8] = 0;
    memcpy(&sz, base + *off + 8, 4);
    if (sz < 12 || *off + (size_t)sz > end)
        return 0;
    c->data = base + *off + 12;
    c->size = (size_t)sz - 12;
    *off += (size_t)sz;
    return 1;
}

static void dump(const uint8_t *b, size_t end, int depth, int maxdepth)
{
    size_t off = 0;
    AoChunk c;
    while (ao_rif_next(b, end, &off, &c)) {
        char txt[48];
        int k = 0;
        for (size_t i = 0; i < c.size && k < 40; i++)
            if (c.data[i] >= 32 && c.data[i] < 127)
                txt[k++] = (char)c.data[i];
        txt[k] = 0;
        printf("%*s%s %8zu  %s\n", depth * 2, "", c.id, c.size, txt);
        /* um chunk "pai" contém outros chunks válidos que o preenchem exatamente */
        if (depth < maxdepth && c.size >= 12) {
            size_t o2 = 0;
            AoChunk t;
            int ok = 1, cnt = 0;
            while (o2 < c.size) {
                if (!ao_rif_next(c.data, c.size, &o2, &t)) {
                    ok = 0;
                    break;
                }
                for (int i = 0; i < 8; i++)
                    if (t.id[i] < 32 || t.id[i] > 126)
                        ok = 0;
                cnt++;
            }
            if (ok && cnt)
                dump(c.data, c.size, depth + 1, maxdepth);
        }
    }
}

int ao_rif_dump(const char *path, int maxdepth)
{
    size_t n;
    uint8_t *d = ao_rif_load(path, &n);
    if (!d) {
        printf("rif: não abriu %s\n", path);
        return -1;
    }
    printf("rif: %s, %zu bytes descomprimidos\n", path, n);
    dump(d, n, 0, maxdepth);
    free(d);
    return 0;
}
