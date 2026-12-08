#!/usr/bin/env python3
"""Imports an Xbox 360 profile as a nacho-recomp profile.

Usage:
  python tools/import_profile.py "<...>/E000XXXXXXXXXXXX" --gamertag NAME [--profiles profiles]
  python tools/import_profile.py "<...>/E000XXXXXXXXXXXX" --gamertag NAME --picture-only

The profile package (STFS, named after its XUID) comes from the console's hard drive:
Content/E000XXXXXXXXXXXX/FFFE07D1/00010000/E000XXXXXXXXXXXX.

Writes profiles/<gamertag>/:
  profile.toml   the gamertag and XUID the game will see
  manifest.bin   the profile's avatar (setting 0x63E80044 of FFFE07D1.gpd)
  gamerpic.txt, gamerpic.png
                 the profile's gamer picture: its key (setting 0x4064000F) and the
                 picture itself (image 0x8000 of FFFE07D1.gpd)
  achievements.toml
                 the Doritos Crash Course achievements already earned, when the
                 profile has played it (58410A71.gpd); the game picks them up the
                 first time the profile signs in

--picture-only gives a profile imported before the gamer pictures its picture,
and changes nothing else.
"""
import argparse, os, re, struct, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from stfs_extract import STFS

TITLE_ID = '58410A71'
AVATAR_INFO_1 = 0x63E80044  # XPROFILE_GAMERCARD_AVATAR_INFO_1
PICTURE_KEY = 0x4064000F    # XPROFILE_GAMERCARD_PICTURE_KEY
GAMER_PICTURE = 0x8000      # the dashboard GPD's image: the profile's gamer picture
PNG = b'\x89PNG\r\n\x1a\n'
EARNED = 0x00020000         # achievement flag: earned


def extract_one(package, name, out_path):
    s = STFS(package)
    for e in s.file_table():
        if e['name'].upper() == name.upper() and not e['dir']:
            s.extract_file(e, out_path)
            return True
    return False


def read_from_package(package, name):
    with tempfile.TemporaryDirectory() as td:
        tmp = os.path.join(td, name)
        if not extract_one(package, name, tmp):
            return None
        return open(tmp, 'rb').read()


def gpd_entries(gpd):
    """(namespace, id, bytes) for each entry of an XDBF (GPD) file."""
    magic, _, tsize, tcount, fsize, _ = struct.unpack_from('>4sIIIII', gpd, 0)
    if magic != b'XDBF':
        return
    base = 0x18 + tsize * 0x12 + fsize * 8
    for i in range(tcount):
        ns, eid, off, ln = struct.unpack_from('>HQII', gpd, 0x18 + i * 0x12)
        yield ns, eid, gpd[base + off:base + off + ln]


def avatar_manifest(gpd):
    for ns, eid, data in gpd_entries(gpd):
        if ns == 3 and eid == AVATAR_INFO_1:
            size = struct.unpack_from('>I', data, 0x10)[0]
            return data[0x18:0x18 + min(size, 1000)].ljust(1000, b'\0')
    return None


def gamer_picture(gpd):
    """(key, png) of the profile's gamer picture; either can be None."""
    key = png = None
    for ns, eid, data in gpd_entries(gpd):
        if ns == 3 and eid == PICTURE_KEY and len(data) >= 0x18:
            size = struct.unpack_from('>I', data, 0x10)[0]
            text = data[0x18:0x18 + size].decode('utf-16-be', 'ignore').split('\0', 1)[0]
            if re.fullmatch(r'[0-9A-Fa-f]{24}', text.strip()):
                key = text.strip().lower()
        elif ns == 2 and eid == GAMER_PICTURE and data[:8] == PNG:
            png = data
    return key, png


def write_picture(out, dash):
    key, png = gamer_picture(dash) if dash else (None, None)
    if not key or not png:
        print('  gamer picture: none in the profile, it shows its avatar')
        return
    open(os.path.join(out, 'gamerpic.png'), 'wb').write(png)
    with open(os.path.join(out, 'gamerpic.txt'), 'w', newline='\n') as f:
        f.write(key + '\n')
    print(f'  gamer picture: {key}')


