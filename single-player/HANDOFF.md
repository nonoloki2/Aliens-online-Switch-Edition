# Retomada do single-player

Pausa registrada em 2026-12-24.

- O [PR #3](https://github.com/nonoloki2/Aliens-online-Switch-Edition/pull/3) foi incorporado à `main` em `d0acba6`.
- O [PR #5](https://github.com/nonoloki2/Aliens-online-Switch-Edition/pull/5) estava aberto na pausa. A branch `codex/campaign-checkpoints` contém o salvamento por área e Power Exchange, a quarta área original de Relay Station. O último commit de implementação verificado no GitHub foi `c6fff0e`.
- Os 50 testes da campanha, os 50 testes novos da grade elétrica e os testes de recuperação de checkpoint passaram no Windows ARM64. O build devkitA64 gerou `single-player/build/relay-station.nro`. Esse arquivo fica no diretório local de build.
- A campanha roda como protótipo independente do motor do Claude. A prioridade continua sendo single-player no Switch. A rede volta depois do aceite solo.

## Primeiro teste ao retomar

1. Conferir o estado do PR #5 e usar o NRO correspondente à versão a testar.
2. Rodar o [aceite do Switch](README.md). Confirmar controles e pausa, transição de área, gravação e retomada no cartão SD, e o ciclo de espera, cruzamento e desligamento da grade em Power Exchange.
3. Registrar modelo do console, build utilizado, resultado dos cenários e mensagens de erro. A execução em hardware ainda está pendente.
