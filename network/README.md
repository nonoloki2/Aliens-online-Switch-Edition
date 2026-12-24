# Prova de transporte LAN

O host Windows e os clientes Windows e Switch usam o mesmo contrato de eco UDP sobre IPv4. O objetivo deste marco é confirmar o caminho de ida e volta por endereço manual. Descoberta, salas e sincronização de partida pertencem às próximas etapas.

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

## Switch

No terminal devkitPro MSYS2, compile a partir da raiz.

```sh
export DEVKITPRO=/opt/devkitpro DEVKITA64=/opt/devkitpro/devkitA64
export PATH="$DEVKITA64/bin:$DEVKITPRO/tools/bin:/usr/bin:$PATH"
make -C network/switch
```

Abra `network/switch/build/lan-probe.nro` em um ambiente homebrew de teste. Conecte o console à mesma LAN que o PC, inicie o host no IPv4 da LAN e pressione **A** no Switch para informar esse IPv4. O resultado esperado é `Echo v1` com o tempo de ida e volta. Pressione **+** para sair. Se a resposta não chegar em dois segundos, confira o endereço, a regra de entrada UDP e o isolamento entre clientes no ponto de acesso.

## Contrato UDP v1

Cada datagrama ocupa 12 bytes. O host aceita somente solicitação com a assinatura, a versão, o tipo e os bytes reservados esperados. O cliente aceita resposta do destino conectado com o mesmo identificador.

| Deslocamento | Tamanho | Campo |
| --- | ---: | --- |
| 0 | 4 | ASCII `LANP` |
| 4 | 1 | Versão `1` |
| 5 | 1 | Tipo `1` para solicitação, `2` para resposta |
| 6 | 2 | Reservado, ambos zero |
| 8 | 4 | Identificador opaco da solicitação, devolvido sem alteração |

O host responde com um único datagrama do mesmo tamanho. O cliente encerra a espera em dois segundos. A prova destina-se a uma LAN de laboratório.

## Evidência

- PC e Switch compilaram localmente com .NET SDK 10.0.405 e devkitA64 GCC 16.1.0 com libnx.
- O host e o cliente PC completaram um eco em loopback. O host descartou datagramas com versão desconhecida e tamanho incorreto.
- A execução do NRO em hardware e os testes Switch–PC e Switch–Switch permanecem pendentes. O Switch é cliente neste marco. A função de host para dois consoles será implementada depois da validação do primeiro caminho.
