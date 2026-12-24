# Motor do jogo (parte do Claude)

Atualizado em 2026-12-24. Branch `claude/engine`.

A rede LAN Switch/PC é a parte do Codex ([plano](PROJECT-PLAN.md), [arquitetura](NETWORK-ARCHITECTURE.md)). Este documento cobre o motor do jogo: leitura dos dados originais, renderização com visual estilo 3dfx Voodoo e otimização para o hardware do Switch.

## Por que um motor novo

Aliens Online (Kesmai, 1998) não tem código-fonte publicado. O pacote tem só os executáveis Win32 (`aliens.exe`, motor interno chamado **Raze**) e os dados. O jogo só rodava conectado aos servidores GameStorm, que não existem mais. Portanto, o port é um motor novo que lê os arquivos originais do usuário em tempo de execução. Nenhum asset original entra no repositório: no Switch, os dados ficam no cartão SD.

## Formatos decodificados

Referência: `ALIENS 221` (versão 2.21). Os formatos foram confirmados por análise estática do `aliens.exe` (disassembly com `llvm-objdump`) e por renderização.

### Pacote de mapa `GRIDS/GRIDnn.PCK` ("MPAK")

```
"MPAK"  u16 count
count x { u8 name_len; char name[name_len]; u32 offset; u32 size }
dados sem compressão
```

Cada mapa tem cerca de 155 arquivos: `GRID.DAT`, `MISC.DAT`, `OBJECTS.DAT`, `WORLD.DAT`, `TRIGGER.DAT`, `SOUNDS.DAT`, `COLOR.DAT`, `MAP.PCX`/`ALIENMAP.PCX` (minimapas), `BACKGRND.PCX` (céu 512x512), `LIGHT/*.COL` e `TEXTURES/*.PCX`.
`GRIDnn.MPK` é a versão de download, com zlib. `GRID07` só existe como MPK e ainda não é lido.
Ferramenta: `tools/aopak.py list|extract`.

### `GRID.DAT`

- `u16 128, u16 128`.
- 16384 células de 38 bytes (19 int16), **por linhas**: `célula(y, x) = y*128 + x`. O jogo copia cada campo para uma matriz global separada (função em `0x4670b0`).
- Depois, 1000 registros de luz de 16 bytes: `i32 tipo, i32 x, i32 y, i32 z` (tipo 0 = vazio).
- 1 célula = 64 unidades do mundo. A posição do jogador `>> 6` dá a célula (código do elevador em `0x460640`).

| Campo | Tipo | Significado |
| --- | --- | --- |
| f0 | byte | textura de parede da sala |
| f1 | byte | textura do piso da sala |
| f2 | byte | textura do teto da sala |
| f3 | int16 | piso da sala (os pés do jogador são comparados com ele) |
| f4 | int16 | teto da sala; 32767 = céu aberto |
| f5 | int16 | piso do nível de cima (duto, telhado ou terreno elevado) |
| f6 | byte | forma do piso (relevo 8x8 por célula, tabela em `0x921480`), ainda não aplicada |
| f7 | int16 | em estudo |
| f8, f9 | byte | em estudo (f9 parece ligado a triggers) |
| f10 | byte | forma do teto/porta (mapa 64x64 em `0x8b2020`), ainda não aplicada |
| f11 | byte | textura de parede do nível de cima (muito usado como `duct`) |
| f12 | byte | textura do piso do nível de cima |
| f13 | byte | textura do teto do nível de cima |
| f14 | int16 | teto do nível de cima; 32767 = céu |
| f15 | int16 | deslocamento vertical da textura de parede (o elevador o move junto com o piso) |
| f16–f18 | byte | raros, em estudo |

**Modelo de célula.** Cada coluna tem até dois espaços de ar, a sala `[f3, f4]` e o nível de cima `[f5, f14]`. O resto é sólido. Uma célula `(0,0,0,0)` é parede infinita. O elevador (`TRIGGER.DAT`, `type=elevator`) move f3 ou f5 e arrasta f4/f5/f15. As paredes do motor saem da diferença entre os espaços de ar de células vizinhas.

### `MISC.DAT` (tamanho fixo de 81850 bytes)

Tabela de texturas no offset 22896, com 256 registros de 104 bytes. **O índice usado pelo GRID é o número do registro** (0 = sem textura, 1 = primeiro nome). Isso foi confirmado pelos índices 21/22 do `TRIGGER.DAT` (`buttoff`/`button`) e pelo uso de `duct` nas paredes do nível de cima.

