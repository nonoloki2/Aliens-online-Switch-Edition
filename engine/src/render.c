#include "render.h"
#include "gl.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_gles;
static GLuint g_prog_scene, g_prog_sky, g_prog_bright, g_prog_blur, g_prog_resolve;
static GLuint g_vao_empty;
static GLuint g_level_vao[AO_MAX_TEX], g_level_vbo[AO_MAX_TEX];
static int g_level_count[AO_MAX_TEX];
static GLuint g_tex[AO_MAX_TEX][4];
static int g_tex_alpha[AO_MAX_TEX];
static GLuint g_white, g_sky;
static float g_aniso = 1.0f;
static GLuint g_prog_part, g_prog_flash, g_part_vao, g_part_vbo;

/* Blocos de 16x16 células para descarte por frustum: cada textura guarda seus
 * triângulos ordenados por bloco, e cada bloco tem uma caixa no espaço GL. */
#define CH_CELLS 16
#define CH_N (AO_GRID / CH_CELLS)
#define CH_COUNT (CH_N * CH_N)
static GLint g_ch_first[AO_MAX_TEX][CH_COUNT];
static GLsizei g_ch_count[AO_MAX_TEX][CH_COUNT];
static float g_ch_box[CH_COUNT][6];
static int g_stat_tris;

#define MAX_PARTICLES 2048
typedef struct {
    float x, y, z, qx, qy, qs, r, g, b;
} PartVert;
static AoParticle g_parts[MAX_PARTICLES];
static int g_nparts;
static PartVert g_pverts[MAX_PARTICLES * 6];
static float g_flash[3];

#define MAX_OVERLAYS 64
#define MAX_HUD 4
static GLuint g_prog_hud;
static struct { GLuint tex; int w, h; } g_ov[MAX_OVERLAYS];
static int g_nov;
static struct { int id; float x, y, scale, tint[3]; } g_hud[MAX_HUD];
static int g_nhud;

typedef struct {
    GLuint fbo, color, depth;
    int w, h;
} Target;
static Target g_scene, g_bloom_a, g_bloom_b;

/* ---------------- shaders ---------------- */

static const char *VS_SCENE =
    "layout(location=0) in vec3 aPos;\n"
    "layout(location=1) in vec2 aUV;\n"
    "layout(location=2) in vec4 aCol;\n"
    "uniform mat4 uMVP;\n"
    "uniform vec3 uEye;\n"
    "out vec2 vUV; out vec3 vCol; out float vDist;\n"
    "void main(){ vUV=aUV; vCol=aCol.rgb*2.0; vDist=length(aPos-uEye); gl_Position=uMVP*vec4(aPos,1.0); }\n";

static const char *FS_SCENE =
    "uniform sampler2D uTex;\n"
    "uniform vec3 uFogColor; uniform vec3 uFog; uniform int uAlphaTest;\n"
    "in vec2 vUV; in vec3 vCol; in float vDist;\n"
    "out vec4 oColor;\n"
    "void main(){\n"
    "  vec4 t=texture(uTex,vUV);\n"
    "  if(uAlphaTest==1 && t.a<0.5) discard;\n"
    "  vec3 c=t.rgb*vCol;\n"
    "  float f=clamp((vDist-uFog.x)/(uFog.y-uFog.x),0.0,1.0)*uFog.z;\n"
    "  oColor=vec4(mix(c,uFogColor,f),1.0);\n"
    "}\n";

static const char *VS_PART =
    "layout(location=0) in vec3 aPos;\n"
    "layout(location=1) in vec3 aQuad;\n"   /* xy = canto (-1..1), z = suavidade */
    "layout(location=2) in vec3 aCol;\n"
    "uniform mat4 uMVP; uniform vec3 uEye;\n"
    "out vec3 vQuad; out vec3 vCol; out float vDist;\n"
    "void main(){ vQuad=aQuad; vCol=aCol; vDist=length(aPos-uEye); gl_Position=uMVP*vec4(aPos,1.0); }\n";

static const char *FS_PART =
    "uniform vec3 uFog;\n"
    "in vec3 vQuad; in vec3 vCol; in float vDist; out vec4 oColor;\n"
    "void main(){\n"
    "  float r2=dot(vQuad.xy,vQuad.xy); if(r2>1.0) discard;\n"
    "  float a=mix(1.0-r2*r2, exp(-r2*3.5), vQuad.z);\n"
    "  float f=1.0-clamp((vDist-uFog.x)/(uFog.y-uFog.x),0.0,1.0)*uFog.z;\n"
    "  oColor=vec4(vCol*a*f,1.0);\n"
    "}\n";

