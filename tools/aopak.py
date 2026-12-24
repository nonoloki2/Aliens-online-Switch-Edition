#!/usr/bin/env python3
"""Lista e extrai arquivos MPAK do Aliens Online (GRIDS/*.PCK e *.MPK).

Formato PCK (sem compressão):
    "MPAK"  u16 count
    count x { u8 name_len; char name[name_len]; u32 offset; u32 size }
    dados

Uso:
    python aopak.py list  GRID00.PCK
    python aopak.py extract GRID00.PCK pasta_destino
"""
import os
import struct
import sys


def read_pck(path):
    with open(path, 'rb') as f:
        data = f.read()
    if data[:4] != b'MPAK':
        raise ValueError(f'{path}: não é MPAK')
    count = struct.unpack_from('<H', data, 4)[0]
    pos = 6
    entries = []
    for _ in range(count):
        n = data[pos]
        pos += 1
        name = data[pos:pos + n].decode('latin1')
        pos += n
        off, size = struct.unpack_from('<II', data, pos)
        pos += 8
        if off + size > len(data):
            raise ValueError(f'{name}: fora do arquivo')
        entries.append((name, off, size))
    return data, entries


def main(argv):
    if len(argv) < 3 or argv[1] not in ('list', 'extract'):
        print(__doc__)
        return 2
    data, entries = read_pck(argv[2])
    if argv[1] == 'list':
        for name, off, size in entries:
            print(f'{size:9d}  {name}')
        return 0
    dest = argv[3]
    for name, off, size in entries:
        rel = name.replace('\\', '/')
        if rel.startswith('/') or '..' in rel.split('/'):
            raise ValueError(f'nome inseguro: {name}')
        out = os.path.join(dest, rel)
        os.makedirs(os.path.dirname(out) or dest, exist_ok=True)
        with open(out, 'wb') as f:
            f.write(data[off:off + size])
    print(f'{len(entries)} arquivos em {dest}')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
