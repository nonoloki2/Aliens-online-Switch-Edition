#include "data.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char g_datadir[512] = ".";
static FILE *g_logfile;

void ao_log_open(const char *path)
{
    g_logfile = fopen(path, "w");
}

void ao_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
    fflush(stdout);
    if (g_logfile) {
        va_start(ap, fmt);
        vfprintf(g_logfile, fmt, ap);
        va_end(ap);
        fputc('\n', g_logfile);
        fflush(g_logfile);
    }
}

uint8_t *ao_read_file(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0) {
        fclose(f);
        return NULL;
    }
    uint8_t *buf = malloc((size_t)n + 1);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    size_t got = fread(buf, 1, (size_t)n, f);
    fclose(f);
    if (got != (size_t)n) {
        free(buf);
        return NULL;
    }
    buf[n] = 0;
    if (size)
        *size = (size_t)n;
    return buf;
}

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

int ao_pack_open(AoPack *p, const char *path)
{
    memset(p, 0, sizeof(*p));
    p->data = ao_read_file(path, &p->size);
    if (!p->data) {
        ao_log("pack: não abriu %s", path);
        return -1;
    }
    if (p->size < 6 || memcmp(p->data, "MPAK", 4) != 0) {
        ao_log("pack: %s não é MPAK sem compressão", path);
        ao_pack_close(p);
        return -1;
    }
    p->count = p->data[4] | (p->data[5] << 8);
    p->entries = calloc((size_t)p->count, sizeof(AoPackEntry));
    size_t pos = 6;
    for (int i = 0; i < p->count; i++) {
        if (pos >= p->size)
            goto bad;
        unsigned n = p->data[pos++];
        if (pos + n + 8 > p->size || n >= sizeof(p->entries[i].name))
            goto bad;
        memcpy(p->entries[i].name, p->data + pos, n);
        p->entries[i].name[n] = 0;
        pos += n;
        p->entries[i].off = rd32(p->data + pos);
        p->entries[i].size = rd32(p->data + pos + 4);
        pos += 8;
        if ((uint64_t)p->entries[i].off + p->entries[i].size > p->size)
            goto bad;
    }
    return 0;
bad:
    ao_log("pack: diretório inválido em %s", path);
    ao_pack_close(p);
    return -1;
}

void ao_pack_close(AoPack *p)
{
    free(p->data);
    free(p->entries);
    memset(p, 0, sizeof(*p));
}

static int name_eq(const char *a, const char *b)
{
    for (;; a++, b++) {
        int ca = *a == '\\' ? '/' : toupper((unsigned char)*a);
        int cb = *b == '\\' ? '/' : toupper((unsigned char)*b);
        if (ca != cb)
            return 0;
        if (!ca)
            return 1;
    }
}

const uint8_t *ao_pack_find(const AoPack *p, const char *name, size_t *size)
{
    for (int i = 0; i < p->count; i++) {
        if (name_eq(p->entries[i].name, name)) {
            if (size)
                *size = p->entries[i].size;
            return p->data + p->entries[i].off;
        }
    }
    return NULL;
}

int ao_pcx_decode(AoPcx *img, const uint8_t *d, size_t size)
{
    memset(img, 0, sizeof(*img));
    if (size < 128 + 769 || d[0] != 0x0A || d[2] != 1 || d[3] != 8 || d[65] != 1)
        return -1;
    int xmin = d[4] | (d[5] << 8), ymin = d[6] | (d[7] << 8);
    int xmax = d[8] | (d[9] << 8), ymax = d[10] | (d[11] << 8);
    int bpl = d[66] | (d[67] << 8);
    int w = xmax - xmin + 1, h = ymax - ymin + 1;
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096 || bpl < w)
        return -1;
    img->w = w;
    img->h = h;
    img->pixels = malloc((size_t)w * h);
    uint8_t *line = malloc((size_t)bpl);
    size_t pos = 128, end = size - 769;
    for (int y = 0; y < h; y++) {
        int x = 0;
        while (x < bpl) {
            if (pos >= end)
                goto done;
            uint8_t c = d[pos++];
            int run = 1;
            if ((c & 0xC0) == 0xC0) {
                run = c & 0x3F;
                if (pos >= end)
                    goto done;
                c = d[pos++];
            }
            while (run-- > 0 && x < bpl)
                line[x++] = c;
        }
    done:
        memcpy(img->pixels + (size_t)y * w, line, (size_t)w);
    }
    free(line);
    if (d[size - 769] == 0x0C)
        memcpy(img->pal, d + size - 768, 768);
    else
        for (int i = 0; i < 256; i++)
            img->pal[i * 3] = img->pal[i * 3 + 1] = img->pal[i * 3 + 2] = (uint8_t)i;
    return 0;
}

void ao_pcx_free(AoPcx *img)
{
    free(img->pixels);
    img->pixels = NULL;
}

uint8_t *ao_pcx_rgba(const AoPcx *img, int *has_alpha)
{
    size_t n = (size_t)img->w * img->h;
    uint8_t *out = malloc(n * 4);
    int alpha = 0;
    for (size_t i = 0; i < n; i++) {
        const uint8_t *c = img->pal + img->pixels[i] * 3;
        int key = c[0] == 255 && c[1] == 0 && c[2] == 255;
        out[i * 4 + 0] = key ? 0 : c[0];
        out[i * 4 + 1] = key ? 0 : c[1];
        out[i * 4 + 2] = key ? 0 : c[2];
        out[i * 4 + 3] = key ? 0 : 255;
        alpha |= key;
    }
    if (has_alpha)
        *has_alpha = alpha;
    return out;
}
