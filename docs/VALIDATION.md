# Compilação e validação

## Estado do ambiente

Verificado em 2026-12-24:

- Windows com .NET SDK 10.0.405.
- MSYS2 e GNU Make disponíveis.
- devkitPro com devkitA64 GCC 16.1.0 e libnx.
- Exemplos libnx de rede LDN e p2p disponíveis localmente.
- Nenhum Nintendo Switch foi conectado ou testado nesta etapa.
- Nenhum executável deste projeto existe ainda.

## Construir a futura prova PC

O projeto de PC ainda será criado. O padrão inicial proposto é .NET 10, sem dependência de engine, com comando de host e cliente controlado por argumentos. Assim que houver código, documentar aqui:

1. comando de build;
2. comando de teste automatizado;
3. comando para iniciar host e cliente;
4. formato de saída esperado e condição de sucesso.

## Construir a futura prova Switch

O projeto Switch ainda será criado. O Makefile deve usar `switch_rules` do libnx e gerar um `.nro` para teste homebrew. Comando previsto no MSYS2:

```bash
export DEVKITPRO=/opt/devkitpro
export DEVKITA64=/opt/devkitpro/devkitA64
export PATH="$DEVKITA64/bin:/opt/devkitpro/tools/bin:/usr/bin:$PATH"
make -C switch
```

O artefato esperado deve ser identificado pelo Makefile do projeto. Execução e rede precisam de teste no console compatível com o ambiente homebrew autorizado. Compilar o `.nro` não comprova compatibilidade com firmware, distribuição pública ou SDK oficial.

## Matriz de validação LAN

| Cenário | Ambiente | Evidência exigida |
| --- | --- | --- |
| Cliente PC com host PC | Dois processos na mesma máquina e depois dois PCs | Versão do protocolo, eco recebido e duração |
| Switch cliente com host PC | Switch e PC na mesma rede Wi-Fi/LAN | Sessão conectada, eco recebido e tempo de ida e volta |
| Entrada manual | PC ou Switch apontando para endereço e porta | Conexão sem depender de descoberta |
| Descoberta local | Mesma rede, sem isolamento de clientes | Host encontrado e versão exibida |
| Dois Switches por IP | Dois consoles e ponto de acesso comum | Entrada, mensagens e saída da sala |
| Dois Switches por LDN ou p2p | Dois consoles e ambiente compatível | Resultado separado por modelo e modo de rede |
| Rede bloqueada | Firewall ou isolamento Wi-Fi intencional | Erro claro, timeout limitado e recuperação |

Não marcar os cenários Switch como concluídos com base apenas em compilação ou emulador. Registre data, hardware, versão do build, topologia e resultado. Não colete identificadores pessoais nos logs.

## Critérios para encerrar a prova LAN

- O framing e a versão do protocolo são documentados.
- Um cliente de cada plataforma completa o mesmo teste de eco pela LAN IP.
- Mensagens inválidas ou grandes são rejeitadas sem queda do processo.
- Falha de rede termina em tempo limitado e informa como tentar de novo.
- Resultados em hardware e limitações conhecidas estão registrados.