def earned_achievements(gpd):
    """{id: filetime} of the achievements a title GPD marks as earned."""
    earned = {}
    for ns, eid, data in gpd_entries(gpd):
        if ns != 1 or len(data) < 0x1C:
            continue
        _, ach_id, _, _, flags, filetime = struct.unpack_from('>IIIiIQ', data, 0)
        if flags & EARNED:
            earned[ach_id] = filetime
    return earned


def header_text(raw, offset, length):
    text = raw[offset:offset + length].decode('utf-16-be', 'ignore')
    return text.split('\0', 1)[0].strip()


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('profile', help='Xbox 360 profile package (E000...)')
    ap.add_argument('--profiles', default='profiles', help='the profiles folder (default: profiles)')
    ap.add_argument('--gamertag', help='use this gamertag instead of the profile\'s')
    ap.add_argument('--picture-only', action='store_true',
                    help='only give the gamer picture to a profile imported before')
    a = ap.parse_args()

    raw = open(a.profile, 'rb').read(0x1000)
    if raw[:4] not in (b'CON ', b'LIVE', b'PIRS'):
        sys.exit(f'{a.profile} is not an STFS package (CON/LIVE/PIRS)')

    # The gamertag lives in the profile's encrypted Account file; some tools
    # copy it to the package's display name. The profile ID (0x371) is the
    # XUID, else the XUID in the avatar manifest or the file name.
    gamertag = a.gamertag or header_text(raw, 0x411, 0x80)
    xuid = struct.unpack_from('>Q', raw, 0x371)[0]

    dash = read_from_package(a.profile, 'FFFE07D1.gpd')
    manifest = avatar_manifest(dash) if dash else None
    if not xuid and manifest:
        xuid = struct.unpack_from('>Q', manifest, 0x380)[0]
    name = os.path.basename(a.profile)
    if not xuid and re.fullmatch(r'[0-9A-Fa-f]{16}', name):
        xuid = int(name, 16)
    if not gamertag:
        sys.exit('the gamertag is in the profile\'s encrypted Account file; give it with --gamertag')
    if not re.fullmatch(r'[A-Za-z][A-Za-z0-9 ]{0,14}', gamertag):
        sys.exit(f'"{gamertag}" can\'t name a profile here (1 to 15 letters, digits and spaces, '
                 'starting with a letter); give another with --gamertag')
    if not xuid or xuid & 0x00C0000000000000:
        sys.exit('the profile has no usable XUID')

    out = os.path.join(a.profiles, gamertag)
    if a.picture_only:
        if not os.path.exists(os.path.join(out, 'profile.toml')):
            sys.exit(f'{out} is not a profile; import it without --picture-only')
        print(f'{out}: {gamertag}')
        write_picture(out, dash)
        return
    if os.path.exists(os.path.join(out, 'profile.toml')):
        sys.exit(f'{out} already exists; delete it first or pick another --gamertag')
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, 'profile.toml'), 'w', newline='\n') as f:
        f.write(f'gamertag = "{gamertag}"\nxuid = "{xuid:016X}"\n')
    print(f'{out}: {gamertag} ({xuid:016X})')

    if manifest:
        open(os.path.join(out, 'manifest.bin'), 'wb').write(manifest)
        print('  avatar: manifest.bin')
    else:
        print('  avatar: none in the profile, the game gives it a random one')
    write_picture(out, dash)

    game = read_from_package(a.profile, f'{TITLE_ID}.gpd')
    earned = earned_achievements(game) if game else {}
    if earned:
        with open(os.path.join(out, 'achievements.toml'), 'w', newline='\n') as f:
            f.write('# Achievement unlock state managed by the ReXGlue runtime\n\n')
            for ach_id, filetime in sorted(earned.items()):
                f.write(f'[unlocked.{ach_id}]\nfiletime = {filetime}\n\n')
        print(f'  achievements: {len(earned)} earned')
    else:
        print('  achievements: none earned in Doritos Crash Course')


if __name__ == '__main__':
    main()
