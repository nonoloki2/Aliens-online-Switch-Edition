# Relay Station

Campanha original de prova para o ciclo single-player no Switch. O jogador reativa os relés e chega à saída em quatro áreas, Control Room, Battery Hall, Storm Array e Power Exchange. O primeiro relé abre os portões da área e a saída exige todos os relés. Piso eletrificado causa dano e medkits recuperam vida. A tela usa o console do libnx e funciona offline.

## Compilar

No terminal devkitPro MSYS2, a partir da raiz do repositório:

```sh
export DEVKITPRO=/opt/devkitpro DEVKITA64=/opt/devkitpro/devkitA64
export PATH="$DEVKITA64/bin:$DEVKITPRO/tools/bin:/usr/bin:$PATH"
make -C single-player
```

Abra `single-player/build/relay-station.nro` no ambiente homebrew de teste. Use o direcional para mover, **B** para pausar ou retomar, **X** para reiniciar a área e **+** para sair. Colete os `R`, evite `^` e alcance a saída `E`. Use **A** para avançar após concluir uma área. Ao terminar a campanha, **Y** inicia outra.

Ao avançar com **A**, o jogo salva o começo da próxima área e o total de movimentos já concluídos em `sdmc:/switch/relay-station/`. Ao reabrir, o jogo retoma nesse ponto com vida cheia e a área intacta. Os movimentos dentro da área ficam na sessão atual. **Y**, na tela final, salva o começo de uma nova campanha.

O jogo alterna entre dois arquivos de checkpoint e usa o mais recente que passar na validação. Se não conseguir gravar no cartão, exibe uma mensagem e a sessão pode continuar.

Em Power Exchange, a grade alterna dois turnos seguros e dois energizados. A tela indica a fase atual e a do próximo turno, que define o dano ao pisar na grade. **ZL** espera um turno sem somar um movimento. Apertar **A** sobre o terminal `T` desliga a grade até reiniciar a área.

## Aceite no Switch

1. Confira se as paredes bloqueiam o movimento e se a saída continua fechada antes dos relés.
2. Colete os dois relés, entre na saída e pressione **A** para avançar. Em Battery Hall, confira se o portão abre com o primeiro relé.
3. Entre no piso eletrificado e confira o indicador de vida. Use um medkit com vida abaixo do máximo. Se a vida zerar, pressione **X** para repetir a área.
4. Pause com **B** e confirme que o direcional não move o jogador. Retome com **B**.
5. Conclua Storm Array, avance e teste a grade em Power Exchange. Espere em piso seguro com **ZL**, cruze quando o próximo turno estiver seguro e desligue a grade no terminal. Conclua a área, confira o total de movimentos, reinicie a campanha com **Y** e saia com **+**.
6. Avance para Battery Hall com **A** e confirme que o checkpoint foi salvo. Faça alguns movimentos, saia com **+** e reabra o NRO. Confirme que começa em Battery Hall, com zero movimentos na área e vida cheia.

## Verificações no PC

O executável de testes chama a mesma lógica C usada pelo NRO. São 50 verificações de movimento e pausa, itens e dano, e uma campanha completa com reinício e progressão. Em um Windows com Clang nativo no PATH, rode a partir da raiz:

```powershell
New-Item -ItemType Directory -Force single-player/build | Out-Null
clang -std=c17 -Wall -Wextra -Werror single-player/mission.c single-player/tests/mission_test.c -o single-player/build/mission-test.exe
./single-player/build/mission-test.exe
```

Rode também as 50 verificações de Power Exchange. Elas cobrem tempo da grade, dano, terminal, pausa e o percurso inteiro até a saída.

```powershell
clang -std=c17 -Wall -Wextra -Werror single-player/mission.c single-player/tests/grid_test.c -o single-player/build/grid-test.exe
./single-player/build/grid-test.exe
```

As duas suítes passaram com LLVM MinGW ARM64 para Windows. O build devkitA64 também passou. O aceite no console físico continua pendente.

Para verificar a persistência, use dois caminhos ainda vazios:

```powershell
clang -std=c17 -Wall -Wextra -Werror single-player/mission.c single-player/checkpoint.c single-player/tests/checkpoint_test.c -o single-player/build/checkpoint-test.exe
$slots = New-Item -ItemType Directory -Path ('single-player/build/test-slots-' + [guid]::NewGuid().ToString('N'))
./single-player/build/checkpoint-test.exe (Join-Path $slots.FullName 'a.bin') (Join-Path $slots.FullName 'b.bin')
```

`mission.c` contém estado e regras em C, e `main.c` adapta o direcional e a tela do Switch. O executável serve para validar o ciclo solo enquanto o motor separado evolui.
