# Visão e plano do projeto

Atualizado em 2026-12-24.

## Objetivo

Investigar e construir uma experiência multiplayer para Nintendo Switch e PC, iniciando por LAN. O usuário quer avaliar partidas Switch com Switch e Switch com PC. A conectividade por internet fica fora do primeiro marco.

Este plano descreve arquitetura e critérios de engenharia. O repositório ainda não tem implementação do jogo. A licença AGPL-3.0 no commit inicial rege o conteúdo coberto por ela no repositório e não demonstra autorização para usar código, assets, marcas ou outros materiais de terceiros.

Os requisitos de build e a evidência necessária por plataforma estão em [Compilação e validação](VALIDATION.md).

## Decisões iniciais

1. Alvo de desenvolvimento Switch disponível nesta máquina é homebrew, com devkitPro, devkitA64 e libnx. Suporte a hardware retail, distribuição, instalação e requisitos de conta precisam ser avaliados antes de qualquer promessa de entrega pública.
2. O primeiro transporte compartilhado entre Switch e PC será IP sobre a mesma LAN. O cliente PC e o cliente Switch implementarão o mesmo protocolo de aplicação.
3. LDN e p2p do libnx serão investigados para sessões Switch com Switch e rede local sem infraestrutura. Não serão requisito para Switch com PC, pois o PC precisa implementar o mesmo transporte e esse caminho ainda precisa ser verificado experimentalmente.
4. A primeira versão de protocolo será pequena, versionada, com mensagens explícitas de descoberta, criação e entrada em sala, estado de jogador, keepalive e encerramento.
5. Descoberta automática será opcional. A sala também poderá ser encontrada por código ou endereço manual para suportar redes com multicast ou broadcast filtrado.
6. O host local será autoridade da partida no primeiro protótipo. Migração de host, anticheat e partidas pela internet ficam adiados.

## Fases e critérios de saída

### Fase 0: autorização, inventário e escopo

- Registrar a autorização disponível para código, assets, marca, áudio, nomes e materiais do jogo original.
- Inventariar o que o titular disponibilizou, sem importar conteúdo não autorizado.
- Definir as plataformas de PC e versões de firmware alvo para testes homebrew.
- Saída: escopo de conteúdo e compatibilidade aprovado e riscos documentados.

### Fase 1: prova de transporte LAN

- Criar um pequeno cliente PC e um programa de teste Switch sem conteúdo do jogo.
- Testar descoberta e sala por endereço manual na mesma LAN.
- Medir latência, perda, reconexão, firewall de PC e isolamento Wi-Fi entre clientes.
- Saída: duas plataformas trocam mensagens versionadas e reproduzem um teste de eco e estado com relatório verificável.

### Fase 2: protocolo e ciclo de sala

- Definir framing, versão, limites de tamanho, timeout e mensagens.
- Implementar host, busca e entrada com código de sala.
- Tratar encerramento abrupto e incompatibilidade de versão.
- Saída: vários clientes entram, recebem estado autoritativo e saem sem corromper a sala.

### Fase 3: camada de jogo autorizada

- Integrar o protocolo a uma fatia vertical do jogo apenas quando código e conteúdo estiverem autorizados e disponíveis.
- Validar controles, sincronização, pausa e fluxo de retorno ao menu.
- Saída: sessão local jogável com critérios funcionais definidos para o escopo aprovado.

### Fase 4: LAN Switch com Switch

- Comparar IP na mesma LAN, p2p e LDN nas condições reais do alvo.
- Documentar diferenças entre rede Wi-Fi local e ponto de acesso.
- Saída: matriz de compatibilidade e método de conexão validado em hardware.

### Fase 5: robustez e experiência

- Adicionar mensagens de erro acionáveis, limites contra pacotes inválidos e coleta de métricas local.
- Testar desconexão, perda e variação de latência.
- Saída: testes repetíveis e critérios de estabilidade atendidos.

### Fase 6: online pela internet

- Só começa depois da prova LAN e de uma decisão administrativa sobre hospedagem, custo, contas, privacidade, operação e distribuição.
- Avaliar conexão direta, relay ou serviço dedicado com base em NAT, segurança e experiência.
- Saída: decisão arquitetural aprovada antes de construir infraestrutura.

## Fora do primeiro marco

- Publicação em loja ou acesso ao SDK oficial da Nintendo.
- Matchmaking global, contas, relay, servidores públicos e telemetria remota.
- Migração de host, anticheat e operação de torneio.
- Conversão ou redistribuição de código e assets originais antes da autorização.

## Verificação de ferramentas local

Em 2026-12-24 foram encontrados GCC devkitA64 16.1.0, libnx e os exemplos Switch de rede LDN e p2p em `C:\devkitPro`. O ambiente atual não confirmou SDK oficial da Nintendo nem teste em console.
