/* Aliens Online: Switch Edition — motor novo que lê os dados originais do jogo.
 * PC (Windows) e Nintendo Switch (homebrew, libnx) compartilham este arquivo. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "SDL.h"
#include "audio.h"
#include "data.h"
#include "gl.h"
#include "level.h"
#include "render.h"
#include "weapon.h"

#ifdef __SWITCH__
#include <switch.h>
#define AO_DATA_DEFAULT "sdmc:/switch/aliens/data"
#define AO_LOG_PATH "sdmc:/switch/aliens/aliens_log.txt"
#define AO_TUNE_PATH "sdmc:/switch/aliens/afinacao.txt"
#else
#define AO_DATA_DEFAULT "data"
#define AO_LOG_PATH "aliens_log.txt"
#define AO_TUNE_PATH "afinacao.txt"
#endif

#define EYE_H 52.0f      /* olho do fuzileiro acima dos pés */
#define BODY_H 60.0f     /* altura mínima de passagem em pé */
#define CROUCH_H 34.0f   /* agachado (dutos) */
#define STEP_H 26.0f
#define RADIUS 12.0f

static AoLevel g_level;
static AoCamera g_cam;
static AoRenderCfg g_cfg;
static float g_feet[3];
static float g_vz;
static int g_noclip, g_crouch, g_onground;
static AoParticle g_particles[2048];

static void *gl_proc(const char *n) { return SDL_GL_GetProcAddress(n); }

/* --audiotest <arma> <segundos> <saida.wav>: segura o gatilho 1,5 s, solta, e grava o mixer */
static float g_at_time;
static void audiotest_tick(float dt)
{
    static const float eye[3] = {0, 0, 0};
    g_at_time += dt;
    ao_weapons_update(&g_level, eye, 0, 0, g_at_time > 0.1f && g_at_time < 1.6f, dt, g_particles, 2048);
}

static int count_maps(int *list)
{
    int n = 0;
    for (int i = 0; i < 16; i++) {
        char p[600];
        snprintf(p, sizeof(p), "%s/GRIDS/GRID%02d.PCK", g_datadir, i);
        FILE *f = fopen(p, "rb");
        if (f) {
            fclose(f);
            list[n++] = i;
        }
    }
    return n;
}

static int load_map(int num)
{
    AoLevel *nl = malloc(sizeof(AoLevel));
    unsigned t0 = SDL_GetTicks();
    if (ao_level_load(nl, num) != 0) {
        free(nl);
        return -1;
    }
    ao_level_free(&g_level);
    memcpy(&g_level, nl, sizeof(AoLevel));
    free(nl);
    ao_weapons_stop();
    ao_render_load_level(&g_level);
    g_feet[0] = g_level.spawn[0];
    g_feet[1] = g_level.spawn[1];
    g_feet[2] = g_level.spawn[2];
    g_cam.yaw = g_level.spawn_yaw * 3.14159265f / 180.0f;
    g_cam.pitch = 0;
    g_vz = 0;
    ao_log("mapa %02d carregado em %u ms", num, SDL_GetTicks() - t0);
    return 0;
}

/* Corpo cabe na posição (x,y) com pés em z? Devolve o piso encontrado. */
static int fits(float x, float y, float z, float height, float *floor_out)
{
    float best = -1e9f;
    for (int k = 0; k < 4; k++) {
        float px = x + ((k & 1) ? RADIUS : -RADIUS), py = y + ((k & 2) ? RADIUS : -RADIUS);
        float c;
        float f = ao_floor_at(&g_level, px, py, z, &c);
        if (f < -1e8f || f > z + STEP_H || c - (f > z ? f : z) < height)
            return 0;
        if (f > best)
            best = f;
    }
    if (floor_out)
        *floor_out = best;
    return 1;
}

