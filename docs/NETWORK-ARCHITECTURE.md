# Arquitetura de rede LAN

## Meta

Validar primeiro comunicação entre um cliente Switch e um cliente PC na mesma rede IP. A arquitetura separa transporte de aplicação para permitir comparar alternativas sem reescrever regras de sala.

## Caminho inicial

- O PC hospeda uma sala e escuta numa porta configurável.
- Switch e PC usam mensagens versionadas sobre sockets IP.
- A descoberta pode usar broadcast ou multicast quando a rede permite.
- Um código de sala e entrada manual de endereço são caminhos de reserva.
- O host valida mensagens e publica estado autoritativo da sessão.

## Switch com Switch

Serão comparados dois modos. O modo IP usa um ponto de acesso comum e o mesmo protocolo do PC. O modo local pode usar os exemplos libnx LDN ou p2p, sujeito à compatibilidade com o modelo de console, ambiente de execução e condições de teste. A escolha não será feita até existir uma prova no hardware.

## Contrato de aplicação

O contrato será independente da API socket e terá:

- identificador de protocolo e versão;
- tamanho máximo por mensagem;
- tipos de mensagem enumerados;
- identificador de sala e jogador;
- validação de campos obrigatórios e limites;
- timeout de keepalive e regra de desconexão;
- sequência ou número de tick para estado ordenado.

O primeiro protótipo usará mensagens pequenas de eco, anúncio de sala, entrada, presença, estado simples e saída. Dados do jogo original não fazem parte dessa prova.

## Segurança e confiabilidade

- Limitar tamanhos antes de alocar ou desserializar.
- Rejeitar versão desconhecida e campos inválidos.
- Não executar conteúdo recebido pela rede.
- Limitar frequência de descoberta e pedidos de entrada.
- Detectar cliente ausente por timeout e limpar sua sessão.
- Mostrar erro útil quando firewall ou isolamento do ponto de acesso bloquearem clientes.

O protótipo LAN não oferece autenticação ou proteção contra participantes maliciosos. Qualquer transporte pela internet exige uma revisão de segurança e um modelo de identidade antes de ser habilitado.

## Testes e evidência

1. PC host e PC cliente na mesma rede.
2. Switch cliente e PC host na mesma rede.
3. Descoberta automática e entrada manual.
4. Dois Switches no modo IP.
5. Dois Switches no modo local LDN ou p2p, se o hardware e o ambiente permitirem.
6. Bloqueio de firewall, isolamento Wi-Fi, versão incompatível, perda de conexão e reinício do host.

Registrar modelo do dispositivo, ambiente homebrew usado, versões de build, topologia, resultado e logs sem dados pessoais.

Os comandos e a matriz para recolher essa evidência estão em [Compilação e validação](VALIDATION.md).