static const char *FS_FLASH =
    "uniform vec3 uCol; in vec2 vUV; in vec2 vNdc; out vec4 oColor;\n"
    "void main(){ float v=1.0-0.55*dot(vNdc,vNdc); oColor=vec4(uCol*max(v,0.0),1.0); }\n";

/* arma em primeira pessoa: retângulo em NDC, textura com cor-chave já virada em alfa */
static const char *VS_HUD =
    "uniform vec4 uRect;\n"
    "out vec2 vUV;\n"
    "void main(){ vec2 p=vec2(float(gl_VertexID&1),float((gl_VertexID>>1)&1)); vUV=vec2(p.x,1.0-p.y);\n"
    "  gl_Position=vec4(mix(uRect.xy,uRect.zw,p),0.0,1.0); }\n";

static const char *FS_HUD =
    "uniform sampler2D uTex; uniform vec3 uTint;\n"
    "in vec2 vUV; out vec4 oColor;\n"
    "void main(){ vec4 t=texture(uTex,vUV); if(t.a<0.5) discard; oColor=vec4(t.rgb*uTint,1.0); }\n";

static const char *VS_FULL =
    "out vec2 vUV; out vec2 vNdc;\n"
    "void main(){ vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2)); vUV=p; vNdc=p*2.0-1.0;\n"
    "  gl_Position=vec4(p*2.0-1.0,1.0,1.0); }\n";

static const char *FS_SKY =
    "uniform sampler2D uTex; uniform vec3 uFwd; uniform vec3 uRight; uniform vec3 uUp; uniform vec2 uTan;\n"
    "uniform vec3 uFogColor;\n"
    "in vec2 vUV; in vec2 vNdc; out vec4 oColor;\n"
    "void main(){\n"
    "  vec3 d=normalize(uFwd+uRight*vNdc.x*uTan.x+uUp*vNdc.y*uTan.y);\n"
    "  float u=atan(d.z,d.x)*(2.0/3.14159265);\n"
    "  float el=asin(clamp(d.y,-1.0,1.0));\n"
    "  float v=1.0-clamp(el/1.1+0.08,0.0,1.0);\n"
    "  vec3 c=texture(uTex,vec2(u,v)).rgb;\n"
    "  c=mix(uFogColor,c,smoothstep(-0.05,0.25,d.y));\n"
    "  oColor=vec4(c,1.0);\n"
    "}\n";

static const char *FS_BRIGHT =
    "uniform sampler2D uTex; uniform vec2 uTexel; uniform float uThresh;\n"
    "in vec2 vUV; out vec4 oColor;\n"
    "void main(){\n"
    "  vec3 c=vec3(0.0);\n"
    "  for(int j=-1;j<=1;j+=2) for(int i=-1;i<=1;i+=2) c+=texture(uTex,vUV+vec2(float(i),float(j))*uTexel).rgb;\n"
    "  c*=0.25;\n"
    "  float l=max(c.r,max(c.g,c.b));\n"
    "  float k=max(l-uThresh,0.0)/max(l,1e-4);\n"
    /* luzes coloridas (vermelho/verde) ganham halo mais forte, como na Voodoo */
    "  float sat=l-min(c.r,min(c.g,c.b));\n"
    "  oColor=vec4(c*k*(1.0+1.5*sat),1.0);\n"
    "}\n";

static const char *FS_BLUR =
    "uniform sampler2D uTex; uniform vec2 uDir;\n"
    "in vec2 vUV; out vec4 oColor;\n"
    "void main(){\n"
    "  vec3 c=texture(uTex,vUV).rgb*0.2270270;\n"
    "  c+=(texture(uTex,vUV+uDir*1.3846153).rgb+texture(uTex,vUV-uDir*1.3846153).rgb)*0.3162162;\n"
    "  c+=(texture(uTex,vUV+uDir*3.2307692).rgb+texture(uTex,vUV-uDir*3.2307692).rgb)*0.0702703;\n"
    "  oColor=vec4(c,1.0);\n"
    "}\n";

static const char *FS_RESOLVE =
    "uniform sampler2D uScene; uniform sampler2D uBloom; uniform float uBloomAmt; uniform int uDither;\n"
    "in vec2 vUV; out vec4 oColor;\n"
    "const float B[16]=float[16](0.0,8.0,2.0,10.0, 12.0,4.0,14.0,6.0, 3.0,11.0,1.0,9.0, 15.0,7.0,13.0,5.0);\n"
    "void main(){\n"
    /* com supersample 2x e filtro linear, uma amostra no centro do pixel = média 2x2 */
    "  vec3 c=texture(uScene,vUV).rgb;\n"
    "  c+=texture(uBloom,vUV).rgb*uBloomAmt;\n"
    "  if(uDither==1){\n"
    "    ivec2 p=ivec2(gl_FragCoord.xy)&3;\n"
    "    float d=(B[p.x+p.y*4]+0.5)/16.0;\n"
    "    vec3 q=vec3(31.0,63.0,31.0);\n"
    "    c=floor(clamp(c,0.0,1.0)*q+d)/q;\n"
    "  }\n"
    "  oColor=vec4(c,1.0);\n"
    "}\n";

