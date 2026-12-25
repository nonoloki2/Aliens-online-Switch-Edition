#ifndef AO_WEAPON_H
#define AO_WEAPON_H

#include "level.h"
#include "render.h"

/* Armas do fuzileiro. Os sons de disparo do pulse rifle, smart gun e lança-chamas
 * vêm do AvP (1999) do usuário, extraídos por tools/avp_sounds.py para
 * <dados>/avp_sounds/ — os originais do Aliens Online foram descartados a pedido. */

/* A shotgun usa as imagens e os sons do Alien Trilogy (PC) do usuário, extraídos
 * por tools/alien_trilogy.py para <dados>/alien_trilogy/. */
typedef enum { AO_WPN_PULSE = 0, AO_WPN_SMART, AO_WPN_FLAME, AO_WPN_SHOTGUN, AO_WPN_COUNT } AoWeaponId;

void ao_weapons_init(void);
void ao_weapons_select(int id);
void ao_weapons_cycle(int dir);
int ao_weapons_current(void);
const char *ao_weapons_name(int id);

/* Um quadro: eye = olho (x, y, z), yaw/pitch da câmera, trigger = gatilho apertado.
 * Preenche partículas para o renderizador e devolve quantas. */
int ao_weapons_update(const AoLevel *lv, const float *eye, float yaw, float pitch, int trigger, float dt,
                      AoParticle *out, int max);

/* Arma em primeira pessoa (imagens de <dados>/OVERLAYS). init_view depois de
 * ao_render_init; draw a cada quadro antes de ao_render_frame. moving = 0..1. */
void ao_weapons_init_view(void);
void ao_weapons_draw(float moving, float t);

/* Grito de morte do alien (som do usuário em <dados>/avp_sounds/alien_death.wav),
 * posicional. Para ser chamado pela IA/rede quando um alien morrer. */
void ao_sfx_alien_death(const float *pos);

/* Parar laços ao trocar de mapa/sair. */
void ao_weapons_stop(void);

#endif
