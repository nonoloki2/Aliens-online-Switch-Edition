# Relay Station

Fase original de prova para o ciclo single-player no Switch. O jogador reativa dois relés e retorna à saída. Há paredes, uma área eletrificada, vitória, derrota e reinício. A tela usa o console do libnx e funciona offline.

## Compilar

No terminal devkitPro MSYS2, a partir da raiz do repositório:

```sh
export DEVKITPRO=/opt/devkitpro DEVKITA64=/opt/devkitpro/devkitA64
export PATH="$DEVKITA64/bin:$DEVKITPRO/tools/bin:/usr/bin:$PATH"
make -C single-player
```

Abra `single-player/build/relay-station.nro` no ambiente homebrew de teste. Use o direcional para mover, **X** para reiniciar e **+** para sair. Colete os dois `R`, evite `^` e alcance a saída `E`.

## Aceite no Switch

1. Confira se as paredes bloqueiam o movimento e se a saída continua fechada antes dos relés.
2. Colete os dois relés, confirme o contador em `2 / 2` e entre na saída. A tela deve confirmar a vitória.
3. Reinicie com **X** e entre no piso eletrificado. A tela deve confirmar a derrota. Reinicie e confirme que os dois relés voltaram.
4. Pressione **+** para retornar ao ambiente homebrew.

`mission.c` contém estado e regras em C, e `main.c` adapta o direcional e a tela do Switch. O executável serve para validar o ciclo solo enquanto o motor separado evolui.