static void move_player(float fwd, float side, float up, float dt, int run)
{
    float speed = (run ? 330.0f : 190.0f) * (g_crouch ? 0.5f : 1.0f);
    float cy = cosf(g_cam.yaw), sy = sinf(g_cam.yaw);
    float dx = (cy * fwd - sy * side) * speed * dt;
    float dy = (sy * fwd + cy * side) * speed * dt;
    if (g_noclip) {
        float cp = cosf(g_cam.pitch), sp = sinf(g_cam.pitch);
        g_feet[0] += (cy * cp * fwd - sy * side) * speed * 2 * dt;
        g_feet[1] += (sy * cp * fwd + cy * side) * speed * 2 * dt;
        g_feet[2] += (sp * fwd + up) * speed * 2 * dt;
        return;
    }
    float h = g_crouch ? CROUCH_H : BODY_H;
    float fl;
    if (fits(g_feet[0] + dx, g_feet[1], g_feet[2], h, &fl))
        g_feet[0] += dx;
    if (fits(g_feet[0], g_feet[1] + dy, g_feet[2], h, &fl))
        g_feet[1] += dy;
    float c;
    float f = ao_floor_at(&g_level, g_feet[0], g_feet[1], g_feet[2], &c);
    if (f < -1e8f) {
        /* preso em sólido (ex.: elevador): sobe até o próximo espaço */
        g_feet[2] += 4;
        return;
    }
    if (up > 0 && g_onground) {
        g_vz = 300.0f;
        g_onground = 0;
    }
    g_vz -= 900.0f * dt;
    g_feet[2] += g_vz * dt;
    if (g_feet[2] <= f) {
        /* degraus sobem suavemente */
        g_feet[2] = (f - g_feet[2] > 2.0f) ? g_feet[2] + (f - g_feet[2]) * fminf(1.0f, dt * 18.0f) + 0.5f : f;
        if (g_feet[2] > f)
            g_feet[2] = f;
        g_vz = 0;
        g_onground = 1;
    }
    if (g_feet[2] + h > c) {
        g_feet[2] = c - h;
        if (g_vz > 0)
            g_vz = 0;
    }
}

static float deadzone(int v)
{
    float f = v / 32767.0f;
    if (fabsf(f) < 0.15f)
        return 0;
    return (f - (f > 0 ? 0.15f : -0.15f)) / 0.85f;
}

