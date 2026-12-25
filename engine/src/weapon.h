#ifndef AO_WEAPON_H
#define AO_WEAPON_H

#include "level.h"
#include "render.h"

/* Armas do fuzileiro. Os sons de disparo do pulse rifle, smart gun e lança-chamas
 * vêm do AvP (1999) do usuário, extraídos por tools/avp_sounds.py para
 * <dados>/avp_sounds/ — os originais do Aliens Online foram descartados a pedido. */

typedef enum { AO_WPN_PULSE = 0, AO_WPN_SMART, AO_WPN_FLAME, AO_WPN_COUNT } AoWeaponId;

void ao_weapons_init(void);
void ao_weapons_select(int id);
void ao_weapons_cycle(int dir);
int ao_weapons_current(void);
const char *ao_weapons_name(int id);

/* Um quadro: eye = olho (x, y, z), yaw/pitch da câmera, trigger = gatilho apertado.
 * Preenche partículas para o renderizador e devolve quantas. */
int ao_weapons_update(const AoLevel *lv, const float *eye, float yaw, float pitch, int trigger, float dt,
                      AoParticle *out, int max);

/* Afinação por arma, em semitons (direcional ▲/▼ no jogo). Fica gravada em path
 * e é relida no início, para o usuário comparar com o AvP no ouvido. */
void ao_weapons_tune_load(const char *path);
void ao_weapons_tune(int dir, const char *path);

/* Grito de morte do alien (som do usuário em <dados>/avp_sounds/alien_death.wav),
 * posicional. Para ser chamado pela IA/rede quando um alien morrer. */
void ao_sfx_alien_death(const float *pos);

/* Parar laços ao trocar de mapa/sair. */
void ao_weapons_stop(void);

#endif
