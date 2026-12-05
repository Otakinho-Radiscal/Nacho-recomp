#!/usr/bin/env python3
"""Descriptografa e desbloqueia um XEX2 (retail, compressão LZX). Gera o stream LZX bruto;
use lzxdec pra obter a imagem em memória (base 0x82000000)."""
import struct, sys
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
RETAIL = bytes.fromhex('20B185A59D28FDC340583FBB0896BF91')
def u32(b,o): return struct.unpack_from('>I',b,o)[0]
d = open(sys.argv[1],'rb').read()
pe_off, sec = u32(d,8), u32(d,0x10); n = u32(d,0x14)
opts = dict(struct.unpack_from('>II', d, 0x18+i*8) for i in range(n))
ff = opts[0x3FF]; enc, comp = struct.unpack_from('>HH', d, ff+4)
img_size = u32(d, sec+4)
key = d[sec+0x150:sec+0x160]
sk = Cipher(algorithms.AES(RETAIL), modes.ECB()).decryptor().update(key)
body = d[pe_off:]
body = body[:len(body)//16*16]
if enc == 1:
    body = Cipher(algorithms.AES(sk), modes.CBC(b'\0'*16)).decryptor().update(body)
assert comp == 2, f'compressão {comp} não suportada aqui'
window = u32(d, ff+8); bsize = u32(d, ff+12)
out = bytearray(); p = 0
while bsize:
    nxt = p + bsize
    next_size = u32(body, p); q = p + 24
    while True:
        cs = (body[q] << 8) | body[q+1]; q += 2
        if cs == 0: break
        out += body[q:q+cs]; q += cs
    p, bsize = nxt, next_size
open(sys.argv[2],'wb').write(out)
print(f'session_key={sk.hex()} window={window:#x} image_size={img_size:#x} lzx_stream={len(out)}')
