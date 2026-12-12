#!/usr/bin/env python3
"""nacho-recomp's setup, as the launcher runs it.

The launcher's window starts this script and shows what it reports. All the
work on the files happens here, with the tools in tools/, so every command
can also be run and tested without the window:

  python launcher/py/nacho_setup.py status
  python launcher/py/nacho_setup.py toolchain
  python launcher/py/nacho_setup.py inspect "<a package, or a folder to search>"
  python launcher/py/nacho_setup.py awards

Options, before the command:
  --root <dir>   the port's folder (default: two folders above this script)
  --lang pt|en   the language of the texts (default: the system's)

It reports one JSON object per line on stdout, and nothing else goes there:

  {"event": "step", "id": "...", "title": "..."}         a step starts
  {"event": "progress", "value": 0.42, "text": "..."}     how far it is (0 to 1)
  {"event": "log", "text": "..."}                         a line for the log
  {"event": "result", ...}                                what the command found
  {"event": "error", "text": "..."}                       what went wrong
  {"event": "done", "ok": true}                           the last line

The exit code is 0 when it worked.
"""
import argparse, json, locale, os, re, shutil, subprocess, sys, traceback

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
WINDOWS = os.name == 'nt'
PRESET = 'win-amd64' if WINDOWS else 'linux-amd64'
EXE = '.exe' if WINDOWS else ''

TITLE_ID = 0x58410A71          # Doritos Crash Course
DASHBOARD_TITLE_ID = 0xFFFE07D1
SYSTEM_TITLE_ID = 0xFFFE07DF   # the system update's packages

# STFS content types (the header's 0x344)
CONTENT_PROFILE = 0x00010000
CONTENT_ARCADE = 0x000D0000
CONTENT_INSTALLER = 0x000B0000  # title updates and system updates
CONTENT_MARKETPLACE = 0x00000002

LANG = 'en'


# ---------------------------------------------------------------------------
# Talking to the launcher
# ---------------------------------------------------------------------------

def emit(event, **fields):
    fields = {'event': event, **fields}
    sys.stdout.write(json.dumps(fields, ensure_ascii=False) + '\n')
    sys.stdout.flush()


def step(id, title):
    emit('step', id=id, title=title)


def progress(value, text=''):
    emit('progress', value=round(max(0.0, min(1.0, value)), 4), text=text)


def log(text):
    emit('log', text=str(text))


def tr(en, pt):
    """The text in the launcher's language."""
    return pt if LANG == 'pt' else en


class SetupError(Exception):
    """Something the player can fix: shown as it is, without a traceback."""


def system_language():
    if WINDOWS:
        try:
            import ctypes
            lang = ctypes.windll.kernel32.GetUserDefaultUILanguage()
            return 'pt' if (lang & 0x3FF) == 0x16 else 'en'  # LANG_PORTUGUESE
        except Exception:
            pass
    name = os.environ.get('LANG') or (locale.getlocale()[0] or '')
    return 'pt' if name.lower().startswith('pt') else 'en'


# ---------------------------------------------------------------------------
# The port's folder
# ---------------------------------------------------------------------------

class Paths:
    def __init__(self, root):
        self.root = root
        self.assets = os.path.join(root, 'assets')
        self.xex = os.path.join(self.assets, 'default.xex')
        self.base_xex = os.path.join(self.assets, 'default.base.xex')
        self.metadata = os.path.join(self.assets, 'metadata')
        self.update = os.path.join(root, 'update')
        self.dlc = os.path.join(root, 'dlc')
        self.avatar = os.path.join(root, 'avatar')
        self.sounds = os.path.join(root, 'sounds')
        self.gamerpics = os.path.join(root, 'gamerpics')
        self.profiles = os.path.join(root, 'profiles')
        self.sdk = os.path.join(root, 'rexglue-sdk', 'out', 'install', PRESET)
        self.build = os.path.join(root, 'out', 'build', PRESET)
        self.exe = os.path.join(self.build, 'Release', 'dcc' + EXE)
        self.tools = os.path.join(root, 'tools')

    def sdk_config(self):
        return os.path.join(self.sdk, 'lib', 'cmake', 'rexglue', 'rexglueConfig.cmake')


def count_files(folder, *extensions):
    try:
        return sum(1 for name in os.listdir(folder)
                   if not extensions or name.lower().endswith(extensions))
    except OSError:
        return 0


def installed_dlc(paths):
    """The DLC the game installed (next to dcc.exe), or the packages in dlc/."""
    installed = os.path.join(paths.build, 'Release', 'user', '0000000000000000',
                             '%08X' % TITLE_ID, '00000002')
    return count_files(installed) > 0 or count_files(paths.dlc) > 0


