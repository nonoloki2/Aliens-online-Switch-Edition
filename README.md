# Aliens Online Switch Edition

Projeto de estudo para investigar uma edição compatível com Nintendo Switch e PC, começando por partidas em rede local. O primeiro marco técnico é validar descoberta, formação de sala e troca de mensagens entre duas instâncias controladas pelo projeto.

O repositório começa com documentação e protótipos. O escopo de código, conteúdo, marca e compatibilidade com o jogo original depende de autorização documentada dos respectivos titulares.

## Estado

- Ferramentas homebrew devkitPro, devkitA64 e libnx foram encontradas nesta máquina.
- O devkitPro tem exemplos de rede LDN e p2p para Switch.
- Ainda não há protótipo, assets, código do jogo, servidor ou teste em hardware neste repositório.
- Leia [a visão e o plano](docs/PROJECT-PLAN.md) e [a arquitetura de rede](docs/NETWORK-ARCHITECTURE.md).
- O inventário externo do pacote Windows está em [SOURCE-INVENTORY](docs/SOURCE-INVENTORY.md). Nenhum binário foi analisado internamente.

## Princípios iniciais

- O protocolo de partida deve ser independente da plataforma e documentado antes da implementação do cliente.
- A primeira rede IP suportada será uma LAN comum com Switch e PC na mesma rede.
- A descoberta automática é uma conveniência. Endereço manual e código curto de sala permitem diagnosticar redes que bloqueiam broadcast ou multicast.
- A sessão local não depende de serviço externo.
- O comportamento online pela internet fica para uma etapa posterior, após medir e validar o protótipo LAN.

## Ferramentas locais verificadas

- `C:\devkitPro\devkitA64\bin\aarch64-none-elf-gcc.exe`, GCC 16.1.0.
- `C:\devkitPro\libnx`.
- Exemplos instalados em `C:\devkitPro\examples\switch\network\ldn` e `lp2p`.
- .NET SDK 10.0.405 e `make` do MSYS2 também estão no PATH.

Esse ambiente indica uma cadeia homebrew. SDK e kit oficiais da Nintendo não foram verificados.

## Próxima validação técnica

Use a [matriz de validação](docs/VALIDATION.md) para separar o que pode ser confirmado no PC do que exige um console. O primeiro executável deve ser um teste de rede sem código ou conteúdo do jogo.
