# Prova de transporte LAN

Windows e Switch podem hospedar, descobrir e enviar um eco UDP usando o mesmo contrato sobre IPv4. Salas e sincronização de partida pertencem às próximas etapas.

## PC

Execute a partir da raiz do repositório, com o .NET SDK 10.

```powershell
dotnet build network/pc/LanProbe.csproj
dotnet run --project network/pc/LanProbe.csproj --no-build -- host 127.0.0.1
```

Em outro terminal, envie um eco e confira a saída `Echo v1`.

```powershell
dotnet run --project network/pc/LanProbe.csproj --no-build -- probe 127.0.0.1
```

Para o teste em dois dispositivos, use o IPv4 da interface LAN do PC nos dois comandos e permita UDP de entrada na porta 32145 nessa interface, se necessário. O host escuta somente no endereço indicado.

Para testar descoberta, inicie o host PC com `host 0.0.0.0` para receber também o broadcast. Use esse modo em uma rede de laboratório. No cliente PC, rode `dotnet run --project network/pc/LanProbe.csproj --no-build -- discover`. O comando aceita também um endereço de broadcast da sub-rede como argumento. Cada resposta válida aparece como `Host v1`, seguida pelo endereço que pode ser usado no comando `probe`. No Switch, pressione **Y** para buscar hosts.

## Switch

No terminal devkitPro MSYS2, compile a partir da raiz.

```sh
export DEVKITPRO=/opt/devkitpro DEVKITA64=/opt/devkitpro/devkitA64
export PATH="$DEVKITA64/bin:$DEVKITPRO/tools/bin:/usr/bin:$PATH"
make -C network/switch
```

Abra `network/switch/build/lan-probe.nro` no ambiente homebrew de teste. Conecte os dispositivos à mesma LAN e escolha um dos percursos:

- **Switch cliente e PC host.** Inicie o host no IPv4 da LAN no PC. Pressione **A** no Switch e informe esse endereço.
- **PC cliente e Switch host.** Pressione **X** no Switch. Rode `dotnet run --project network/pc/LanProbe.csproj --no-build -- probe <IPv4-do-Switch>` no PC.
- **Switch cliente e Switch host.** Pressione **X** no primeiro console. No segundo, pressione **A** e informe o IPv4 do primeiro.

O resultado esperado é `Echo v1` e o tempo de ida e volta no cliente. O host Switch exibe o endereço de origem dos ecos atendidos. Pressione **B** para encerrar o host ou **+** para sair. Se a resposta não chegar em dois segundos, confira o endereço, a regra de entrada UDP e o isolamento entre clientes no ponto de acesso.

## Referência do co-op de AvP

A branch `claude/switch-coop` de Aliens vs. Predator usa UDP IPv4 em Winsock e libnx e atende datagramas sem bloquear o loop do jogo (`157eb07`, `switch/src/net_sock.c`). O host Switch desta prova segue o mesmo princípio, atendendo até oito pacotes por quadro. A compatibilidade AvP PC–Switch foi verificada pelo mantenedor no projeto de origem.

Para a fase de descoberta, o AvP também mostrou duas soluções para redes Wi-Fi com perdas de broadcast. O host anuncia periodicamente e consulta o broadcast da sub-rede (`d161bbf`). O cliente consulta diretamente o endereço de um host que já descobriu e aplica uma janela de expiração à lista (`9c08dae`). A entrada por IP desta prova fica disponível como caminho direto.

## Contrato UDP v1

Cada datagrama ocupa 12 bytes. O host aceita somente solicitação com a assinatura, a versão, o tipo e os bytes reservados esperados. O cliente aceita resposta do destino conectado com o mesmo identificador.

| Deslocamento | Tamanho | Campo |
| --- | ---: | --- |
| 0 | 4 | ASCII `LANP` |
| 4 | 1 | Versão `1` |
| 5 | 1 | `1` pedido de eco, `2` resposta de eco, `3` busca de hosts, `4` resposta de descoberta |
| 6 | 2 | Reservado, ambos zero |
| 8 | 4 | Identificador opaco da solicitação, devolvido sem alteração |

O host responde por unicast com um único datagrama do mesmo tamanho. O cliente encerra a espera em dois segundos. A busca por broadcast usa `255.255.255.255` por padrão. Se a rede impedir a descoberta, a entrada manual continua disponível.

## Evidência

- PC e Switch compilaram localmente com .NET SDK 10.0.405 e devkitA64 GCC 16.1.0 com libnx.
- O host e o cliente PC completaram um eco em loopback. O host descartou datagramas com versão desconhecida e tamanho incorreto.
- O NRO com host Switch compilou com devkitA64 e libnx. Os percursos em hardware desta prova ainda precisam ser executados.
- O PC completou eco e descoberta enviados a `127.0.0.1`. O teste de broadcast para `255.255.255.255` neste ambiente não encontrou um host. A descoberta por broadcast ainda precisa ser validada entre dispositivos.