```
+0   char nome[20]
+20  char quadros[4][10]   (PCX em TEXTURES/, animação)
+68  i32 ms por quadro
+76  i32 número de quadros
+88  i32 tabela de cor (índice do COLOR.DAT -> LIGHT/*.COL)
```

O início do arquivo (até 22896) tem registros de 80 bytes com segmentos `x1,y1,x2,y2` em unidades do mundo, ainda não interpretados.

### Texturas PCX

8 bits por pixel, RLE, paleta de 256 cores no fim. Magenta `(255,0,255)` = transparente. **Escala: 2 texels por unidade** (uma porta de 128x256 ocupa uma célula de 64 de largura e 128 de altura).

### `WORLD.DAT`

INI. `[droppointNN] startx/starty` (célula) e `starta` (graus, 0 = norte, sentido horário) são as descidas dos fuzileiros. Também tem geradores de monstros `[mongenNN]`/`[alienmongenNN]`, efeitos, regiões de som, `[light]` e `[map]`.

### Outros

- `LIGHT/*.COL`: 33 níveis x 256 cores de 16 bits (tabelas de sombreamento do renderizador por software). O motor usa as paletas PCX com luz na GPU.
- `TRAN555.TRA`: tabela de translucidez de 64 KB.

## Renderização

- Malha estática por textura, gerada na carga do mapa (`level.c`).
- Luz pré-calculada por vértice a partir das luzes do `GRID.DAT`, com sombras traçadas pela grade de células. Cada face é amostrada em passos de 16 unidades, e a malha é **adaptativa**: um retângulo vira um único quad quando a luz interna cabe na interpolação dos cantos (tolerância 5/255).
  - Mapa 00: 58 mil triângulos, contra 645 mil na grade cheia. Mapa 06: 65 mil, contra 1,7 milhão.
  - A imagem é a mesma (diferença média de 0,3/255) e a carga do mapa caiu de cerca de 4 s para 0,4 s no PC.
- Descarte por frustum em blocos de 16x16 células. Cada textura desenha só os blocos visíveis com `glMultiDrawArrays` (no GLES, um `glDrawArrays` por trecho).
- Resolução dinâmica para manter 60 fps, com teto de 2560 pixels internos:
  - mede o tempo do quadro em janelas de 0,5 s;
  - baixa o supersample quando passa de 17,4 ms;
  - sobe 0,05 quando sobra folga, sem voltar por 10 s ao nível que falhou.
- Primeiro teste no console (build 26bf0ba, supersample 2x fixo e malha cheia): 30 a 42 fps em 1280x720. Isso motivou as três otimizações acima.
- **Voodoo** (padrão), mesma receita aprovada no AvP: supersample 2x, mipmaps trilineares e anisotrópico, neblina por pixel de 20 a 80 m até 60%, halo (bloom 1/4 com desfoque separável, mais forte em luzes coloridas) e saída em RGB565 com Bayer 4x4.
- **Moderno**: igual, sem o pontilhado de 16 bits, com supersample 1x e halo mais suave.
- Céu: `BACKGRND.PCX` em projeção cilíndrica nas células com teto 32767.

## Som e armas

- `audio.c`: mixer próprio sobre SDL_audio, 48 kHz estéreo, 32 vozes, atenuação por distância e pan pelo ângulo do ouvinte.
  - Carga: reamostragem com `SDL_AudioStream` (sinc com janela) e passa-baixa de 4ª ordem em 45% da taxa original, que remove as imagens espectrais e o chiado dos 8 bits. Também remove o DC e aplica rampa de 2 ms no fim.
  - Mixer: interpolação Hermite cúbica (como o resampler "cubic" do OpenAL Soft do AvP), ganho 2D do AvP (96/128) e limitador só acima de 0,9.
  - Smart gun: chiado acima de 8 kHz caiu de −16,7 dB para −37,3 dB, e o pico de 1,37 (saturando) para 0,71. Medido com `--audiotest`.
  - `--audiotest <arma> <segundos> saida.wav` grava o mixer sem abrir o dispositivo.