static GLuint compile(GLenum type, const char *body)
{
    const char *pre = g_gles ? "#version 300 es\nprecision highp float;\nprecision highp int;\n" : "#version 330 core\n";
    const char *src[2] = {pre, body};
    GLuint s = glCreateShader(type);
    glShaderSource(s, 2, src, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(s, sizeof(log), NULL, log);
        ao_log("shader: erro de compilação: %s", log);
    }
    return s;
}

static GLuint program(const char *vs, const char *fs)
{
    GLuint p = glCreateProgram();
    GLuint a = compile(GL_VERTEX_SHADER, vs), b = compile(GL_FRAGMENT_SHADER, fs);
    glAttachShader(p, a);
    glAttachShader(p, b);
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(p, sizeof(log), NULL, log);
        ao_log("shader: erro de link: %s", log);
    }
    glDeleteShader(a);
    glDeleteShader(b);
    return p;
}

static GLint U(GLuint p, const char *n) { return glGetUniformLocation(p, n); }

/* ---------------- texturas ---------------- */

/* Pixels transparentes recebem a cor dos vizinhos opacos para o filtro bilinear não escurecer as bordas. */
static void dilate(uint8_t *rgba, int w, int h)
{
    uint8_t *tmp = malloc((size_t)w * h * 4);
    for (int pass = 0; pass < 4; pass++) {
        memcpy(tmp, rgba, (size_t)w * h * 4);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                uint8_t *p = tmp + ((size_t)y * w + x) * 4;
                if (p[3] || (p[0] | p[1] | p[2]))
                    continue;
                int r = 0, g = 0, b = 0, n = 0;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        int xx = (x + dx + w) % w, yy = (y + dy + h) % h;
                        uint8_t *q = rgba + ((size_t)yy * w + xx) * 4;
                        if (q[3] || (q[0] | q[1] | q[2])) {
                            r += q[0]; g += q[1]; b += q[2]; n++;
                        }
                    }
                if (n) {
                    p[0] = (uint8_t)(r / n); p[1] = (uint8_t)(g / n); p[2] = (uint8_t)(b / n);
                    if (!(p[0] | p[1] | p[2])) p[0] = 1;
                }
            }
        memcpy(rgba, tmp, (size_t)w * h * 4);
    }
    free(tmp);
}

static GLuint upload(const uint8_t *rgba, int w, int h, int repeat, int mip)
{
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    if (mip) {
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        if (g_aniso > 1.0f)
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, g_aniso);
    } else {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    }
    return t;
}

static GLuint load_pcx_tex(const AoPack *pk, const char *name, int repeat, int *has_alpha)
{
    size_t sz;
    const uint8_t *d = ao_pack_find(pk, name, &sz);
    AoPcx img;
    if (!d || ao_pcx_decode(&img, d, sz) != 0) {
        ao_log("textura ausente: %s", name);
        return 0;
    }
    int alpha;
    uint8_t *rgba = ao_pcx_rgba(&img, &alpha);
    if (alpha)
        dilate(rgba, img.w, img.h);
    GLuint t = upload(rgba, img.w, img.h, repeat, 1);
    if (has_alpha)
        *has_alpha = alpha;
    free(rgba);
    ao_pcx_free(&img);
    return t;
}

/* ---------------- alvos de renderização ---------------- */