def cmd_status(paths, args):
    """What is ready, and what is missing."""
    profiles = []
    try:
        profiles = sorted(name for name in os.listdir(paths.profiles)
                          if os.path.isfile(os.path.join(paths.profiles, name, 'profile.toml')))
    except OSError:
        pass
    # The last one to play, for the launcher's corner.
    player = {}
    try:
        with open(os.path.join(paths.profiles, 'last.txt'), encoding='utf-8') as f:
            last = f.readline().strip()
        if last in profiles:
            player = {'gamertag': last, 'dir': os.path.join(paths.profiles, last)}
    except OSError:
        pass
    title_image = os.path.join(paths.metadata, 'icons', 'title.png')
    emit('result',
         root=paths.root,
         game=os.path.isfile(paths.xex),
         title_update=os.path.isfile(paths.base_xex),
         achievements=os.path.isdir(paths.metadata),
         dlc=installed_dlc(paths),
         avatar_parts=os.path.isfile(os.path.join(paths.avatar, 'AvatarAssetPack.toc')),
         avatar=os.path.isfile(os.path.join(paths.avatar, 'manifest.bin')),
         avatar_awards=count_files(os.path.join(paths.avatar, 'awards'), '.strb'),
         awards_package=os.path.isfile(os.path.join(paths.update, 'AvatarAwards')),
         sounds=count_files(paths.sounds, '.wav'),
         gamerpics=count_files(paths.gamerpics, '.png'),
         profiles=profiles,
         player=player,
         title_image=title_image if os.path.isfile(title_image) else '',
         sdk=os.path.isfile(paths.sdk_config()),
         built=os.path.isfile(paths.exe),
         exe=paths.exe)


# ---------------------------------------------------------------------------
# The compiler: Visual Studio with Clang, CMake and Ninja
# ---------------------------------------------------------------------------