- `weapon.c`: pulse rifle M41A (11 tiros/s), smart gun M56 (13 tiros/s) e lança-chamas M240 (jato de partículas que sobe, bate na parede e vira fumaça). Os tiros são rastreados pela grade (`ao_trace`), com traçantes, faíscas e poeira no impacto, além do clarão do cano.
- **Os sons dessas três armas são os do AvP (1999)**, a pedido do usuário. Os originais do Aliens Online foram descartados. `tools/avp_sounds.py` extrai do `fastfile/common.ffl` do AvP do usuário 10 sons para `<dados>/avp_sounds/`:
  - pulse rifle: `pulse_start`, `pulse_loop`, `pulse_end` e `pulse_empty`;
  - smart gun: `smart1` a `smart3`;
  - lança-chamas: `flame_start`, `flame_loop` e `flame_end`.

  O padrão é o do AvP: o início e o laço tocam enquanto o gatilho está apertado, e o fim toca ao soltar. A smart gun segue o `psndproj.c` do AvP: um canal só (o próximo disparo espera o anterior acabar), nunca repete o mesmo dos três em seguida e varia a altura em ±1 semitom. Os `.wav` não vão para o git, só para o cartão.

```powershell
py -I tools\avp_sounds.py <avp>\switch\src\avp\psndproj.h <avp>\fastfile\common.ffl "<ALIENS 221>\avp_sounds"
```

- Os sons originais (`SOUNDS/*.KDT`, cabeçalho "KSDT", contagem u16 e tabela de offsets u32, amostras comprimidas em 4 bits) ainda não foram decodificados.

## Plataformas

| | PC (Windows) | Switch |
| --- | --- | --- |
| Compilador | llvm-mingw, x86_64 | devkitA64 GCC 16.1, `-O3 -march=armv8-a+crc+crypto -mtune=cortex-a57`, LTO |
| Vídeo | SDL2 + OpenGL 3.3 core (Mesa D3D12 no Windows ARM64) | SDL2 + Mesa/nouveau, GL 3.3 core, com reserva GLES 3.0 |
| Dados | `--data "C:\...\ALIENS 221"` | `sdmc:/switch/aliens/data/` |
| Log | `aliens_log.txt` | `sdmc:/switch/aliens/aliens_log.txt` (fps a cada 5 s) |

### Compilar

```bash
# PC (ferramentas em C:\dev\tools: llvm-mingw, SDL2 mingw, Mesa mingw)
cd engine && make -f Makefile.pc
# Switch
bash -lc "export DEVKITPRO=/opt/devkitpro; cd engine && make -f Makefile.switch"
```

No Windows ARM64 use `GALLIUM_DRIVER=d3d12`. O llvmpipe do Mesa gera instruções FMA que o emulador x64 não aceita.

### Testar

- `tools/shots.ps1 -Data ... -Out pasta -Map N -Cams "x,y,z,yaw,pitch","spawn,90"` gera capturas com o renderizador real e monta uma folha PNG.
- `--fire <arma 0-2> <segundos>` junto com `--shot` segura o gatilho antes da captura (teste dos efeitos).
- `AO_FULLBRIGHT=1` desliga a luz para conferir a geometria. `--nofog` e `--fov` ajudam na vista de cima.
- `tools/deploy-switch.ps1 -Data ...` copia o `.nro` e os dados para o cartão "SWITCH SD", guarda o build e o log anteriores e confere o hash.

### Controles

| Ação | Switch | PC |
| --- | --- | --- |
| Andar / olhar | analógicos | WASD + mouse ou setas |
| Atirar | ZR | botão esquerdo / Ctrl |
| Trocar de arma | L / R | 1, 2, 3 ou roda do mouse |
| Correr | ZL | Shift |
| Pular | B | Espaço |
| Agachar (dutos) | clicar no L | C |
| Voodoo/Moderno | Y | F1 |
| Voo livre | X (ZR/ZL sobem/descem) | N (E/Q) |
| Mapa anterior/próximo | direcional ◀ / ▶ | PgDn / PgUp |
| Gravar posição no log | − | P |
| Sair | + | Esc |

## Estado e próximos passos

Feito: leitura do MPAK, GRID, MISC, PCX e WORLD; os 7 mapas PCK renderizam; spawn nas descidas; colisão com os dois níveis; build PC e Switch; áudio e as três armas do fuzileiro com os sons do AvP.

Próximos passos:
1. Primeiro teste no console: fps no portátil e na base, e o visual Voodoo.
2. Portas e elevadores do `TRIGGER.DAT`; formas de piso/teto (f6/f10), que o terreno do GRID05 usa.
3. Objetos do `OBJECTS.DAT` (barris, caixas, luminárias) e sprites/modelos dos personagens (`IMAGES/*.CIM`).
4. Cor das luzes por tipo, coronas e halos vermelho/verde nas luzes de alerta.
5. Demais sons (`SOUNDS/*.KDT`) e música. As armas já usam os sons do AvP.
6. GRID07 (`.MPK` com zlib).
7. Integração com o protocolo de rede do Codex (fase 3 do plano).