static void target(Target *t, int w, int h, int depth)
{
    if (t->w == w && t->h == h && t->fbo)
        return;
    if (t->fbo) {
        glDeleteFramebuffers(1, &t->fbo);
        glDeleteTextures(1, &t->color);
        if (t->depth)
            glDeleteRenderbuffers(1, &t->depth);
    }
    memset(t, 0, sizeof(*t));
    t->w = w;
    t->h = h;
    glGenTextures(1, &t->color);
    glBindTexture(GL_TEXTURE_2D, t->color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &t->fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->color, 0);
    if (depth) {
        glGenRenderbuffers(1, &t->depth);
        glBindRenderbuffer(GL_RENDERBUFFER, t->depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, t->depth);
    }
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        ao_log("fbo incompleto %dx%d", w, h);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

/* ---------------- matrizes ---------------- */

static void mat_mul(float *r, const float *a, const float *b)
{
    float t[16];
    for (int c = 0; c < 4; c++)
        for (int rr = 0; rr < 4; rr++) {
            float s = 0;
            for (int k = 0; k < 4; k++)
                s += a[k * 4 + rr] * b[c * 4 + k];
            t[c * 4 + rr] = s;
        }
    memcpy(r, t, sizeof(t));
}

static void cam_basis(const AoCamera *cam, float f[3], float r[3], float u[3])
{
    float cy = cosf(cam->yaw), sy = sinf(cam->yaw), cp = cosf(cam->pitch), sp = sinf(cam->pitch);
    /* GL: X = x do mapa, Y = altura, Z = y do mapa */
    f[0] = cy * cp; f[1] = sp; f[2] = sy * cp;
    r[0] = -sy; r[1] = 0; r[2] = cy;
    u[0] = r[1] * f[2] - r[2] * f[1];
    u[1] = r[2] * f[0] - r[0] * f[2];
    u[2] = r[0] * f[1] - r[1] * f[0];
}

static void view_proj(const AoCamera *cam, float aspect, float *m)
{
    float f[3], r[3], u[3];
    cam_basis(cam, f, r, u);
    float e[3] = {cam->pos[0], cam->pos[2], cam->pos[1]};
    float v[16] = {r[0], u[0], -f[0], 0, r[1], u[1], -f[1], 0, r[2], u[2], -f[2], 0,
                   -(r[0] * e[0] + r[1] * e[1] + r[2] * e[2]), -(u[0] * e[0] + u[1] * e[1] + u[2] * e[2]),
                   (f[0] * e[0] + f[1] * e[1] + f[2] * e[2]), 1};
    float n = 3.0f, fa = 20000.0f;
    float t = 1.0f / tanf(cam->fov * 0.5f * 3.14159265f / 180.0f);
    float p[16] = {t / aspect, 0, 0, 0, 0, t, 0, 0, 0, 0, (fa + n) / (n - fa), -1, 0, 0, 2 * fa * n / (n - fa), 0};
    mat_mul(m, p, v);
}

/* ---------------- API ---------------- */

void ao_render_cfg_default(AoRenderCfg *cfg, AoLook look)
{
    cfg->look = look;
    cfg->supersample = look == AO_LOOK_VOODOO ? 2.0f : 1.0f;
    cfg->bloom = look == AO_LOOK_VOODOO ? 0.9f : 0.55f;
    cfg->bloom_thresh = 0.62f;
    cfg->fog_start = 20.0f * 32.0f;   /* 20 m a 80 m como no AvP (1 m ~ 32 unidades) */
    cfg->fog_end = 80.0f * 32.0f;
    cfg->fog_max = 0.6f;
}

int ao_render_init(int gles)
{
    g_gles = gles;
    ao_log("GL: %s | %s | %s", glGetString(GL_VENDOR), glGetString(GL_RENDERER), glGetString(GL_VERSION));
    GLfloat an = 1.0f;
    glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &an);
    glGetError();
    g_aniso = an > 8.0f ? 8.0f : (an < 1.0f ? 1.0f : an);
    g_prog_scene = program(VS_SCENE, FS_SCENE);
    g_prog_sky = program(VS_FULL, FS_SKY);
    g_prog_bright = program(VS_FULL, FS_BRIGHT);
    g_prog_blur = program(VS_FULL, FS_BLUR);
    g_prog_resolve = program(VS_FULL, FS_RESOLVE);
    g_prog_part = program(VS_PART, FS_PART);
    g_prog_flash = program(VS_FULL, FS_FLASH);
    g_prog_hud = program(VS_HUD, FS_HUD);
    glGenVertexArrays(1, &g_vao_empty);
    glGenVertexArrays(1, &g_part_vao);
    glBindVertexArray(g_part_vao);
    glGenBuffers(1, &g_part_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, g_part_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(g_pverts), NULL, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(PartVert), (void *)offsetof(PartVert, x));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(PartVert), (void *)offsetof(PartVert, qx));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(PartVert), (void *)offsetof(PartVert, r));
    glBindVertexArray(0);
    uint8_t w[4] = {255, 255, 255, 255};
    g_white = upload(w, 1, 1, 1, 0);
    return 0;
}