def run_quiet(command, env=None):
    """A command's output, or None when it can't run."""
    try:
        done = subprocess.run(command, capture_output=True, text=True, env=env, timeout=60,
                              creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
    except (OSError, subprocess.SubprocessError):
        return None
    return done.stdout if done.returncode == 0 else None


def version_of(exe):
    out = run_quiet([exe, '--version'])
    if not out:
        return None
    m = re.search(r'(\d+)\.(\d+)(?:\.(\d+))?', out)
    return m.group(0) if m else out.splitlines()[0]


def find_visual_studio():
    """The newest Visual Studio with the Clang component, or None."""
    if not WINDOWS:
        return None
    vswhere = os.path.join(os.environ.get('ProgramFiles(x86)', r'C:\Program Files (x86)'),
                           'Microsoft Visual Studio', 'Installer', 'vswhere.exe')
    if not os.path.isfile(vswhere):
        return None
    out = run_quiet([vswhere, '-latest', '-prerelease', '-products', '*',
                     '-requires', 'Microsoft.VisualStudio.Component.VC.Llvm.Clang',
                     '-property', 'installationPath'])
    path = (out or '').strip().splitlines()
    return path[0] if path and os.path.isdir(path[0]) else None


def toolchain():
    """Where the compiler and build tools are: a dict the launcher shows."""
    vs = find_visual_studio()
    if vs:
        cmake_dir = os.path.join(vs, 'Common7', 'IDE', 'CommonExtensions', 'Microsoft', 'CMake')
        clang = os.path.join(vs, 'VC', 'Tools', 'Llvm', 'x64', 'bin', 'clang.exe')
        cmake = os.path.join(cmake_dir, 'CMake', 'bin', 'cmake.exe')
        ninja = os.path.join(cmake_dir, 'Ninja', 'ninja.exe')
    else:
        clang = shutil.which('clang-20') or shutil.which('clang')
        cmake = shutil.which('cmake')
        ninja = shutil.which('ninja')
    found = {}
    for name, exe in (('clang', clang), ('cmake', cmake), ('ninja', ninja)):
        if not exe or not os.path.isfile(exe):
            exe = shutil.which(name)  # one on the PATH works too
        found[name] = {'path': exe, 'version': version_of(exe) if exe else None}
    clang_major = int((found['clang']['version'] or '0').split('.')[0])
    missing = []
    if WINDOWS and not vs:
        missing.append(tr('Visual Studio 2026 with "Desktop development with C++" and '
                          '"C++ Clang Compiler for Windows"',
                          'Visual Studio 2026 com "Desenvolvimento para desktop com C++" e '
                          '"Compilador C++ Clang para Windows"'))
    if not found['clang']['version']:
        missing.append('Clang 20+')
    elif clang_major < 20:
        missing.append(tr('Clang 20 or newer (found %s)', 'Clang 20 ou mais novo (achei o %s)')
                       % found['clang']['version'])
    for name in ('cmake', 'ninja'):
        if not found[name]['version']:
            missing.append(name.capitalize())
    return {'visual_studio': vs, **found, 'missing': missing, 'ok': not missing}


def cmd_toolchain(paths, args):
    emit('result', **toolchain())


# ---------------------------------------------------------------------------
# Telling packages apart
# ---------------------------------------------------------------------------

def read_head(path, size=0x1800):
    try:
        with open(path, 'rb') as f:
            return f.read(size)
    except OSError:
        return b''


def be32(data, offset):
    return int.from_bytes(data[offset:offset + 4], 'big')


def stfs_name(head, offset):
    return head[offset:offset + 0x80].decode('utf-16-be', 'replace').split('\0')[0].strip()


def xex_title_id(head):
    """The title ID in an XEX2 header (its execution info), or None."""
    count = be32(head, 0x14)
    for i in range(min(count, 64)):
        key, value = be32(head, 0x18 + i * 8), be32(head, 0x1C + i * 8)
        if key == 0x00040006 and value + 0x10 <= len(head):  # XEX_HEADER_EXECUTION_INFO
            return be32(head, value + 0x0C)
    return None


def identify(path):
    """What a file is, as a dict, or None when it isn't anything the port uses."""
    name = os.path.basename(path)
    head = read_head(path)
    if head[:4] == b'XEX2':
        # The game's default.xex, already out of its package. Its headers
        # end where the image starts (the offset at 0x8).
        head = read_head(path, min(be32(head, 0x08), 0x10000))
        if xex_title_id(head) != TITLE_ID:
            return None
        return {'kind': 'xex', 'path': path, 'name': name, 'title_id': '%08X' % TITLE_ID}
    if head[:4] not in (b'CON ', b'LIVE', b'PIRS') or len(head) < 0x1711:
        return None
    title_id = be32(head, 0x360)
    content = be32(head, 0x344)
    item = {'path': path, 'name': stfs_name(head, 0x411) or name,
            'title_id': '%08X' % title_id, 'content_type': '%08X' % content}
    upper = name.upper()
    if upper.startswith('SU20076000'):
        item['kind'] = 'system_update'      # the console's flash: sounds, gamer pictures
    elif upper == 'FFFE07DF00000002':
        item['kind'] = 'avatar_parts'       # the avatar asset pack
    elif content == CONTENT_PROFILE:
        item['kind'] = 'profile'
    elif title_id == TITLE_ID and content == CONTENT_ARCADE:
        item['kind'] = 'game'
    elif title_id == TITLE_ID and content == CONTENT_INSTALLER:
        item['kind'] = 'title_update'
    elif title_id == TITLE_ID and content == CONTENT_MARKETPLACE:
        item['kind'] = 'dlc'
    else:
        return None
    return item


def search(path, depth=6, limit=4000):
    """The packages in a file or folder: a console's hard drive, a USB stick's
    Content folder, a $SystemUpdate folder..."""
    if os.path.isfile(path):
        item = identify(path)
        return [item] if item else []
    items, seen = [], 0
    for folder, dirs, files in os.walk(path):
        level = os.path.relpath(folder, path).count(os.sep)
        if level >= depth:
            dirs[:] = []
        dirs.sort()
        for name in sorted(files):
            seen += 1
            if seen > limit:
                return items
            full = os.path.join(folder, name)
            try:
                if os.path.getsize(full) < 0x1800:
                    continue
            except OSError:
                continue
            item = identify(full)
            if item:
                items.append(item)
    return items


def cmd_inspect(paths, args):
    target = os.path.abspath(args.path)
    if not os.path.exists(target):
        raise SetupError(tr('%s does not exist', '%s não existe') % target)
    step('inspect', tr('Looking for packages', 'Procurando os pacotes'))
    items = search(target)
    for item in items:
        log('%s: %s' % (item['kind'], item['path']))
    emit('result', items=items)


# ---------------------------------------------------------------------------

# ---------------------------------------------------------------------------
# The avatar items the game awards
# ---------------------------------------------------------------------------

def cmd_awards(paths, args):
    """The avatar items in the title update, for the launcher to draw on avatars."""
    package = os.path.join(paths.update, 'AvatarAwards')
    if not os.path.isfile(package):
        raise SetupError(tr('The title update\'s AvatarAwards is not in update/.',
                            'O AvatarAwards do title update não está em update/.'))
    sys.path.insert(0, paths.tools)
    from prepare_avatar_awards import prepare
    out = os.path.join(paths.avatar, 'awards')
    items = prepare(package, out)
    for key, name in items:
        log('%s  %s' % (key, name))
    emit('result', awards=[{'id': key, 'name': name} for key, name in items], folder=out)


COMMANDS = {
    'status': (cmd_status, 'what is ready and what is missing'),
    'toolchain': (cmd_toolchain, 'where the compiler and build tools are'),
    'inspect': (cmd_inspect, 'what the packages in a file or folder are'),
    'awards': (cmd_awards, 'takes the avatar items the game awards out of the title update'),
}


def main():
    global LANG
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--root', default=ROOT)
    ap.add_argument('--lang', choices=('en', 'pt'))
    sub = ap.add_subparsers(dest='command', required=True)
    for name, (_, help) in COMMANDS.items():
        p = sub.add_parser(name, help=help)
        if name == 'inspect':
            p.add_argument('path')
    args = ap.parse_args()
    LANG = args.lang or system_language()
    paths = Paths(os.path.abspath(args.root))
    try:
        COMMANDS[args.command][0](paths, args)
    except SetupError as e:
        emit('error', text=str(e))
        emit('done', ok=False)
        return 1
    except Exception as e:  # a bug: the launcher shows it, with where it happened
        emit('error', text='%s: %s' % (type(e).__name__, e))
        for line in traceback.format_exc().splitlines():
            log(line)
        emit('done', ok=False)
        return 1
    emit('done', ok=True)
    return 0


if __name__ == '__main__':
    sys.exit(main())
