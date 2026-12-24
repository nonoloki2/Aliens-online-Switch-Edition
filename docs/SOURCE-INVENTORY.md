# Inventário externo do pacote Windows

Inventário de nomes, extensões, tamanhos e organização de diretórios em 2026-12-24. Nenhum executável foi aberto, depurado ou desmontado. Os conteúdos de mídia não foram examinados.

## Visão geral

- Caminho local informado: `C:\Users\jose_\Downloads\Aliens-Online_Win_EN_pack`.
- 4.747 arquivos em cinco diretórios de versões e um diretório de instalador.
- Extensões mais frequentes: `.pcx` (2.765), `.cim` (619), `.col` (451), `.dat` (161), `.mft` (137), `.wav` (99), `.bmp` (76), `.jpg` (75), `.kdt` (42), `.dll` (41) e `.exe` (15).
- As versões incluem executáveis chamados `Aliens.exe`/`ALIENS.EXE`, bibliotecas DLL, textos de instalação/ajuda e grandes conjuntos de arquivos de dados.
- Não foi estabelecido por este inventário se as pastas são cópias independentes, atualizações incrementais ou conteúdo compatível entre versões.

## Diretórios e volumes

| Diretório | Arquivos | Bytes aproximados |
| --- | ---: | ---: |
| `ALIENS 070` | 1.053 | 36.116.829 |
| `ALIENS 102` | 1.149 | 35.898.933 |
| `ALIENS 111` | 1.212 | 36.564.888 |
| `ALIENS 212` | 484 | 26.548.041 |
| `ALIENS 221` | 847 | 81.058.448 |
| `Installer for version 1.11` | 2 | 16.609.613 |

## Proposta de divisão do inventário

O trabalho inicial deve produzir relatórios separados, sem alterações no pacote:

### Claude Code

- Responsável pelo inventário estrutural de `ALIENS 070`, `ALIENS 102` e `ALIENS 111`.
- Registrar nomes e formatos, diferenças de diretório e metadados públicos de executáveis e DLLs.
- Não abrir, executar, desmontar nem extrair strings de binários até existir autorização explícita para começar essa fase.

### Codex

- Responsável pelo inventário estrutural de `ALIENS 212`, `ALIENS 221` e `Installer for version 1.11`.
- Registrar nomes e formatos, diferenças de diretório e metadados públicos de executáveis e DLLs.
- Não abrir, executar, desmontar nem extrair strings de binários até existir autorização explícita para começar essa fase.

### Integração

- Usar esta página como índice e manter um relatório por frente.
- Comparar versões depois de ambos os relatórios, marcando observações, evidências e hipóteses em campos distintos.
- Não copiar binários nem assets para o repositório de desenvolvimento.
- A passagem para análise interna dos binários depende da confirmação explícita do usuário e de documentação do escopo autorizado.

## Repetibilidade

As contagens acima foram obtidas por enumeração recursiva de arquivos e agrupamento por extensão e diretório raiz. Tamanhos correspondem aos arquivos instalados nessa cópia local e podem variar entre pacotes.