void ao_render_load_level(const AoLevel *lv)
{
    for (int c = 0; c < CH_COUNT; c++) {
        g_ch_box[c][0] = g_ch_box[c][1] = g_ch_box[c][2] = 1e9f;
        g_ch_box[c][3] = g_ch_box[c][4] = g_ch_box[c][5] = -1e9f;
    }
    for (int i = 0; i < AO_MAX_TEX; i++) {
        if (g_level_vbo[i]) {
            glDeleteBuffers(1, &g_level_vbo[i]);
            glDeleteVertexArrays(1, &g_level_vao[i]);
            g_level_vbo[i] = g_level_vao[i] = 0;
        }
        for (int f = 0; f < 4; f++)
            if (g_tex[i][f]) {
                glDeleteTextures(1, &g_tex[i][f]);
                g_tex[i][f] = 0;
            }
        g_level_count[i] = lv->batch[i].count;
        if (!lv->batch[i].count)
            continue;
        glGenVertexArrays(1, &g_level_vao[i]);
        glBindVertexArray(g_level_vao[i]);
        glGenBuffers(1, &g_level_vbo[i]);
        glBindBuffer(GL_ARRAY_BUFFER, g_level_vbo[i]);
        {
            const AoBatch *bt = &lv->batch[i];
            int ntri = bt->count / 3;
            int *tri_ch = malloc(sizeof(int) * (ntri ? ntri : 1));
            int cnt[CH_COUNT] = {0};
            for (int t = 0; t < ntri; t++) {
                const AoVertex *v = &bt->v[t * 3];
                float cx = (v[0].x + v[1].x + v[2].x) / 3.0f, cz = (v[0].z + v[1].z + v[2].z) / 3.0f;
                int gx = (int)(cx / (AO_CELL * CH_CELLS)), gz = (int)(cz / (AO_CELL * CH_CELLS));
                gx = gx < 0 ? 0 : gx >= CH_N ? CH_N - 1 : gx;
                gz = gz < 0 ? 0 : gz >= CH_N ? CH_N - 1 : gz;
                int ch = gz * CH_N + gx;
                tri_ch[t] = ch;
                cnt[ch]++;
                for (int k = 0; k < 3; k++) {
                    float *b = g_ch_box[ch];
                    if (v[k].x < b[0]) b[0] = v[k].x;
                    if (v[k].y < b[1]) b[1] = v[k].y;
                    if (v[k].z < b[2]) b[2] = v[k].z;
                    if (v[k].x > b[3]) b[3] = v[k].x;
                    if (v[k].y > b[4]) b[4] = v[k].y;
                    if (v[k].z > b[5]) b[5] = v[k].z;
                }
            }
            int run = 0, at[CH_COUNT];
            for (int c = 0; c < CH_COUNT; c++) {
                g_ch_first[i][c] = run * 3;
                g_ch_count[i][c] = cnt[c] * 3;
                at[c] = run;
                run += cnt[c];
            }
            AoVertex *sorted = malloc(sizeof(AoVertex) * (size_t)(bt->count ? bt->count : 3));
            for (int t = 0; t < ntri; t++)
                memcpy(&sorted[at[tri_ch[t]]++ * 3], &bt->v[t * 3], sizeof(AoVertex) * 3);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)bt->count * sizeof(AoVertex), sorted, GL_STATIC_DRAW);
            free(sorted);
            free(tri_ch);
        }
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(AoVertex), (void *)offsetof(AoVertex, x));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(AoVertex), (void *)offsetof(AoVertex, u));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(AoVertex), (void *)offsetof(AoVertex, r));
        const AoTexDef *t = &lv->tex[i];
        g_tex_alpha[i] = 0;
        for (int f = 0; f < t->nframes; f++) {
            char path[64];
            snprintf(path, sizeof(path), "TEXTURES/%s.PCX", t->frames[f]);
            int a = 0;
            g_tex[i][f] = load_pcx_tex(&lv->pack, path, 1, &a);
            g_tex_alpha[i] |= a;
        }
    }
    glBindVertexArray(0);
    if (g_sky)
        glDeleteTextures(1, &g_sky);
    g_sky = load_pcx_tex(&lv->pack, "BACKGRND.PCX", 1, NULL);
}

void ao_render_particles(const AoParticle *p, int n)
{
    if (n > MAX_PARTICLES)
        n = MAX_PARTICLES;
    if (n > 0)
        memcpy(g_parts, p, sizeof(AoParticle) * n);
    g_nparts = n > 0 ? n : 0;
}

int ao_render_stat_tris(void) { return g_stat_tris; }

void ao_render_flash(float r, float g, float b)
{
    g_flash[0] = r;
    g_flash[1] = g;
    g_flash[2] = b;
}

