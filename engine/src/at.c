#include "at.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "data.h"

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static const uint8_t *find_chunk(const uint8_t *d, size_t n, const char *id, size_t *len)
{
    if (n < 12 || memcmp(d, "FORM", 4) != 0)
        return NULL;
    size_t i = 12;
    while (i + 8 <= n) {
        size_t sz = be32(d + i + 4);
        if (i + 8 + sz > n)
            return NULL;
        if (memcmp(d + i, id, 4) == 0) {
            *len = sz;
            return d + i + 8;
        }
        i += 8 + sz + (sz & 1);
    }
    return NULL;
}

/* Um quadro: bits de controle lidos um a um (byte novo a cada 8); bit 0 copia
 * um byte literal, bit 1 é uma referência para trás:
 *   byte >= 0x60          -> distância 256 - byte, 2 bytes a copiar
 *   senão (4 bits n, 12 bits distância); distância 0 encerra o quadro;
 *   n == 5 lê mais um byte de tamanho (+8), senão copia n + 3 bytes. */
static long lz_frame(const uint8_t *s, size_t n, size_t *pp, uint8_t *out, size_t cap)
{
    size_t p = *pp, o = 0;
    unsigned bits = 0;
    for (;;) {
        bits >>= 1;
        if (!(bits & 0xff00)) {
            if (p >= n)
                break;
            bits = 0xff00u | s[p++];
        }
        if (!(bits & 1)) {
            if (p >= n || o >= cap)
                return -1;
            out[o++] = s[p++];
            continue;
        }
        if (p >= n)
            break;
        size_t dist, cnt;
        uint8_t b = s[p];
        if (b >= 0x60) {
            dist = 256u - b;
            cnt = 2;
            p++;
        } else {
            if (p + 1 >= n)
                return -1;
            dist = (size_t)(b & 15) << 8 | s[p + 1];
            p += 2;
            if (dist == 0)
                break;
            unsigned k = b >> 4;
            if (k == 5) {
                if (p >= n)
                    return -1;
                cnt = (size_t)s[p++] + 8;
            } else {
                cnt = k + 3;
            }
        }
        if (dist > o || o + cnt > cap)
            return -1;
        for (size_t j = 0; j < cnt; j++, o++)
            out[o] = out[o - dist];
    }
    *pp = p;
    return (long)o;
}

int ao_at_b16_load(const char *path, int section, const int (*dims)[2], int ndims, AoAtImage *out, int max)
{
    size_t size;
    uint8_t *d = ao_read_file(path, &size);
    if (!d)
        return -1;
    char id[5];
    snprintf(id, sizeof(id), "F%03d", section);
    size_t plen = 0, slen = 0;
    const uint8_t *pal = find_chunk(d, size, "C000", &plen);
    const uint8_t *sec = find_chunk(d, size, id, &slen);
    if (!pal || plen < 512 || !sec) {
        free(d);
        return -1;
    }
    uint8_t rgb[256][3];
    for (int i = 0; i < 256; i++) {
        unsigned v = pal[i * 2] | pal[i * 2 + 1] << 8;
        rgb[i][0] = (uint8_t)((v & 31) * 255 / 31);
        rgb[i][1] = (uint8_t)(((v >> 5) & 31) * 255 / 31);
        rgb[i][2] = (uint8_t)(((v >> 10) & 31) * 255 / 31);
    }
    static uint8_t buf[1 << 16];
    size_t p = 0;
    int count = 0;
    while (count < max && p < slen) {
        long len = lz_frame(sec, slen, &p, buf, sizeof(buf));
        if (len < 8)
            break;
        const int *wh = dims[count < ndims ? count : ndims - 1];
        int w = wh[0], h = wh[1];
        AoAtImage *im = &out[count];
        im->w = w;
        im->h = h;
        im->rgba = calloc((size_t)w * h, 4);
        for (long i = 0; i < (long)w * h && i < len; i++) {
            uint8_t c = buf[i];
            if (!c)
                continue;
            memcpy(im->rgba + i * 4, rgb[c], 3);
            im->rgba[i * 4 + 3] = 255;
        }
        count++;
        while (p < slen && sec[p] == 0)
            p++;
    }
    free(d);
    return count;
}

void ao_at_image_free(AoAtImage *im)
{
    free(im->rgba);
    im->rgba = NULL;
}
