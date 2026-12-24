# Gera capturas de teste do motor no PC (driver D3D12 do Mesa) e junta numa folha PNG.
# Uso: .\shots.ps1 -Data "...\ALIENS 221" -Out pasta -Map 0 -Cams "x,y,z,yaw,pitch","..." [-Modern]
param(
    [Parameter(Mandatory)] [string] $Data,
    [Parameter(Mandatory)] [string] $Out,
    [int] $Map = 0,
    [string[]] $Cams = @('spawn'),
    [string] $Size = '640x360',
    [switch] $Modern,
    [string[]] $Extra = @()
)
$exe = Join-Path $PSScriptRoot '..\engine\build-pc\aliens.exe'
$env:GALLIUM_DRIVER = 'd3d12'
New-Item -ItemType Directory -Force $Out | Out-Null
$i = 0
$files = @()
foreach ($c in $Cams) {
    $f = Join-Path $Out ("shot{0:D2}.bmp" -f $i)
    $a = @('--data', $Data, '--map', $Map, '--size', $Size, '--shot', $c, $f)
    if ($Modern) { $a += '--modern' }
    $a += $Extra
    & $exe @a | Select-String 'captura|erro|falhou|ausente' | ForEach-Object { $_.Line }
    $files += $f
    $i++
}
$sheet = Join-Path $Out 'sheet.png'
python -I -c @"
import sys
from PIL import Image, ImageDraw
fs = sys.argv[2:]
ims = [Image.open(f).convert('RGB') for f in fs]
w, h = ims[0].size
cols = 2 if len(ims) > 1 else 1
rows = (len(ims) + cols - 1) // cols
s = Image.new('RGB', (w * cols, h * rows))
for i, im in enumerate(ims):
    s.paste(im, ((i % cols) * w, (i // cols) * h))
    ImageDraw.Draw(s).text(((i % cols) * w + 4, (i // cols) * h + 4), str(i), fill=(255, 255, 0))
s.save(sys.argv[1])
"@ $sheet @files
Write-Output $sheet