int ao_render_overlay_load(const char *path)
{
    if (g_nov >= MAX_OVERLAYS)
        return -1;
    size_t sz;
    uint8_t *d = ao_read_file(path, &sz);
    AoPcx img;
    if (!d || ao_pcx_decode(&img, d, sz) != 0) {
        free(d);
        ao_log("arma na tela: imagem ausente %s", path);
        return -1;
    }
    free(d);
    /* nas imagens de arma do jogo o fundo é o índice 0 (preto) */
    size_t n = (size_t)img.w * img.h;
    uint8_t *rgba = malloc(n * 4);
    for (size_t i = 0; i < n; i++) {
        const uint8_t *c = img.pal + img.pixels[i] * 3;
        int key = img.pixels[i] == 0;
        rgba[i * 4 + 0] = key ? 0 : c[0];
        rgba[i * 4 + 1] = key ? 0 : c[1];
        rgba[i * 4 + 2] = key ? 0 : c[2];
        rgba[i * 4 + 3] = key ? 0 : 255;
    }
    int id = ao_render_overlay_rgba(rgba, img.w, img.h);
    free(rgba);
    ao_pcx_free(&img);
    return id;
}

int ao_render_overlay_rgba(uint8_t *rgba, int w, int h)
{
    if (g_nov >= MAX_OVERLAYS || !rgba || w <= 0 || h <= 0)
        return -1;
    dilate(rgba, w, h);
    int id = g_nov++;
    g_ov[id].tex = upload(rgba, w, h, 0, 0);
    g_ov[id].w = w;
    g_ov[id].h = h;
    return id;
}

void ao_render_overlay_size(int id, int *w, int *h)
{
    *w = id >= 0 && id < g_nov ? g_ov[id].w : 0;
    *h = id >= 0 && id < g_nov ? g_ov[id].h : 0;
}

void ao_render_overlay(int id, float x, float y, float scale, float r, float g, float b)
{
    if (id < 0 || id >= g_nov || g_nhud >= MAX_HUD)
        return;
    g_hud[g_nhud].id = id;
    g_hud[g_nhud].x = x;
    g_hud[g_nhud].y = y;
    g_hud[g_nhud].scale = scale;
    g_hud[g_nhud].tint[0] = r;
    g_hud[g_nhud].tint[1] = g;
    g_hud[g_nhud].tint[2] = b;
    g_nhud++;
}

