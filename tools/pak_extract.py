#!/usr/bin/env python3
"""Extrator do data.pak da engine Tongas (Wanako) - formato 'tongas_pack_v30000'.
Uso: python3 pak_extract.py data.pak <pasta_saida> [--list]

Formato (little-endian):
  0x00  char[18]  "tongas_pack_v30000"
  0x12  u32       número de arquivos
  0x16  u32       tamanho da TOC
  0x1A  u32       0x18000 (alinhamento/início dos dados?)
  0x1E  u32       ?   (0x244)
  0x22  u32       ?   (1)
  0x26  TOC: por arquivo { u32 len; char nome[len]; u32 offset; u32 tamanho; u32 flags }
  flags=1 -> dado em LZMA 'alone' (props 5 bytes + u64 tamanho descomprimido)
"""
import struct, sys, os, lzma

def read_toc(f):
    hdr = f.read(0x26)
    assert hdr[:18] == b'tongas_pack_v30000', hdr[:18]
    count, toc_size = struct.unpack_from('<II', hdr, 18)
    toc = f.read(toc_size + 0x100)
    p, ents = 0, []
    for _ in range(count):
        n = struct.unpack_from('<I', toc, p)[0]
        name = toc[p+4:p+4+n].decode('latin-1'); p += 4 + n
        off, size, flags = struct.unpack_from('<3I', toc, p); p += 12
        ents.append((name, off, size, flags))
    return ents

def main():
    pak, out = sys.argv[1], sys.argv[2]
    with open(pak, 'rb') as f:
        ents = read_toc(f)
        if '--list' in sys.argv:
            for n, o, s, fl in ents: print(f'{o:10} {s:9} {fl}  {n}')
            return
        total = 0
        for name, off, size, flags in ents:
            if size == 0: continue
            f.seek(off); data = f.read(size)
            if flags & 1:
                data = lzma.decompress(data, format=lzma.FORMAT_ALONE)
            path = os.path.join(out, *name.replace('\\', '/').split('/'))
            os.makedirs(os.path.dirname(path), exist_ok=True)
            open(path, 'wb').write(data); total += len(data)
        print(f'{len(ents)} entradas, {total/1e6:.1f} MB extraídos em {out}')

if __name__ == '__main__':
    main()
