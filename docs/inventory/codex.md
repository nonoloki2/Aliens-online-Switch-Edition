# Inventário de compatibilidade do Codex

Escopo: `ALIENS 212`, `ALIENS 221` e `Installer for version 1.11`.

| Pasta | Arquivo | Tamanho em bytes | Cabeçalho |
| --- | --- | ---: | --- |
| `ALIENS 212` | `ALIENS.EXE` | 790.016 | PE32 x86 |
| `ALIENS 221` | `aliens.exe` | 765.952 | PE32 x86 |
| `ALIENS 221` | `UNWISE.EXE` | 82.864 | NE |
| `Installer for version 1.11` | `aliensonline.exe` | 16.609.280 | NE |

- Os dois clientes têm cabeçalho PE com máquina `0x014c` e formato opcional `0x010b`. São binários Windows x86, sem alvo nativo no toolchain AArch64 local. A compilação de um porte nativo exige uma base de código disponível para o alvo.
- As cinco DLLs da raiz presentes nas duas versões têm hashes SHA-256 iguais. `COMMEG32.DLL`, `INITAR.DLL`, `KSOUND.DLL` e `MSS32.DLL` têm cabeçalho PE32 x86. `MSS16.DLL` tem cabeçalho NE. A presença de uma DLL no pacote, por si só, não demonstra que o cliente a carrega.
- A pasta 221 também tem a árvore `LegalCrime`, com executáveis próprios, incluindo a subpasta `TROOPERS`. A relação com o cliente principal continua indeterminada. Esses arquivos ficam fora da comparação dos dois clientes.
- A pasta do instalador contém também `Offline tweak.txt`. A triagem registrou apenas o nome e o tamanho do arquivo.
- A busca nas três pastas pelas extensões usuais de código e projetos C/C++ (`.c`, `.cpp`, `.h`, `.asm`, `.mak`, `.sln`, `.vcxproj`) não encontrou uma árvore de fontes. O pacote examinado fornece executáveis e dados.

## Evidência reproduzível

Enumerar arquivos dessas três pastas, ler o ponteiro `e_lfanew` no deslocamento `0x3c` dos executáveis da raiz e conferir a assinatura apontada. Para PE, comparar os campos `Machine` e `Magic` do cabeçalho. Comparar os SHA-256 das cinco DLLs da raiz entre 212 e 221. Nenhum executável foi iniciado.

## Impacto na preparação do projeto

Usar 212 como amostra inicial de compatibilidade Windows, porque seu diretório tem menos arquivos e a mesma coleção de DLLs da raiz. Essa é uma preferência de triagem. O executável 221 é distinto e pode ter comportamento diferente. A prova de LAN para Switch e PC pode usar mensagens e conteúdo sintéticos conforme a arquitetura do projeto.