static void fullscreen(void)
{
    glBindVertexArray(g_vao_empty);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void ao_render_frame(const AoLevel *lv, const AoCamera *cam, const AoRenderCfg *cfg, int w, int h, unsigned time_ms)
{
    int sw = (int)(w * cfg->supersample), sh = (int)(h * cfg->supersample);
    target(&g_scene, sw, sh, 1);
    target(&g_bloom_a, w / 4 > 0 ? w / 4 : 1, h / 4 > 0 ? h / 4 : 1, 0);
    target(&g_bloom_b, w / 4 > 0 ? w / 4 : 1, h / 4 > 0 ? h / 4 : 1, 0);

    const float fog[3] = {0.035f, 0.040f, 0.050f};
    float f[3], r[3], u[3];
    cam_basis(cam, f, r, u);
    float aspect = (float)w / (float)h;
    float tany = tanf(cam->fov * 0.5f * 3.14159265f / 180.0f);

    /* 1. cena no alvo supersampled */
    glBindFramebuffer(GL_FRAMEBUFFER, g_scene.fbo);
    glViewport(0, 0, sw, sh);
    glClearColor(fog[0], fog[1], fog[2], 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glUseProgram(g_prog_sky);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_sky ? g_sky : g_white);
    glUniform1i(U(g_prog_sky, "uTex"), 0);
    glUniform3f(U(g_prog_sky, "uFwd"), f[0], f[1], f[2]);
    glUniform3f(U(g_prog_sky, "uRight"), r[0], r[1], r[2]);
    glUniform3f(U(g_prog_sky, "uUp"), u[0], u[1], u[2]);
    glUniform2f(U(g_prog_sky, "uTan"), tany * aspect, tany);
    glUniform3f(U(g_prog_sky, "uFogColor"), fog[0], fog[1], fog[2]);
    fullscreen();

    float mvp[16];
    view_proj(cam, aspect, mvp);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glUseProgram(g_prog_scene);
    glUniformMatrix4fv(U(g_prog_scene, "uMVP"), 1, GL_FALSE, mvp);
    glUniform3f(U(g_prog_scene, "uEye"), cam->pos[0], cam->pos[2], cam->pos[1]);
    glUniform3f(U(g_prog_scene, "uFogColor"), fog[0], fog[1], fog[2]);
    glUniform3f(U(g_prog_scene, "uFog"), cfg->fog_start, cfg->fog_end, cfg->fog_max);
    glUniform1i(U(g_prog_scene, "uTex"), 0);
    GLint loc_at = U(g_prog_scene, "uAlphaTest");
    /* planos do frustum (Gribb-Hartmann) a partir da MVP em colunas */
    unsigned char vis[CH_COUNT];
    {
        float pl[6][4];
        for (int k = 0; k < 4; k++) {
            float r0 = mvp[k * 4 + 0], r1 = mvp[k * 4 + 1], r2 = mvp[k * 4 + 2], r3 = mvp[k * 4 + 3];
            pl[0][k] = r3 + r0; pl[1][k] = r3 - r0;
            pl[2][k] = r3 + r1; pl[3][k] = r3 - r1;
            pl[4][k] = r3 + r2; pl[5][k] = r3 - r2;
        }
        for (int c = 0; c < CH_COUNT; c++) {
            const float *b = g_ch_box[c];
            int in = b[0] <= b[3];
            for (int p = 0; p < 6 && in; p++) {
                float x = pl[p][0] > 0 ? b[3] : b[0], y = pl[p][1] > 0 ? b[4] : b[1], z = pl[p][2] > 0 ? b[5] : b[2];
                if (pl[p][0] * x + pl[p][1] * y + pl[p][2] * z + pl[p][3] < 0)
                    in = 0;
            }
            vis[c] = (unsigned char)in;
        }
    }
    g_stat_tris = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < AO_MAX_TEX; i++) {
            if (!g_level_count[i] || g_tex_alpha[i] != pass)
                continue;
            const AoTexDef *t = &lv->tex[i];
            int frame = 0;
            if (t->nframes > 1 && t->anim_ms > 0)
                frame = (int)((time_ms / (unsigned)t->anim_ms) % (unsigned)t->nframes);
            GLuint tex = g_tex[i][frame] ? g_tex[i][frame] : (g_tex[i][0] ? g_tex[i][0] : g_white);
            glBindTexture(GL_TEXTURE_2D, tex);
            glUniform1i(loc_at, pass);
            glBindVertexArray(g_level_vao[i]);
            GLint first[CH_COUNT];
            GLsizei count[CH_COUNT];
            int nr = 0;
            for (int c = 0; c < CH_COUNT; c++) {
                if (!vis[c] || !g_ch_count[i][c])
                    continue;
                if (nr && first[nr - 1] + count[nr - 1] == g_ch_first[i][c])
                    count[nr - 1] += g_ch_count[i][c];
                else {
                    first[nr] = g_ch_first[i][c];
                    count[nr] = g_ch_count[i][c];
                    nr++;
                }
                g_stat_tris += g_ch_count[i][c] / 3;
            }
            if (!nr)
                continue;
            if (aogl_MultiDrawArrays)
                aogl_MultiDrawArrays(GL_TRIANGLES, first, count, nr);
            else
                for (int k = 0; k < nr; k++)
                    glDrawArrays(GL_TRIANGLES, first[k], count[k]);
        }
    glDisable(GL_CULL_FACE);

    /* partículas aditivas: testam profundidade, não escrevem */
    if (g_nparts) {
        static const float corner[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
        int nv = 0;
        for (int i = 0; i < g_nparts; i++) {
            const AoParticle *p = &g_parts[i];
            float gx = p->pos[0], gy = p->pos[2], gz = p->pos[1];
            for (int c = 0; c < 6; c++) {
                PartVert *v = &g_pverts[nv++];
                float a = corner[c][0] * p->size, b = corner[c][1] * p->size;
                v->x = gx + r[0] * a + u[0] * b;
                v->y = gy + r[1] * a + u[1] * b;
                v->z = gz + r[2] * a + u[2] * b;
                v->qx = corner[c][0];
                v->qy = corner[c][1];
                v->qs = p->soft;
                v->r = p->r;
                v->g = p->g;
                v->b = p->b;
            }
        }
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glUseProgram(g_prog_part);
        glUniformMatrix4fv(U(g_prog_part, "uMVP"), 1, GL_FALSE, mvp);
        glUniform3f(U(g_prog_part, "uEye"), cam->pos[0], cam->pos[2], cam->pos[1]);
        glUniform3f(U(g_prog_part, "uFog"), cfg->fog_start, cfg->fog_end, cfg->fog_max);
        glBindVertexArray(g_part_vao);
        glBindBuffer(GL_ARRAY_BUFFER, g_part_vbo);
        glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)nv * sizeof(PartVert), g_pverts);
        glDrawArrays(GL_TRIANGLES, 0, nv);
        glDepthMask(GL_TRUE);
    }
    glDisable(GL_DEPTH_TEST);
    if (g_flash[0] + g_flash[1] + g_flash[2] > 0.001f) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glUseProgram(g_prog_flash);
        glUniform3f(U(g_prog_flash, "uCol"), g_flash[0], g_flash[1], g_flash[2]);
        fullscreen();
    }
    glDisable(GL_BLEND);

    /* arma em primeira pessoa (tela virtual de 640x480, origem embaixo à esquerda,
     * centralizada na horizontal para telas mais largas). Entra antes do halo e do
     * pontilhado, como tudo no modo Voodoo. */
    if (g_nhud) {
        glUseProgram(g_prog_hud);
        glUniform1i(U(g_prog_hud, "uTex"), 0);
        glBindVertexArray(g_vao_empty);
        float vw = 480.0f * aspect, xoff = (vw - 640.0f) * 0.5f;
        for (int i = 0; i < g_nhud; i++) {
            const int id = g_hud[i].id;
            float x0 = g_hud[i].x + xoff, y0 = g_hud[i].y;
            float x1 = x0 + g_ov[id].w * g_hud[i].scale, y1 = y0 + g_ov[id].h * g_hud[i].scale;
            glUniform4f(U(g_prog_hud, "uRect"), x0 / vw * 2 - 1, y0 / 480.0f * 2 - 1, x1 / vw * 2 - 1, y1 / 480.0f * 2 - 1);
            glUniform3f(U(g_prog_hud, "uTint"), g_hud[i].tint[0], g_hud[i].tint[1], g_hud[i].tint[2]);
            glBindTexture(GL_TEXTURE_2D, g_ov[id].tex);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        }
        g_nhud = 0;
    }

    /* 2. halo: passa-alta em 1/4 e desfoque separável */
    glBindFramebuffer(GL_FRAMEBUFFER, g_bloom_a.fbo);
    glViewport(0, 0, g_bloom_a.w, g_bloom_a.h);
    glUseProgram(g_prog_bright);
    glBindTexture(GL_TEXTURE_2D, g_scene.color);
    glUniform1i(U(g_prog_bright, "uTex"), 0);
    glUniform2f(U(g_prog_bright, "uTexel"), 1.0f / g_bloom_a.w * 0.5f, 1.0f / g_bloom_a.h * 0.5f);
    glUniform1f(U(g_prog_bright, "uThresh"), cfg->bloom_thresh);
    fullscreen();
    glUseProgram(g_prog_blur);
    glUniform1i(U(g_prog_blur, "uTex"), 0);
    for (int it = 0; it < 2; it++) {
        glBindFramebuffer(GL_FRAMEBUFFER, g_bloom_b.fbo);
        glBindTexture(GL_TEXTURE_2D, g_bloom_a.color);
        glUniform2f(U(g_prog_blur, "uDir"), (1.0f + it) / g_bloom_a.w, 0);
        fullscreen();
        glBindFramebuffer(GL_FRAMEBUFFER, g_bloom_a.fbo);
        glBindTexture(GL_TEXTURE_2D, g_bloom_b.color);
        glUniform2f(U(g_prog_blur, "uDir"), 0, (1.0f + it) / g_bloom_a.h);
        fullscreen();
    }

    /* 3. resolução final: média 2x2, halo, RGB565 com Bayer 4x4 no modo Voodoo */
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
    glUseProgram(g_prog_resolve);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_scene.color);
    glActiveTexture(GL_TEXTURE0 + 1);
    glBindTexture(GL_TEXTURE_2D, g_bloom_a.color);
    glUniform1i(U(g_prog_resolve, "uScene"), 0);
    glUniform1i(U(g_prog_resolve, "uBloom"), 1);
    glUniform1f(U(g_prog_resolve, "uBloomAmt"), cfg->bloom);
    glUniform1i(U(g_prog_resolve, "uDither"), cfg->look == AO_LOOK_VOODOO);
    fullscreen();
    glActiveTexture(GL_TEXTURE0);
}

int ao_render_screenshot(const char *path, int w, int h)
{
    int stride = (w * 3 + 3) & ~3;
    uint8_t *px = malloc((size_t)w * h * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
    FILE *f = fopen(path, "wb");
    if (!f) {
        free(px);
        return -1;
    }
    uint32_t size = 54 + (uint32_t)stride * h;
    uint8_t hd[54] = {'B', 'M'};
    memcpy(hd + 2, &size, 4);
    uint32_t v = 54; memcpy(hd + 10, &v, 4);
    v = 40; memcpy(hd + 14, &v, 4);
    memcpy(hd + 18, &w, 4);
    memcpy(hd + 22, &h, 4);
    hd[26] = 1;
    hd[28] = 24;
    fwrite(hd, 1, 54, f);
    uint8_t *row = calloc(1, (size_t)stride);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const uint8_t *p = px + ((size_t)y * w + x) * 4;
            row[x * 3] = p[2];
            row[x * 3 + 1] = p[1];
            row[x * 3 + 2] = p[0];
        }
        fwrite(row, 1, (size_t)stride, f);
    }
    fclose(f);
    free(row);
    free(px);
    return 0;
}
