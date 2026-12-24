# Copia o aliens.nro e os dados originais para o cartão SD do Switch.
#   .\deploy-switch.ps1 -Data "C:\...\ALIENS 221"
# Cartão: volume com rótulo "SWITCH SD". Destino: \switch\aliens\aliens.nro e \switch\aliens\data\
# Antes de sobrescrever, guarda o .nro e o log anteriores em Documents\AliensOnline-Switch-Build.
param(
    [Parameter(Mandatory)] [string] $Data,
    [string] $Label = 'SWITCH SD'
)
$ErrorActionPreference = 'Stop'
$nro = Join-Path $PSScriptRoot '..\engine\build-switch\aliens.nro'
if (-not (Test-Path $nro)) { throw "build não encontrado: $nro" }
$vol = Get-Volume | Where-Object { $_.FileSystemLabel -eq $Label -and $_.DriveLetter } | Select-Object -First 1
if (-not $vol) { throw "cartão '$Label' não está conectado" }
$root = "$($vol.DriveLetter):\switch\aliens"
New-Item -ItemType Directory -Force "$root\data" | Out-Null

$bk = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'AliensOnline-Switch-Build'
New-Item -ItemType Directory -Force "$bk\logs" | Out-Null
$stamp = Get-Date -Format 'yyyyMMdd_HHmm'
if (Test-Path "$root\aliens.nro") { Copy-Item "$root\aliens.nro" "$bk\aliens_$stamp.nro" }
if (Test-Path "$root\aliens_log.txt") { Copy-Item "$root\aliens_log.txt" "$bk\logs\aliens_log_$stamp.txt" }

if (-not (Test-Path (Join-Path $Data 'avp_sounds\pulse_loop.wav'))) { Write-Warning 'avp_sounds\ ausente: rode tools\avp_sounds.py para os sons de arma do AvP' }
# Dados: só o jogo principal (LegalCrime é outro jogo do mesmo pacote)
robocopy $Data "$root\data" /E /XD LegalCrime /XF *.exe *.dll *.lnk *.log /NFL /NDL /NJH /NJS /NP | Out-Null
if ($LASTEXITCODE -ge 8) { throw "robocopy falhou ($LASTEXITCODE)" }

Copy-Item $nro "$root\aliens.nro" -Force
$a = (Get-FileHash $nro).Hash
$b = (Get-FileHash "$root\aliens.nro").Hash
if ($a -ne $b) { throw 'hash diferente após a cópia' }
Write-Output "ok: $root\aliens.nro ($a)"
