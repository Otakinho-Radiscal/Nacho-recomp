#!/usr/bin/env python3
"""Takes the guide's sounds out of your Xbox 360 system update, for the port's guide.

The guide (Guide button or F1) plays the console's own sounds when they are in
sounds/: opening and closing the guide, flipping its blades, the buttons, and the
chime of an achievement. They are not part of the port; this copies them from
the system update you already have, the one prepare_avatar.py reads too.

Usage:
  python tools/prepare_sounds.py --package "<...>/$SystemUpdate/su20076000_00000000" [--out sounds]
  python tools/prepare_sounds.py --package "<...>/$SystemUpdate" [--out sounds]

  --package  the system update package su20076000_00000000 (a PIRS package with
             the console's flash files), or the $SystemUpdate folder holding it
  --out      where the WAV files go (default sounds/, next to avatar/)

The package's $flash_xam.xex and $flash_hud.xex are decrypted and decompressed
(apply_title_update.py's XEX reader), their XUI resource packages give the XMA
sounds, and XMA becomes WAV with PyAV (pip install av) or ffmpeg on the PATH.
The `cryptography` package makes it faster when installed.
"""
import argparse, glob, io, os, shutil, struct, subprocess, sys, tempfile, wave

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from stfs_extract import STFS
from apply_title_update import XEX

# The flash file each sound is in, and its name there. The WAV keeps the name.
SOUNDS = {
    '$flash_xam.xex': ['HUD_open.xma', 'HUD_close.xma', 'btn_Focus.xma', 'btn_Select.xma',
                       'btn_Back.xma', 'btn_InactiveFocus.xma', 'btn_InactiveSelect.xma',
                       'tab_Switch.xma', 'NotifyPopup.xma'],
    '$flash_hud.xex': ['BladeOpen.xma', 'BladeSwitch_1.xma', 'BladeSwitch_2.xma',
                       'BladeSwitch_3.xma', 'BladeSwitch_4.xma'],
}


def find_package(path):
    if os.path.isdir(path):
        found = sorted(glob.glob(os.path.join(path, 'su*')))
        if not found:
            sys.exit(f'no su* system update package in {path}')
        return found[0]
    return path


def xuiz_files(image):
    """Every file of the XUIZ resource packages in an image: {name: bytes}."""
    files = {}
    at = 0
    while True:
        at = image.find(b'XUIZ', at)
        if at < 0:
            return files
        try:
            dir_size = struct.unpack_from('>I', image, at + 0x10)[0]
            count = struct.unpack_from('>H', image, at + 0x14)[0]
            p = at + 0x16
            base = p + dir_size
            for _ in range(count):
                size, off, name_len = struct.unpack_from('>IIB', image, p)
                name = image[p + 9:p + 9 + name_len].decode('latin-1')
                p += 9 + name_len
                data = bytes(image[base + off:base + off + size])
                files.setdefault(name.replace('\\', '/').split('/')[-1], data)
        except struct.error:
            pass
        at += 4


def xma_to_wav(xma, out_path):
    """Decodes an XMA file (a RIFF with XMA in it) to 16-bit PCM WAV."""
    try:
        import av  # PyAV
    except ImportError:
        av = None
    if av is not None:
        container = av.open(io.BytesIO(xma))
        stream = container.streams.audio[0]
        # The decoder's channels and rate (newer PyAV warns when they're read off the stream).
        codec = stream.codec_context
        channels = 1 if codec.channels == 1 else 2
        rate = codec.rate
        resampler = av.AudioResampler(format='s16', layout='mono' if channels == 1 else 'stereo',
                                      rate=rate)
        pcm = bytearray()
        for frame in container.decode(stream):
            for out in resampler.resample(frame):
                pcm += bytes(out.planes[0])[:out.samples * 2 * channels]
        for out in resampler.resample(None):
            pcm += bytes(out.planes[0])[:out.samples * 2 * channels]
        with wave.open(out_path, 'wb') as w:
            w.setnchannels(channels)
            w.setsampwidth(2)
            w.setframerate(rate)
            w.writeframes(bytes(pcm))
        return
    ffmpeg = shutil.which('ffmpeg')
    if not ffmpeg:
        sys.exit('XMA needs a decoder: pip install av (PyAV), or put ffmpeg on the PATH')
    with tempfile.TemporaryDirectory() as td:
        src = os.path.join(td, 'in.xma')
        open(src, 'wb').write(xma)
        # No console window of its own (run from the launcher, there would be
        # one popping up for each sound); what it says goes out through ours.
        done = subprocess.run([ffmpeg, '-v', 'error', '-y', '-i', src, '-acodec', 'pcm_s16le', out_path],
                              stdin=subprocess.DEVNULL, capture_output=True, text=True,
                              errors='replace',
                              creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
        if done.stderr.strip():
            print(done.stderr.strip())
        if done.returncode != 0:
            sys.exit(f'ffmpeg could not decode {os.path.basename(out_path)} ({done.returncode})')


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--package', '--pacote', dest='package', required=True)
    ap.add_argument('--out', '--saida', dest='out', default='sounds')
    a = ap.parse_args()

    package = find_package(a.package)
    stfs = STFS(package)
    entries = {e['name']: e for e in stfs.file_table() if not e['dir']}
    os.makedirs(a.out, exist_ok=True)
    written = 0
    with tempfile.TemporaryDirectory() as td:
        for flash, names in SOUNDS.items():
            if flash not in entries:
                sys.exit(f'{os.path.basename(package)} has no {flash}: is it the system update '
                         'package (su20076000_00000000)?')
            path = os.path.join(td, 'flash.xex')
            stfs.extract_file(entries[flash], path)
            print(f'{flash}: decoding...')
            image, _, _ = XEX(open(path, 'rb').read()).decode()
            files = xuiz_files(image)
            for name in names:
                if name not in files:
                    print(f'  {name}: not found')
                    continue
                out = os.path.join(a.out, name[:-4] + '.wav')
                xma_to_wav(files[name], out)
                written += 1
                print(f'  {out}')
    total = sum(len(n) for n in SOUNDS.values())
    print(f'{written} of {total} sounds in {a.out}/')
    if written < total:
        sys.exit(1)


if __name__ == '__main__':
    main()
