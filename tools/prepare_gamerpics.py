#!/usr/bin/env python3
"""Takes the console's gamer pictures out of your Xbox 360 system update, for the port.

The guide lets each profile pick a gamer picture: its avatar's, one of the
pictures every Xbox 360 came with, or one the game awarded. The console's
pictures are not part of the port; this copies them from the system update you
already have, the one prepare_avatar.py and prepare_sounds.py read too.

Usage:
  python tools/prepare_gamerpics.py --package "<...>/$SystemUpdate/su20076000_00000000" [--out gamerpics]
  python tools/prepare_gamerpics.py --package "<...>/$SystemUpdate" [--out gamerpics]

  --package  the system update package su20076000_00000000 (a PIRS package with
             the console's flash files), or the $SystemUpdate folder holding it
  --out      where the pictures go (default gamerpics/, next to sounds/)

The pictures are in $flash_xam.xex, the console's system screens: its XUI
resources hold each one at 64x64 as 64_<key>.png, where the key is what a
profile keeps as its picture (fffe07d1 0002 000N 0001 000N: the dashboard's
title ID, then the big and the small picture's IDs). Each is saved as
<key>.png.
"""
import argparse, os, re, sys, tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from stfs_extract import STFS
from apply_title_update import XEX
from prepare_sounds import find_package, xuiz_files

FLASH = '$flash_xam.xex'
PICTURE = re.compile(r'^64_(fffe07d1[0-9a-f]{16})\.png$')


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--package', '--pacote', dest='package', required=True)
    ap.add_argument('--out', '--saida', dest='out', default='gamerpics')
    a = ap.parse_args()

    package = find_package(a.package)
    stfs = STFS(package)
    entries = {e['name']: e for e in stfs.file_table() if not e['dir']}
    if FLASH not in entries:
        sys.exit(f'{os.path.basename(package)} has no {FLASH}: is it the system update '
                 'package (su20076000_00000000)?')
    with tempfile.TemporaryDirectory() as td:
        path = os.path.join(td, 'flash.xex')
        stfs.extract_file(entries[FLASH], path)
        print(f'{FLASH}: decoding...')
        image, _, _ = XEX(open(path, 'rb').read()).decode()
    pictures = {}
    for name, data in xuiz_files(image).items():
        m = PICTURE.match(name.lower())
        if m and data[:8] == b'\x89PNG\r\n\x1a\n':
            pictures[m.group(1)] = data
    if not pictures:
        sys.exit(f'no gamer pictures in {FLASH}')
    os.makedirs(a.out, exist_ok=True)
    for key in sorted(pictures):
        out = os.path.join(a.out, key + '.png')
        with open(out, 'wb') as f:
            f.write(pictures[key])
        print(f'  {out}')
    print(f'{len(pictures)} gamer pictures in {a.out}/')


if __name__ == '__main__':
    main()
