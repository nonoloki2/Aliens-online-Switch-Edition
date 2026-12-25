#!/usr/bin/env python3
"""Extrai a shotgun do Alien Trilogy (PC/DOS, 1996) do próprio usuário para o motor.

Uso:  py -I tools/alien_trilogy.py <imagem.img|.iso|pasta do jogo> <pasta de dados do Aliens Online>

Lê a faixa de dados da imagem do CD (CloneCD .img com setores de 2352 bytes,
ou .iso de 2048) ou uma pasta com o conteúdo do CD, e grava em <dados>/alien_trilogy/:
  SHOTGUN.B16          quadros da arma (o motor decodifica em tempo de execução)
  shotgun_fire.wav     tiro            (CD/SFX/0702SHOT.RAW)
  shotgun_pump.wav     pump            (CD/SFX/0701SHOT.RAW)
  shotgun_empty.wav    clique sem bala (CD/SFX/0703-SHO.RAW)
  shotgun_reload.wav   recarga         (CD/SFX/0705CLIP.RAW)
Os sons do jogo são PCM de 8 bits sem sinal, mono, 11025 Hz, sem cabeçalho.
Nada disso vai para o repositório: cada pessoa usa a própria cópia do jogo.
"""
import os
import struct
import sys
import wave

WANT = {
    'CD/GFX/SHOTGUN.B16': 'SHOTGUN.B16',
    'CD/SFX/0702SHOT.RAW': 'shotgun_fire.wav',
    'CD/SFX/0701SHOT.RAW': 'shotgun_pump.wav',
    'CD/SFX/0703-SHO.RAW': 'shotgun_empty.wav',
    'CD/SFX/0705CLIP.RAW': 'shotgun_reload.wav',
}


class Disc:
    def __init__(self, path):
        self.f = open(path, 'rb')
        size = os.path.getsize(path)
        # descobre o tamanho do setor pelo descritor primário (setor 16)
        for ss, off in ((2352, 16), (2048, 0)):
            self.ss, self.off = ss, off
            if size >= 17 * ss and self.sector(16)[1:6] == b'CD001':
                return
        raise SystemExit('imagem sem ISO9660 reconhecível: %s' % path)

    def sector(self, n):
        self.f.seek(n * self.ss + self.off)
        return self.f.read(2048)

    def read(self, lba, size):
        out = bytearray()
        n = 0
        while len(out) < size:
            out += self.sector(lba + n)
            n += 1
        return bytes(out[:size])

    def files(self):
        root = self.sector(16)[156:190]
        yield from self._walk(struct.unpack_from('<I', root, 2)[0], struct.unpack_from('<I', root, 10)[0], '')

    def _walk(self, lba, size, path):
        d = self.read(lba, size)
        i = 0
        while i < len(d):
            ln = d[i]
            if ln == 0:
                i = (i // 2048 + 1) * 2048
                continue
            r = d[i:i + ln]
            i += ln
            name = r[33:33 + r[32]]
            if name in (b'\x00', b'\x01'):
                continue
            p = (path + '/' + name.decode('latin1').split(';')[0]).lstrip('/')
            el, es = struct.unpack_from('<I', r, 2)[0], struct.unpack_from('<I', r, 10)[0]
            if r[25] & 2:
                yield from self._walk(el, es, p)
            else:
                yield p, el, es


def gather(src):
    found = {}
    if os.path.isdir(src):
        for base, _, names in os.walk(src):
            for n in names:
                rel = os.path.relpath(os.path.join(base, n), src).replace('\\', '/').upper()
                for k in WANT:
                    if rel.endswith(k):
                        found[k] = open(os.path.join(base, n), 'rb').read()
    else:
        disc = Disc(src)
        for p, lba, size in disc.files():
            if p.upper() in WANT:
                found[p.upper()] = disc.read(lba, size)
    return found


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    found = gather(sys.argv[1])
    missing = [k for k in WANT if k not in found]
    if missing:
        raise SystemExit('não encontrado: ' + ', '.join(missing))
    out = os.path.join(sys.argv[2], 'alien_trilogy')
    os.makedirs(out, exist_ok=True)
    for k, name in WANT.items():
        dst = os.path.join(out, name)
        if name.endswith('.wav'):
            with wave.open(dst, 'wb') as w:
                w.setnchannels(1)
                w.setsampwidth(1)
                w.setframerate(11025)
                w.writeframes(found[k])
        else:
            open(dst, 'wb').write(found[k])
        print('%-22s <- %s (%d bytes)' % (name, k, len(found[k])))


if __name__ == '__main__':
    main()
