#!/usr/bin/env python3
"""Extrai do common.ffl do AvP (copia do proprio usuario) os sons de arma
que o Aliens Online Switch Edition usa no lugar dos originais.

Os .wav gerados vao para a pasta de dados (cartao), nunca para o git.

Formato do common.ffl (lido por LoadSounds/ExtractWavFile no AvP):
  repetido: u8 sid, s8 pitch, nome\0, bloco RIFF completo
  fim: sid=0xff, pitch=-1

uso: avp_sounds.py <psndproj.h> <common.ffl> <pasta_saida> [--list]
"""
import os, re, struct, sys

# SID do AvP -> nome do arquivo que o motor procura em <dados>/avp_sounds/
WANTED = {
    "SID_PULSE_START": "pulse_start.wav",
    "SID_PULSE_LOOP": "pulse_loop.wav",
    "SID_PULSE_END": "pulse_end.wav",
    "SID_PULSE_RIFLE_FIRING_EMPTY": "pulse_empty.wav",
    "SID_SMART1": "smart1.wav",
    "SID_SMART2": "smart2.wav",
    "SID_SMART3": "smart3.wav",
    "SID_INCIN_START": "flame_start.wav",
    "SID_INCIN_LOOP": "flame_loop.wav",
    "SID_INCIN_END": "flame_end.wav",
}


def sid_names(header):
    txt = open(header, encoding="latin-1").read()
    m = re.search(r"enum\s+soundindex\s*\{(.*?)\}", txt, re.S | re.I)
    if not m:
        m = re.search(r"\{(.*?SID_MAXIMUM.*?)\}", txt, re.S)
    body = re.sub(r"//[^\n]*|/\*.*?\*/", "", m.group(1), flags=re.S)
    names, v = {}, 0
    for item in body.split(","):
        item = item.strip()
        if not item:
            continue
        if "=" in item:
            n, e = item.split("=", 1)
            v = int(e.strip(), 0)
            item = n.strip()
        names[v] = item
        v += 1
    return names


def main():
    if len(sys.argv) < 4:
        print(__doc__)
        return 2
    names = sid_names(sys.argv[1])
    data = open(sys.argv[2], "rb").read()
    out = sys.argv[3]
    listing = "--list" in sys.argv
    os.makedirs(out, exist_ok=True)
    p, found = 0, 0
    while p + 2 <= len(data):
        sid, pitch = data[p], struct.unpack_from("b", data, p + 1)[0]
        p += 2
        if sid == 0xFF and pitch == -1:
            break
        end = data.index(b"\0", p)
        wav = data[p:end].decode("latin-1")
        p = end + 1
        if data[p:p + 4] != b"RIFF":
            raise SystemExit(f"RIFF esperado em {p} (sid {sid})")
        size = struct.unpack_from("<I", data, p + 4)[0] + 8
        name = names.get(sid, f"sid{sid}")
        if listing:
            print(f"{sid:3d} {name:40s} {wav:30s} pitch={pitch} {size}")
        if name in WANTED:
            dst = os.path.join(out, WANTED[name])
            with open(dst, "wb") as f:
                f.write(data[p:p + size])
            found += 1
            print(f"{name} ({wav}, pitch {pitch}) -> {dst}")
        p += size
    missing = set(WANTED) - {names.get(s) for s in names if names.get(s) in WANTED and os.path.exists(os.path.join(out, WANTED[names[s]]))}
    print(f"{found} de {len(WANTED)} sons extraidos")
    return 0 if found == len(WANTED) else 1


if __name__ == "__main__":
    sys.exit(main())