int main(int argc, char **argv)
{
    const char *shot = NULL, *shotcam = NULL;
    int map = 0, win_w = 1280, win_h = 720, nofog = 0;
    float fov = 60.0f, fire_secs = 0;
    int fire_wpn = -1;
    AoLook look = AO_LOOK_VOODOO;
    snprintf(g_datadir, sizeof(g_datadir), "%s", AO_DATA_DEFAULT);
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--data") && i + 1 < argc) snprintf(g_datadir, sizeof(g_datadir), "%s", argv[++i]);
        else if (!strcmp(argv[i], "--map") && i + 1 < argc) map = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--shot") && i + 2 < argc) { shotcam = argv[++i]; shot = argv[++i]; }
        else if (!strcmp(argv[i], "--modern")) look = AO_LOOK_MODERN;
        else if (!strcmp(argv[i], "--nofog")) nofog = 1;
        else if (!strcmp(argv[i], "--fov") && i + 1 < argc) fov = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "--size") && i + 1 < argc) sscanf(argv[++i], "%dx%d", &win_w, &win_h);
        else if (!strcmp(argv[i], "--audiotest") && i + 3 < argc) {
            snprintf(g_datadir, sizeof(g_datadir), "%s", AO_DATA_DEFAULT);
            for (int j = 1; j < argc; j++)
                if (!strcmp(argv[j], "--data") && j + 1 < argc) snprintf(g_datadir, sizeof(g_datadir), "%s", argv[j + 1]);
            ao_log_open(AO_LOG_PATH);
            SDL_Init(0);
            ao_weapons_init();
            ao_weapons_select(atoi(argv[i + 1]));
            ao_weapons_update(&g_level, (float[3]){0, 0, 0}, 0, 0, 0, 0.5f, g_particles, 2048);
            int r = ao_audio_record(argv[i + 3], (float)atof(argv[i + 2]), audiotest_tick);
            ao_log("audiotest arma %s -> %s (%d)", argv[i + 1], argv[i + 3], r);
            return r;
        }
        else if (!strcmp(argv[i], "--fire") && i + 2 < argc) { fire_wpn = atoi(argv[++i]); fire_secs = (float)atof(argv[++i]); }
    }
    ao_log_open(AO_LOG_PATH);
    ao_log("Aliens Online Switch Edition — motor %s %s", __DATE__, __TIME__);
    ao_log("dados: %s", g_datadir);

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER) < 0) {
        ao_log("SDL_Init: %s", SDL_GetError());
        return 1;
    }
    int gles = 0;
    SDL_Window *win = NULL;
    SDL_GLContext ctx = NULL;
    for (int attempt = 0; attempt < 2 && !ctx; attempt++) {
        gles = attempt == 1;
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, gles ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, gles ? 0 : 3);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
        if (win)
            SDL_DestroyWindow(win);
        win = SDL_CreateWindow("Aliens Online — Switch Edition", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, win_w, win_h,
                               SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | (shot ? SDL_WINDOW_HIDDEN : 0));
        if (win)
            ctx = SDL_GL_CreateContext(win);
        if (!ctx)
            ao_log("contexto GL %s falhou: %s", gles ? "ES 3.0" : "3.3 core", SDL_GetError());
    }
    if (!ctx)
        return 1;
    const char *missing = NULL;
    if (aogl_load(gl_proc, &missing) != 0) {
        ao_log("função GL ausente: %s", missing);
        return 1;
    }
    SDL_GL_SetSwapInterval(1);
    ao_render_init(gles);
    ao_render_cfg_default(&g_cfg, look);

    int maps[16];
    int nmaps = count_maps(maps);
    if (!nmaps) {
        ao_log("nenhum GRIDS/GRIDnn.PCK em %s", g_datadir);
        return 1;
    }
    int mi = 0;
    for (int i = 0; i < nmaps; i++)
        if (maps[i] == map)
            mi = i;
    if (load_map(maps[mi]) != 0)
        return 1;
    g_cam.fov = fov;
    if (nofog)
        g_cfg.fog_max = 0;

    if (shot) {
        /* modo de teste: "x,y,z,yaw_graus,pitch_graus" -> BMP */
        float x, y, z, yaw, pitch;
        if (sscanf(shotcam, "%f,%f,%f,%f,%f", &x, &y, &z, &yaw, &pitch) == 5) {
            g_cam.pos[0] = x; g_cam.pos[1] = y; g_cam.pos[2] = z;
            g_cam.yaw = yaw * 3.14159265f / 180.0f;
            g_cam.pitch = pitch * 3.14159265f / 180.0f;
        } else {
            /* "spawn" ou "spawn,<graus a somar ao ângulo de partida>" */
            float extra = 0;
            sscanf(shotcam, "spawn,%f", &extra);
            g_cam.yaw += extra * 3.14159265f / 180.0f;
            g_cam.pos[0] = g_feet[0]; g_cam.pos[1] = g_feet[1]; g_cam.pos[2] = g_feet[2] + EYE_H;
        }
        int w, h;
        SDL_GL_GetDrawableSize(win, &w, &h);
        if (fire_wpn >= 0) {
            /* teste: segura o gatilho por fire_secs (60 Hz) antes da captura */
            ao_audio_init();
            ao_weapons_init();
            ao_weapons_select(fire_wpn);
            int steps = (int)(fire_secs * 60.0f), np = 0;
            for (int s = 0; s <= steps; s++)
                np = ao_weapons_update(&g_level, g_cam.pos, g_cam.yaw, g_cam.pitch, s > 15, 1.0f / 60.0f, g_particles,
                                       (int)(sizeof(g_particles) / sizeof(g_particles[0])));
            ao_render_particles(g_particles, np);
            ao_log("teste de disparo: %s, %d partículas", ao_weapons_name(fire_wpn), np);
        }
        ao_render_frame(&g_level, &g_cam, &g_cfg, w, h, 0);
        ao_render_screenshot(shot, w, h);
        ao_log("captura %dx%d em %s (cam %.0f,%.0f,%.0f), %d triângulos visíveis", w, h, shot, g_cam.pos[0], g_cam.pos[1], g_cam.pos[2],
               ao_render_stat_tris());
        SDL_Quit();
        return 0;
    }

    ao_audio_init();
    ao_weapons_init();
    ao_weapons_tune_load(AO_TUNE_PATH);

    SDL_GameController *pad = NULL;
    for (int i = 0; i < SDL_NumJoysticks(); i++)
        if (SDL_IsGameController(i) && !pad)
            pad = SDL_GameControllerOpen(i);
#ifndef __SWITCH__
    SDL_SetRelativeMouseMode(SDL_TRUE);
