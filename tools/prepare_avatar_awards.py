#!/usr/bin/env python3
"""Takes the avatar items the game awards out of its title update, for the launcher.

The title update brings two avatar items the game awards: a helicopter and a
Union Jack hat. Their packages come inside update/AvatarAwards (a package of
item packages, content type 0x9000), each holding the item's model (an STRB
file, asset_V2.bin) and its icon. The port reads them from there when the game
starts; the launcher, which draws the avatars without the game, reads them
from the files this writes.

Usage:
  python tools/prepare_avatar_awards.py [--package update/AvatarAwards] [--out avatar/awards]

Writes, for each item, by its asset ID (32 hex digits, the ID a manifest
names the item by):
  <ID>.strb   the item's model
  <ID>.png    its icon
and awards.txt, one item a line: the ID, then its name.
"""
import argparse, os, sys, tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from stfs_extract import STFS

ITEM_CONTENT_TYPE = 0x9000
ASSET_ID = 0x3E1  # the item's asset ID, in the header's avatar asset data


def read_items(package):
    """Each item in |package|: (asset ID as bytes, name, STRB bytes, icon bytes or None)."""
    outer = STFS(package)
    items = []
    with tempfile.TemporaryDirectory() as scratch:
        for entry in outer.file_table():
            if entry['dir']:
                continue
            path = os.path.join(scratch, 'item')
            outer.extract_file(entry, path)
            try:
                item = STFS(path)
            except Exception:
                continue
            if item.content_type != ITEM_CONTENT_TYPE:
                item.f.close()
                continue
            asset_id = item.h[ASSET_ID:ASSET_ID + 16]
            files = {e['name'].lower(): e for e in item.file_table() if not e['dir']}
            model = icon = None
            for name, wanted in (('asset_v2.bin', 'model'), ('icon.png', 'icon')):
                if name in files:
                    out = os.path.join(scratch, name)
                    item.extract_file(files[name], out)
                    with open(out, 'rb') as f:
                        data = f.read()
                    if wanted == 'model':
                        model = data
                    else:
                        icon = data
            item.f.close()
            if model and model[:4] == b'STRB':
                items.append((asset_id, item.display_name, model, icon))
    outer.f.close()
    return items


def prepare(package, out):
    """Writes the items of |package| to |out|; returns them (ID hex, name)."""
    items = read_items(package)
    os.makedirs(out, exist_ok=True)
    listed = []
    for asset_id, name, model, icon in items:
        key = asset_id.hex().upper()
        with open(os.path.join(out, key + '.strb'), 'wb') as f:
            f.write(model)
        if icon:
            with open(os.path.join(out, key + '.png'), 'wb') as f:
                f.write(icon)
        listed.append((key, name))
    with open(os.path.join(out, 'awards.txt'), 'w', encoding='utf-8') as f:
        for key, name in listed:
            f.write(f'{key} {name}\n')
    return listed


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--package', '--pacote', dest='package', default=os.path.join('update', 'AvatarAwards'))
    ap.add_argument('--out', '--saida', dest='out', default=os.path.join('avatar', 'awards'))
    a = ap.parse_args()
    if not os.path.isfile(a.package):
        sys.exit(f'{a.package} not found: it comes with the title update (see the README)')
    listed = prepare(a.package, a.out)
    if not listed:
        sys.exit(f'no avatar items in {a.package}')
    for key, name in listed:
        print(f'{key}  {name}')
    print(f'{len(listed)} items in {a.out}')


if __name__ == '__main__':
    main()
