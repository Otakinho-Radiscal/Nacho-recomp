#!/usr/bin/env python3
"""Prepara a pasta avatar/ que o port usa para desenhar o avatar do jogador.

Uso (as opções também aceitam --package, --profile e --out):
  python3 tools/prepare_avatar.py --pacote "<...>/$SystemUpdate/FFFE07DF00000002" \
                                  --perfil "<...>/E000XXXXXXXXXXXX" [--saida avatar]

  --pacote  pacote "AvatarAsset" da atualização 17559 do 360 (PIRS FFFE07DF00000002)
  --perfil  pacote do perfil (STFS, nome E000...) ou o FFFE07D1.gpd já extraído
Gera:
  avatar/AvatarAssetPack.toc   (peças e animações de avatar do sistema)
  avatar/manifest.bin          (o manifest de 1000 bytes do avatar do perfil)
"""
import argparse, os, struct, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from stfs_extract import STFS

TOC_V3 = bytes.fromhex('580A07D64BCD40BEBF37254BE826FB0B')
TOC_V2 = bytes.fromhex('8A762DF4C0674B66B4EE56466B1B8280')
AVATAR_INFO_1 = 0x63E80044  # XPROFILE_GAMERCARD_AVATAR_INFO_1

def extract_one(package, name, out_path):
    s = STFS(package)
    for e in s.file_table():
        if e['name'] == name and not e['dir']:
            s.extract_file(e, out_path)
            return True
    return False

def manifest_from_gpd(gpd):
    _, ver, tsize, tcount, fsize, fcount = struct.unpack_from('>4sIIIII', gpd, 0)
    base = 0x18 + tsize * 0x12 + fsize * 8
    for i in range(tcount):
        ns, eid, off, ln = struct.unpack_from('>HQII', gpd, 0x18 + i * 0x12)
        if ns == 3 and eid == AVATAR_INFO_1:
            p = base + off
            size = struct.unpack_from('>I', gpd, p + 0x10)[0]
            return gpd[p + 0x18:p + 0x18 + min(size, 1000)].ljust(1000, b'\0')
    return None

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--pacote', '--package', dest='pacote', required=True)
    ap.add_argument('--perfil', '--profile', dest='perfil', required=True)
    ap.add_argument('--saida', '--out', dest='saida', default='avatar')
    a = ap.parse_args()
    os.makedirs(a.saida, exist_ok=True)

    toc_out = os.path.join(a.saida, 'AvatarAssetPack.toc')
    if not extract_one(a.pacote, 'AvatarAssetPack.toc', toc_out):
        sys.exit('AvatarAssetPack.toc não encontrado no pacote')
    head = open(toc_out, 'rb').read(0x20)
    ver = 3 if head[:16] == TOC_V3 else 2 if head[:16] == TOC_V2 else None
    if ver is None:
        sys.exit('AvatarAssetPack.toc de versão desconhecida')
    print(f'{toc_out}: versão {ver}, {struct.unpack_from(">I", head, 0x1C)[0]} assets')

    data = open(a.perfil, 'rb').read(4)
    if data == b'XDBF':
        gpd = open(a.perfil, 'rb').read()
    else:
        with tempfile.TemporaryDirectory() as td:
            tmp = os.path.join(td, 'FFFE07D1.gpd')
            if not extract_one(a.perfil, 'FFFE07D1.gpd', tmp):
                sys.exit('FFFE07D1.gpd não encontrado no perfil')
            gpd = open(tmp, 'rb').read()
    manifest = manifest_from_gpd(gpd)
    if manifest is None:
        sys.exit('o perfil não tem manifest de avatar (configuração 0x63E80044)')
    out = os.path.join(a.saida, 'manifest.bin')
    open(out, 'wb').write(manifest)
    xuid = manifest[0x380:0x388].hex().upper()
    print(f'{out}: manifest do avatar (XUID {xuid})')

if __name__ == '__main__':
    main()