#endif
    unsigned last = SDL_GetTicks(), fps_t = last;
    int frames = 0, running = 1, shotn = 0;
    while (running) {
        SDL_Event e;
        int jump = 0, mouse_fire = (SDL_GetMouseState(NULL, NULL) & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT)
                running = 0;
            else if (e.type == SDL_CONTROLLERDEVICEADDED && !pad)
                pad = SDL_GameControllerOpen(e.cdevice.which);
            else if (e.type == SDL_MOUSEMOTION) {
                g_cam.yaw += e.motion.xrel * 0.0025f;
                g_cam.pitch -= e.motion.yrel * 0.0025f;
            } else if (e.type == SDL_MOUSEWHEEL) {
                ao_weapons_cycle(e.wheel.y > 0 ? -1 : 1);
            } else if (e.type == SDL_KEYDOWN || e.type == SDL_CONTROLLERBUTTONDOWN) {
                int k = e.type == SDL_KEYDOWN ? e.key.keysym.sym : -1;
                int b = e.type == SDL_CONTROLLERBUTTONDOWN ? e.cbutton.button : -1;
                if (k == SDLK_ESCAPE || b == SDL_CONTROLLER_BUTTON_START)
                    running = 0;
                if (k == SDLK_F1 || b == SDL_CONTROLLER_BUTTON_Y) {
                    AoLook nl = g_cfg.look == AO_LOOK_VOODOO ? AO_LOOK_MODERN : AO_LOOK_VOODOO;
                    ao_render_cfg_default(&g_cfg, nl);
                    ao_log("visual: %s", nl == AO_LOOK_VOODOO ? "Voodoo" : "Moderno");
                }
                if (k == SDLK_n || b == SDL_CONTROLLER_BUTTON_X) {
                    g_noclip = !g_noclip;
                    ao_log("noclip %d", g_noclip);
                }
                if (k == SDLK_SPACE || b == SDL_CONTROLLER_BUTTON_B)
                    jump = 1;
                if (k == SDLK_c || b == SDL_CONTROLLER_BUTTON_LEFTSTICK)
                    g_crouch = !g_crouch;
                if (b == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)
                    ao_weapons_cycle(1);
                if (b == SDL_CONTROLLER_BUTTON_LEFTSHOULDER)
                    ao_weapons_cycle(-1);
                if (k >= SDLK_1 && k <= SDLK_3)
                    ao_weapons_select(k - SDLK_1);
                /* afinação do som da arma atual, para comparar com o AvP no ouvido */
                if (k == SDLK_EQUALS || b == SDL_CONTROLLER_BUTTON_DPAD_UP)
                    ao_weapons_tune(1, AO_TUNE_PATH);
                if (k == SDLK_MINUS || b == SDL_CONTROLLER_BUTTON_DPAD_DOWN)
                    ao_weapons_tune(-1, AO_TUNE_PATH);
                if (k == SDLK_PAGEUP || b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) {
                    mi = (mi + 1) % nmaps;
                    load_map(maps[mi]);
                }
                if (k == SDLK_PAGEDOWN || b == SDL_CONTROLLER_BUTTON_DPAD_LEFT) {
                    mi = (mi + nmaps - 1) % nmaps;
                    load_map(maps[mi]);
                }
                if (k == SDLK_p || b == SDL_CONTROLLER_BUTTON_BACK)
                    ao_log("posição %.0f,%.0f,%.0f yaw %.0f pitch %.0f (mapa %02d)", g_cam.pos[0], g_cam.pos[1], g_cam.pos[2],
                           g_cam.yaw * 180 / 3.14159265f, g_cam.pitch * 180 / 3.14159265f, maps[mi]);
                if (k == SDLK_F12) {
                    char p[64];
                    snprintf(p, sizeof(p), "shot%02d.bmp", shotn++);
                    int w, h;
                    SDL_GL_GetDrawableSize(win, &w, &h);
                    ao_render_screenshot(p, w, h);
                }
            }
        }
        unsigned now = SDL_GetTicks();
        float dt = (now - last) / 1000.0f;
        float raw_dt = dt;
        last = now;
        if (dt > 0.05f)
            dt = 0.05f;

        const Uint8 *ks = SDL_GetKeyboardState(NULL);
        float fwd = (ks[SDL_SCANCODE_W] ? 1.0f : 0.0f) - (ks[SDL_SCANCODE_S] ? 1.0f : 0.0f);
        float side = (ks[SDL_SCANCODE_D] ? 1.0f : 0.0f) - (ks[SDL_SCANCODE_A] ? 1.0f : 0.0f);
        float up = (ks[SDL_SCANCODE_E] ? 1.0f : 0.0f) - (ks[SDL_SCANCODE_Q] ? 1.0f : 0.0f);
        int run = ks[SDL_SCANCODE_LSHIFT];
        int fire = mouse_fire || ks[SDL_SCANCODE_LCTRL];
        g_cam.yaw += ((ks[SDL_SCANCODE_RIGHT] ? 1.0f : 0.0f) - (ks[SDL_SCANCODE_LEFT] ? 1.0f : 0.0f)) * 2.2f * dt;
        g_cam.pitch += ((ks[SDL_SCANCODE_UP] ? 1.0f : 0.0f) - (ks[SDL_SCANCODE_DOWN] ? 1.0f : 0.0f)) * 1.6f * dt;
        if (pad) {
            fwd -= deadzone(SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY));
            side += deadzone(SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX));
            g_cam.yaw += deadzone(SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_RIGHTX)) * 2.6f * dt;
            g_cam.pitch -= deadzone(SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_RIGHTY)) * 1.9f * dt;
            float zr = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) / 32767.0f;
            float zl = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) / 32767.0f;
            if (g_noclip)
                up += zr - zl;
            else {
                fire |= zr > 0.4f;
                run |= zl > 0.5f;
            }
        }
        if (jump)
            up = 1.0f;
        if (g_cam.pitch > 1.45f) g_cam.pitch = 1.45f;
        if (g_cam.pitch < -1.45f) g_cam.pitch = -1.45f;
        float len = sqrtf(fwd * fwd + side * side);
        if (len > 1.0f) {
            fwd /= len;
            side /= len;
        }
        move_player(fwd, side, up, dt, run);
        g_cam.pos[0] = g_feet[0];
        g_cam.pos[1] = g_feet[1];
        g_cam.pos[2] = g_feet[2] + (g_noclip ? 0 : (g_crouch ? CROUCH_H - 8 : EYE_H));

        ao_audio_listener(g_cam.pos, g_cam.yaw);
        int np = ao_weapons_update(&g_level, g_cam.pos, g_cam.yaw, g_cam.pitch, fire && !g_noclip, dt, g_particles,
                                   (int)(sizeof(g_particles) / sizeof(g_particles[0])));
        ao_render_particles(g_particles, np);

        int w, h;
        SDL_GL_GetDrawableSize(win, &w, &h);
        AoRenderCfg cfg = g_cfg;
        /* Resolução dinâmica para manter 60 fps: mede o tempo médio do quadro em janelas de
         * 0,5 s; baixa o supersample quando passa de 17,4 ms, sobe devagar quando fica em 60
         * e não volta ao nível que já falhou por 10 s. Teto de 2560 pixels internos. */
        {
            static float dyn = 0, fail_at = 99, acc = 0;
            static int nfr = 0, good = 0;
            static unsigned fail_t = 0;
            float maxss = cfg.supersample;
            if (w * maxss > 2560.0f)
                maxss = 2560.0f / w;
            if (maxss < 1.0f)
                maxss = 1.0f;
            if (dyn <= 0 || dyn > maxss)
                dyn = maxss;
            acc += raw_dt;
            nfr++;
            if (acc >= 0.5f) {
                float avg = acc / nfr * 1000.0f;
                if (avg > 17.4f && dyn > 1.0f) {
                    fail_at = dyn;
                    fail_t = now;
                    dyn -= avg > 22.0f ? 0.25f : 0.1f;
                    if (dyn < 1.0f)
                        dyn = 1.0f;
                    good = 0;
                } else if (avg < 17.0f && ++good >= 4) {
                    float lim = (now - fail_t < 10000) ? fail_at - 0.1f : maxss;
                    if (dyn + 0.05f <= lim)
                        dyn += 0.05f;
                    good = 0;
                }
                acc = 0;
                nfr = 0;
            }
            cfg.supersample = dyn;
        }
        ao_render_frame(&g_level, &g_cam, &cfg, w, h, now);
        SDL_GL_SwapWindow(win);
        frames++;
        if (now - fps_t >= 5000) {
            ao_log("fps %.1f (%dx%d, supersample %.2f, %d mil triângulos)", frames * 1000.0f / (now - fps_t), w, h, cfg.supersample,
                   ao_render_stat_tris() / 1000);
            frames = 0;
            fps_t = now;
        }
    }
    ao_weapons_stop();
    ao_audio_shutdown();
    SDL_Quit();
    return 0;
}
