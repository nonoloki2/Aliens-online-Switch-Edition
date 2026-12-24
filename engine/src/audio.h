#ifndef AO_AUDIO_H
#define AO_AUDIO_H

/* Mixer próprio sobre SDL_audio: 48 kHz estéreo, 32 vozes, som posicional simples
 * (atenuação por distância e pan pelo ângulo em relação ao ouvinte). */

typedef struct AoSound AoSound;

int ao_audio_init(void);
void ao_audio_shutdown(void);

/* Carrega um WAV (PCM 8/16 bits, mono/estéreo, qualquer taxa). NULL se não existir. */
AoSound *ao_sound_load(const char *path);
/* Mesmo, para som que vai tocar em laço: processado como sinal periódico, sem emenda. */
AoSound *ao_sound_load_loop(const char *path);
/* Modo "como o AvP" (OpenAL Soft): taxa original, reamostragem cúbica no mixer, sem filtro. */
AoSound *ao_sound_load_avp(const char *path, int loop);
void ao_sound_free(AoSound *s);
float ao_sound_seconds(const AoSound *s);

enum { AO_SND_LOOP = 1 };

/* Toca um som. pos = NULL para som "na cabeça" do jogador (armas).
 * rate = 1.0 na altura gravada. Devolve um identificador (0 = falhou). */
int ao_sound_play(AoSound *s, int flags, float volume, float rate, const float *pos);
void ao_sound_stop(int handle);
int ao_sound_playing(int handle);
void ao_sound_set_pos(int handle, const float *pos);
void ao_sound_set_rate(int handle, float rate);

/* Ouvinte: posição (x, y do mapa, z altura) e yaw da câmera. Chamar a cada quadro. */
void ao_audio_listener(const float *pos, float yaw);

/* Teste offline: grava o mixer em WAV; tick(dt) é chamado a cada 1/60 s. */
int ao_audio_record(const char *path, float seconds, void (*tick)(float dt));

#endif
