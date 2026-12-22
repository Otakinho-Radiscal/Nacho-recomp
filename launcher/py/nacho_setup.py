#!/usr/bin/env python3
"""nacho-recomp's setup, as the launcher runs it.

The launcher's window starts this script and shows what it reports. All the
work on the files happens here, with the tools in tools/, so every command
can also be run and tested without the window:

  python launcher/py/nacho_setup.py status
  python launcher/py/nacho_setup.py toolchain
  python launcher/py/nacho_setup.py inspect "<a package, or a folder to search>"
  python launcher/py/nacho_setup.py prepare "<a package, or a folder to search>" [--gamertag NAME]
  python launcher/py/nacho_setup.py build
  python launcher/py/nacho_setup.py awards
  python launcher/py/nacho_setup.py report [--failed COMMAND --error TEXT] [--version VERSION]
  python launcher/py/nacho_setup.py compiler
  python launcher/py/nacho_setup.py update [--install]

Options, before the command:
  --root <dir>   the port's folder (default: two folders above this script)
  --lang pt|en   the language of the texts (default: the system's)
  --launcher-version <v>   the launcher's version (v1.0.0): what update
                 compares with the newest release, and what build keeps

It reports one JSON object per line on stdout, and nothing else goes there:

  {"event": "step", "id": "...", "title": "..."}         a step starts
  {"event": "progress", "value": 0.42, "text": "..."}     how far it is (0 to 1)
  {"event": "log", "text": "..."}                         a line for the log
  {"event": "result", ...}                                what the command found
  {"event": "error", "text": "..."}                       what went wrong
  {"event": "done", "ok": true}                           the last line

The exit code is 0 when it worked. prepare, build, awards and compiler also
write all they say, as text, to logs/<command>.log in the port's folder.
"""
import argparse, filecmp, glob, hashlib, importlib.util, json, locale, os, platform, re, shutil, stat, subprocess, sys, sysconfig, tempfile, time, traceback, urllib.error, urllib.parse, urllib.request, zipfile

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
LAUNCHER_VERSION = ''   # the launcher's (--launcher-version), v1.0.0 for a release

# The port's releases on GitHub, for update.
REPO = 'Otakinho-Radiscal/Nacho-recomp'


# ---------------------------------------------------------------------------
# Talking to the launcher
# ---------------------------------------------------------------------------

LOG_FILE = None   # logs/<command>.log, for the commands that do work
LOG_NAME = None   # its path as the player sees it, from the port's folder


def write_log(text):
    if LOG_FILE:
        try:
            LOG_FILE.write(text + '\n')
        except (OSError, ValueError):
            pass


def emit(event, **fields):
    fields = {'event': event, **fields}
    sys.stdout.write(json.dumps(fields, ensure_ascii=False) + '\n')
    sys.stdout.flush()
    if event == 'log':
        write_log(fields['text'])
    elif event == 'step':
        write_log('== %s' % fields['title'])
    elif event == 'error':
        write_log('!! %s' % fields['text'])
    elif event in ('result', 'done'):
        write_log('%s: %s' % (event, json.dumps({k: v for k, v in fields.items() if k != 'event'},
                                                 ensure_ascii=False)))


def open_log(root, command):
    """logs/<command>.log in the port's folder: all the command says, the
    lines the window only shows as the progress bar too, so a build that
    failed can be read whole afterwards. The run before is kept as
    <command>.previous.log."""
    global LOG_FILE, LOG_NAME
    folder = os.path.join(root, 'logs')
    path = os.path.join(folder, command + '.log')
    try:
        os.makedirs(folder, exist_ok=True)
        if os.path.isfile(path):
            os.replace(path, os.path.join(folder, command + '.previous.log'))
        LOG_FILE = open(path, 'w', encoding='utf-8', errors='replace', buffering=1)
    except OSError:
        return  # a folder it can't write to: the window still shows everything
    LOG_NAME = os.path.join('logs', command + '.log')
    write_log('nacho_setup.py %s, %s' % (' '.join(sys.argv[1:]), time.strftime('%Y-%m-%d %H:%M:%S')))
    write_log('Python %s, %s' % (sys.version.split()[0], sys.executable))


def step(id, title):
    emit('step', id=id, title=title)


def progress(value, text='', remaining=None):
    """How far it is, and |remaining|, the seconds it thinks are left, when it
    can tell."""
    fields = {'value': round(max(0.0, min(1.0, value)), 4), 'text': text}
    if remaining is not None:
        fields['remaining'] = int(round(max(0.0, remaining)))
    emit('progress', **fields)


def duration(seconds):
    """12 min 30 s, 1 h 05 min, 40 s."""
    seconds = int(round(seconds))
    if seconds >= 3600:
        return '%d h %02d min' % (seconds // 3600, seconds % 3600 // 60)
    if seconds >= 60:
        return '%d min %02d s' % (seconds // 60, seconds % 60)
    return '%d s' % seconds


def log(text):
    emit('log', text=str(text))


def tr(en, pt):
    """The text in the launcher's language."""
    return pt if LANG == 'pt' else en


class SetupError(Exception):
    """Something the player can fix: shown as it is, without a traceback."""


class GameOpen(SetupError):
    """dcc.exe is running: its folder can't be written, nor cleaned."""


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
        self.logs = os.path.join(root, 'logs')
        # What the game keeps: the saves, the profiles' game data, the DLC it
        # installed and the shader cache (user/), its settings (dcc.toml) and
        # its logs, in the port's folder. Before 0.1.5 they were next to
        # dcc.exe, inside the build; the game moves them the first time it runs.
        self.user = os.path.join(root, 'user')
        self.settings = os.path.join(root, 'dcc.toml')
        self.exe_dir = os.path.dirname(self.exe)

    def sdk_config(self):
        return os.path.join(self.sdk, 'lib', 'cmake', 'rexglue', 'rexglueConfig.cmake')


def count_files(folder, *extensions):
    try:
        return sum(1 for name in os.listdir(folder)
                   if not extensions or name.lower().endswith(extensions))
    except OSError:
        return 0


def installed_dlc(paths):
    """The DLC the game installed (in user/, or next to dcc.exe before 0.1.5),
    or the packages in dlc/."""
    for user in (paths.user, os.path.join(paths.exe_dir, 'user')):
        if count_files(os.path.join(user, '0000000000000000', '%08X' % TITLE_ID, '00000002')):
            return True
    return count_files(paths.dlc) > 0


def status(paths):
    """What is ready, and what is missing, as a dict."""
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
    return dict(
         root=paths.root,
         game=os.path.isfile(paths.xex),
         title_update=os.path.isfile(paths.base_xex),
         achievements=achievements_current(paths),
         xex_version=xex_version(paths.xex),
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
         outdated=build_outdated(paths),
         exe=paths.exe,
         settings=any(os.path.isfile(p) for p in settings_files(paths)))


def cmd_status(paths, args):
    """What is ready, and what is missing."""
    emit('result', **status(paths))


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
# Getting the compiler: Microsoft's own installer, with the parts selected
# ---------------------------------------------------------------------------

# Microsoft's small installer of Visual Studio 2026's Build Tools (the
# compilers without the IDE). It downloads the rest from Microsoft.
BUILD_TOOLS = 'https://aka.ms/vs/18/stable/vs_buildtools.exe'
CLANG = 'Microsoft.VisualStudio.Component.VC.Llvm.Clang'


def visual_studio_instances():
    """The Visual Studios installed (any edition, Build Tools too), newest first,
    as vswhere describes them."""
    vswhere = os.path.join(os.environ.get('ProgramFiles(x86)', r'C:\Program Files (x86)'),
                           'Microsoft Visual Studio', 'Installer', 'vswhere.exe')
    if not os.path.isfile(vswhere):
        return []
    try:
        done = subprocess.run([vswhere, '-all', '-prerelease', '-products', '*', '-format', 'json', '-utf8'],
                              capture_output=True, timeout=60, creationflags=NO_WINDOW)
        found = json.loads(done.stdout.decode('utf-8', 'replace') or '[]')
    except (OSError, subprocess.SubprocessError, ValueError):
        return []
    version = lambda i: tuple(int(n) for n in re.findall(r'\d+', i.get('installationVersion', '0'))[:3])
    return sorted(found, key=version, reverse=True)


def signed_by_microsoft(path):
    """Whether Windows finds a valid signature of Microsoft's on |path|."""
    powershell = os.path.join(os.environ.get('SystemRoot', r'C:\Windows'), 'System32',
                              'WindowsPowerShell', 'v1.0', 'powershell.exe')
    out = run_quiet([powershell, '-NoProfile', '-NonInteractive', '-Command',
                     "$s = Get-AuthenticodeSignature -LiteralPath '%s'; "
                     "'{0}|{1}' -f $s.Status, $s.SignerCertificate.Subject" % path.replace("'", "''")])
    status, _, subject = (out or '').strip().partition('|')
    return status == 'Valid' and 'O=Microsoft Corporation' in subject


def cmd_compiler(paths, args):
    """Opens Microsoft's installer with what the build needs selected: the C++
    build tools, CMake and Clang. A Visual Studio 2026 already installed gets
    them added to it; else Visual Studio 2026's Build Tools come. The player
    accepts Microsoft's license in Microsoft's installer and clicks Install:
    nothing of Microsoft's comes with the port, and nothing is installed here."""
    if not WINDOWS:
        raise SetupError(tr('Microsoft\'s installer is for Windows.', 'O instalador da Microsoft é para Windows.'))
    step('find', tr('Looking for Visual Studio', 'Procurando o Visual Studio'))
    if toolchain()['ok']:
        emit('result', opened=False, lines=[tr('The compiler is already here.', 'O compilador já está aqui.')])
        return
    # A Visual Studio 2026 (version 18) takes the parts it lacks; an older one
    # can't have Clang 20, so the Build Tools 2026 go beside it.
    instance = next((i for i in visual_studio_instances()
                     if i.get('installationVersion', '').split('.')[0].isdigit()
                     and int(i['installationVersion'].split('.')[0]) >= 18), None)
    build_tools = not instance or instance.get('productId') == 'Microsoft.VisualStudio.Product.BuildTools'
    workload = ('Microsoft.VisualStudio.Workload.VCTools' if build_tools
                else 'Microsoft.VisualStudio.Workload.NativeDesktop')
    parts = ['--add', workload + ';includeRecommended', '--add', CLANG]
    installer = os.path.join(os.environ.get('ProgramFiles(x86)', r'C:\Program Files (x86)'),
                             'Microsoft Visual Studio', 'Installer', 'setup.exe')
    if instance and os.path.isfile(installer):
        program, arguments = installer, ['modify', '--installPath', instance['installationPath']] + parts
        log(tr('Adding to %s', 'Acrescentando ao %s') % instance.get('displayName', instance['installationPath']))
        click = tr('Modify', 'Modificar')
    else:
        step('download', tr('Downloading Microsoft\'s installer', 'Baixando o instalador da Microsoft'))
        folder = os.path.join(tempfile.gettempdir(), 'nacho-recomp')
        os.makedirs(folder, exist_ok=True)
        program = os.path.join(folder, 'vs_buildtools.exe')
        try:
            with urllib.request.urlopen(BUILD_TOOLS, timeout=120) as r, open(program, 'wb') as f:
                shutil.copyfileobj(r, f)
        except OSError as e:
            raise SetupError(tr('Microsoft\'s site did not answer (%s): is there internet?',
                                'O site da Microsoft não respondeu (%s): tem internet?') % e)
        if not signed_by_microsoft(program):
            raise SetupError(tr('The installer that came is not signed by Microsoft: it was not opened.',
                                'O instalador que veio não é assinado pela Microsoft: ele não foi aberto.'))
        arguments = parts
        click = tr('Install', 'Instalar')
    step('open', tr('Opening Microsoft\'s installer', 'Abrindo o instalador da Microsoft'))
    log('%s %s' % (os.path.basename(program), subprocess.list2cmdline(arguments)))
    # Through the shell, as a double click would: Windows asks the player to
    # let it make changes (it installs for the whole computer).
    try:
        os.startfile(program, 'open', subprocess.list2cmdline(arguments))
    except OSError as e:
        raise SetupError(tr('Microsoft\'s installer did not open: %s', 'O instalador da Microsoft não abriu: %s') % e)
    emit('result', opened=True, lines=[
        tr('Microsoft\'s installer is open, with C++ and Clang selected.',
           'O instalador da Microsoft está aberto, com o C++ e o Clang marcados.'),
        tr('Click %s there: Microsoft\'s license is the one you accept. It takes a few GB.',
           'Clique em %s lá: a licença que você aceita é a da Microsoft. São alguns GB.') % click,
        tr('When it is done, come back here: the launcher checks again by itself.',
           'Quando terminar, volte aqui: o launcher confere de novo sozinho.')])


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


# The versions of default.xex the port builds, and the title updates that bring
# the game to them, the most recent first. The package names are the other way
# round: tu00000002_00000000 is the first update and tu00000001_00000000 the second.
KNOWN_VERSIONS = ('0.0.0.2', '0.0.1.2', '0.0.2.2')
TITLE_UPDATES = ('0.0.2.2', '0.0.1.2')


def version_text(v):
    return '%d.%d.%d.%d' % (v >> 28, (v >> 24) & 0xF, (v >> 8) & 0xFFFF, v & 0xFF)


def xex_version(path):
    """The version in an XEX's execution info, as '0.0.2.2', or None."""
    try:
        head = read_head(path, 0x40)
        if head[:4] != b'XEX2':
            return None
        head = read_head(path, min(be32(head, 0x08), 0x10000))
    except OSError:
        return None
    for i in range(min(be32(head, 0x14), 64)):
        key, value = be32(head, 0x18 + i * 8), be32(head, 0x1C + i * 8)
        if key == 0x00040006 and value + 0x10 <= len(head):  # XEX_HEADER_EXECUTION_INFO
            return version_text(be32(head, value + 4))
    return None


def title_update_target(path):
    """The version a title update package brings the game to, from its patch's
    header (default.xexp's delta descriptor), without applying it; or None."""
    try:
        tools = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools'))
        if tools not in sys.path:
            sys.path.insert(0, tools)  # this script is in launcher/py/ of the port's folder
        from stfs_extract import STFS
        pkg = STFS(path)
        entry = next((e for e in pkg.file_table() if not e['dir'] and e['name'].lower() == 'default.xexp'),
                     None)
        if entry is None:
            return None
        with tempfile.TemporaryDirectory() as scratch:
            out = os.path.join(scratch, 'default.xexp')
            pkg.extract_file(entry, out)
            head = read_head(out, 0x40)
            head = read_head(out, min(be32(head, 0x08), 0x10000))
    except Exception:  # a package it can't read: no version, so it isn't used
        return None
    for i in range(min(be32(head, 0x14), 64)):
        key, value = be32(head, 0x18 + i * 8), be32(head, 0x1C + i * 8)
        if key == 0x000005FF and value + 12 <= len(head):  # XEX_HEADER_DELTA_PATCH_DESCRIPTOR
            return version_text(be32(head, value + 4))  # target version; the source is at +8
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
        item['version'] = title_update_target(path)  # the version it brings the game to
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
# Running the tools and the build
# ---------------------------------------------------------------------------

NO_WINDOW = getattr(subprocess, 'CREATE_NO_WINDOW', 0)


def console_python():
    """The Python the tools run with. The launcher starts this script with
    pythonw, which has no console: a tool run with pythonw too that starts a
    console program (prepare_sounds.py's ffmpeg) gets a new console window for
    each one, popping up on the screen. python.exe, started with NO_WINDOW,
    gets a console nobody sees, and everything it starts shares that one."""
    exe = sys.executable
    if os.path.basename(exe).lower() == 'pythonw.exe':
        console = os.path.join(os.path.dirname(exe), 'python.exe')
        if os.path.isfile(console):
            return console
    return exe


PYTHON = console_python()


def run_streamed(command, cwd, env=None, on_line=None):
    """Runs |command|, every line it prints going to the log, or to |on_line|
    when it takes it (returns True). Raises SetupError when it fails; its last
    lines are in the log above."""
    name = os.path.basename(command[0])
    if command[0] in (sys.executable, PYTHON) and len(command) > 4:
        name = os.path.basename(command[4])  # the tool, not python
    try:
        process = subprocess.Popen(command, cwd=cwd, env=env, stdin=subprocess.DEVNULL,
                                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                   creationflags=NO_WINDOW)
    except OSError as e:
        raise SetupError(tr('%s did not start: %s', '%s não abriu: %s') % (name, e))
    last = []
    for raw in process.stdout:
        line = raw.decode('utf-8', 'replace').rstrip()
        if not line:
            continue
        last = (last + [line])[-20:]
        if on_line and on_line(line):
            write_log(line)  # the window shows it as the bar; the file keeps it
        else:
            log(line)
    code = process.wait()
    if code != 0:
        if any('permission denied' in l.lower() and 'dcc' in l.lower() for l in last):
            raise GameOpen(tr('dcc.exe is open: close the game and try again.',
                              'O dcc.exe está aberto: feche o jogo e tente de novo.'))
        raise SetupError(tr('%s stopped with an error (%s).', '%s parou com um erro (%s).')
                         % (name, exit_code_text(code)))


# The codes Windows ends a program with when it crashes, as NTSTATUS values.
CRASH_CODES = {
    0xC0000005: ('an access violation', 'um acesso inválido à memória'),
    0xC000001D: ('an instruction this CPU doesn\'t have', 'uma instrução que esta CPU não tem'),
    0xC00000FD: ('a stack overflow', 'um estouro de pilha'),
    0xC000007B: ('a DLL for another kind of Windows', 'uma DLL de outro tipo de Windows'),
    0xC0000135: ('a DLL that wasn\'t found', 'uma DLL que não foi encontrada'),
    0xC0000142: ('a DLL that failed to start', 'uma DLL que não conseguiu iniciar'),
    0xC0000374: ('a damaged heap', 'uma memória (heap) corrompida'),
    0xC0000409: ('a fail fast (stack buffer overrun)', 'um fail fast (estouro de buffer)'),
}


def exit_code_text(code):
    """An exit code as a person can look it up: 0xC0000005 (an access
    violation) for a crash, the number otherwise."""
    if code < 0:
        code &= 0xFFFFFFFF
    if code < 0xC0000000:
        return str(code)
    what = CRASH_CODES.get(code)
    return '0x%08X, %s' % (code, tr(*what)) if what else '0x%08X' % code


def run_tool(paths, script, *args):
    """One of the tools in tools/, as the README runs it, from the port's folder."""
    run_streamed([PYTHON, '-X', 'utf8', '-u', os.path.join(paths.tools, script), *args],
                 cwd=paths.root)


def rexglue(paths):
    """The SDK's rexglue program, or None."""
    exe = os.path.join(paths.sdk, 'bin', 'rexglue' + EXE)
    return exe if os.path.isfile(exe) else None


def achievements_current(paths):
    """Whether assets/metadata/achievements.toml is there and read from the
    default.xex there now (the second title update has three more than the first)."""
    toml = os.path.join(paths.metadata, 'achievements.toml')
    try:
        return os.path.getmtime(toml) >= os.path.getmtime(paths.xex)
    except OSError:
        return os.path.isfile(toml)


def make_achievements(paths):
    """The achievements' names and pictures for the game's screen
    (assets/metadata), from default.xex. False without the SDK."""
    exe = rexglue(paths)
    if not exe:
        return False
    run_streamed([exe, 'init', 'achievements', paths.xex, paths.metadata], cwd=paths.root)
    return True


# ---------------------------------------------------------------------------
# Preparing the game's files
# ---------------------------------------------------------------------------

class Outcome:
    """What a step did, for the summary: done, skipped (and why) or left out."""
    def __init__(self):
        self.lines = []
        self.done = []

    def did(self, what, how):
        self.done.append(what)
        self.lines.append('+ %s: %s' % (what, how))
        log('+ %s: %s' % (what, how))

    def skipped(self, what, why):
        self.lines.append('- %s: %s' % (what, why))
        log('- %s: %s' % (what, why))


def prepare_game(paths, item, out):
    what = tr('The game', 'O jogo')
    if os.path.isfile(paths.xex):
        return out.skipped(what, tr('already in assets/', 'já está em assets/'))
    # Into a folder of its own first, then moved in with default.xex last: a
    # stop halfway (Cancel) doesn't leave what looks like a game in assets/.
    partial = os.path.join(paths.root, 'assets.partial')
    shutil.rmtree(partial, ignore_errors=True)
    if item['kind'] == 'xex':
        # Already out of its package: the folder it is in is the game.
        shutil.copytree(os.path.dirname(item['path']), partial)
    else:
        run_tool(paths, 'stfs_extract.py', item['path'], partial)
    os.makedirs(paths.assets, exist_ok=True)
    names = sorted(os.listdir(partial), key=lambda n: n.lower() == 'default.xex')
    for name in names:
        target = os.path.join(paths.assets, name)
        if os.path.isdir(target):
            shutil.rmtree(target)
        elif os.path.exists(target):
            os.remove(target)
        shutil.move(os.path.join(partial, name), target)
    shutil.rmtree(partial, ignore_errors=True)
    out.did(what, tr('extracted to assets/', 'extraído em assets/'))


def pick_title_update(updates):
    """Of the title updates found, the one to apply: the most recent the port
    knows. None when it knows none of them."""
    for version in TITLE_UPDATES:
        for item in updates:
            if item.get('version') == version:
                return item
    return None


def prepare_title_update(paths, item, out):
    """Applies |item| to the original default.xex. Another update applied
    before (one the port doesn't know, or the first when the second is here)
    is replaced: apply_title_update.py patches default.base.xex, the original."""
    what = tr('The title update', 'O title update')
    if not os.path.isfile(paths.xex):
        return out.skipped(what, tr('the game is needed first', 'precisa do jogo antes'))
    target = item['version']
    current = xex_version(paths.xex) if os.path.isfile(paths.base_xex) else None
    if current == target:
        return out.skipped(what, tr('already applied (version %s)', 'já aplicado (versão %s)') % target)
    if current in TITLE_UPDATES and TITLE_UPDATES.index(current) < TITLE_UPDATES.index(target):
        return out.skipped(what, tr('a more recent one is already applied (version %s)',
                                    'um mais recente já está aplicado (versão %s)') % current)
    add_cryptography(paths)
    run_tool(paths, 'apply_title_update.py', item['path'], '--xex', paths.xex,
             '--update-dir', paths.update)
    out.did(what, tr('applied: the game is now version %s', 'aplicado: o jogo agora é a versão %s') % target)


def skip_title_updates(paths, updates, out):
    """Title updates the port doesn't know: none is applied, and one applied
    before that it doesn't know either is taken off (the original comes back)."""
    what = tr('The title update', 'O title update')
    versions = ', '.join(sorted({item.get('version') or '?' for item in updates}))
    current = xex_version(paths.xex)
    if os.path.isfile(paths.base_xex) and current not in KNOWN_VERSIONS:
        run_tool(paths, 'apply_title_update.py', '--revert', '--xex', paths.xex,
                 '--update-dir', paths.update)
    out.skipped(what, tr('version %s, which the port doesn\'t know yet (it knows %s); the game works '
                         'without it' % (versions, ' and '.join(TITLE_UPDATES[::-1])),
                         'versão %s, que o port ainda não conhece (ele conhece %s); o jogo funciona '
                         'sem ele' % (versions, ' e '.join(TITLE_UPDATES[::-1]))))


def prepare_dlc(paths, item, out):
    what = tr('City Lights', 'City Lights')
    target = os.path.join(paths.dlc, os.path.basename(item['path']))
    if installed_dlc(paths) or (os.path.isfile(target) and
                                os.path.getsize(target) == os.path.getsize(item['path'])):
        return out.skipped(what, tr('already there', 'já está lá'))
    os.makedirs(paths.dlc, exist_ok=True)
    shutil.copyfile(item['path'], target)
    out.did(what, tr('copied to dlc/', 'copiada em dlc/'))


def prepare_avatar_parts(paths, item, out):
    what = tr('The avatar parts', 'As peças de avatar')
    toc = os.path.join(paths.avatar, 'AvatarAssetPack.toc')
    if os.path.isfile(toc):
        return out.skipped(what, tr('already in avatar/', 'já estão em avatar/'))
    sys.path.insert(0, paths.tools)
    from prepare_avatar import extract_one, TOC_V2, TOC_V3
    os.makedirs(paths.avatar, exist_ok=True)
    if not extract_one(item['path'], 'AvatarAssetPack.toc', toc):
        raise SetupError(tr('There is no AvatarAssetPack.toc in %s', 'Não tem AvatarAssetPack.toc em %s')
                         % os.path.basename(item['path']))
    with open(toc, 'rb') as f:
        if f.read(16) not in (TOC_V2, TOC_V3):
            os.remove(toc)
            raise SetupError(tr('That AvatarAssetPack.toc is of a version the port does not read.',
                                'Esse AvatarAssetPack.toc é de uma versão que o port não lê.'))
    out.did(what, tr('in avatar/', 'em avatar/'))


def can_decode_xma():
    """Whether prepare_sounds.py can turn XMA into WAV: PyAV, or ffmpeg."""
    importlib.invalidate_caches()
    return importlib.util.find_spec('av') is not None or shutil.which('ffmpeg') is not None


def embedded_python(paths):
    """Whether this is the launcher's own Python (launcher/python/, from the
    release): the one the launcher may add packages to."""
    own = os.path.normcase(os.path.abspath(os.path.join(paths.root, 'launcher', 'python')))
    return os.path.normcase(os.path.abspath(sys.prefix)) == own


def wheel_fits(name):
    """Whether a wheel's file name (name-version-python-abi-platform.whl)
    fits this Python: built for its version, for the stable ABI of an
    earlier 3.x, or pure; and for this platform."""
    parts = name[:-4].split('-')
    if len(parts) < 5:
        return 0
    py, abi, platform = parts[-3], parts[-2], parts[-1]
    this = 'cp%d%d' % sys.version_info[:2]
    here = sysconfig.get_platform().replace('-', '_').replace('.', '_')  # win_amd64, linux_x86_64
    if platform == 'any':
        fits_platform = True
    elif here.startswith('linux'):
        arch = here.split('_', 1)[1]
        fits_platform = any(p.startswith('manylinux') and p.endswith(arch) for p in platform.split('.'))
    else:
        fits_platform = here in platform.split('.')
    if not fits_platform:
        return 0
    if this in py.split('.') and abi in (this, 'abi3', 'none'):
        return 3  # made for this version
    if abi == 'abi3' and any(t.startswith('cp3') and int(t[3:] or 0) <= sys.version_info[1]
                             for t in py.split('.')):
        return 2  # the stable ABI
    if abi == 'none' and any(t in ('py3', 'py2.py3') for t in py.split('.')):
        return 1  # pure Python
    return 0


def add_wheels(names):
    """Packages from PyPI into this Python's site-packages, without pip: the
    newest wheel of each that fits, its SHA-256 checked against PyPI's, unzipped
    (what installing a wheel is). Raises SetupError when one can't be had."""
    target = sysconfig.get_paths()['purelib']
    os.makedirs(target, exist_ok=True)
    for name in names:
        try:
            with urllib.request.urlopen('https://pypi.org/pypi/%s/json' % name, timeout=30) as r:
                info = json.load(r)
        except OSError as e:
            raise SetupError(tr('PyPI did not answer (%s): is there internet?',
                                'O PyPI não respondeu (%s): tem internet?') % e)
        wheels = [f for f in info['urls'] if f['packagetype'] == 'bdist_wheel' and wheel_fits(f['filename'])]
        if not wheels:
            raise SetupError(tr('%s has no package for this Python.', '%s não tem pacote para este Python.') % name)
        wheel = max(wheels, key=lambda f: wheel_fits(f['filename']))
        log('%s %s (%d KB)' % (name, info['info']['version'], wheel['size'] // 1024))
        with urllib.request.urlopen(wheel['url'], timeout=120) as r:
            data = r.read()
        if hashlib.sha256(data).hexdigest() != wheel['digests']['sha256']:
            raise SetupError(tr('%s came corrupted: its SHA-256 is not PyPI\'s.',
                                '%s veio corrompido: o SHA-256 não bate com o do PyPI.') % wheel['filename'])
        with tempfile.TemporaryFile() as f:
            f.write(data)
            zipfile.ZipFile(f).extractall(target)
    importlib.invalidate_caches()
    if target not in sys.path:
        sys.path.append(target)


def add_packages(paths, id, title, names, module):
    """Packages the release leaves out, as only one step needs them, into the
    launcher's own Python the first time that step runs. False when they
    could not be added (no internet, say): the step does without them."""
    if importlib.util.find_spec(module):
        return True
    if not embedded_python(paths):
        return False
    step(id, title)
    try:
        add_wheels(names)
    except (SetupError, OSError, zipfile.BadZipFile) as e:
        log(str(e))
        return False
    return importlib.util.find_spec(module) is not None


def add_pyav(paths):
    """PyAV, for the guide sounds (XMA to WAV): about 40 MB."""
    return add_packages(paths, 'pyav', tr('Adding PyAV, for the sounds (once, about 40 MB)',
                                          'Instalando o PyAV, para os sons (uma vez, uns 40 MB)'),
                        ['av'], 'av') and can_decode_xma()


def add_cryptography(paths):
    """cryptography, which makes the title update and the system update's
    sounds decrypt in seconds rather than minutes: about 4 MB."""
    return add_packages(paths, 'cryptography', tr('Adding cryptography, to decrypt faster (once, about 4 MB)',
                                                  'Instalando o cryptography, para decriptar mais rápido (uma vez, uns 4 MB)'),
                        ['pycparser', 'cffi', 'cryptography'], 'cryptography')


def prepare_system_update(paths, item, out):
    what = tr('Gamer pictures', 'Imagens do jogador')
    if count_files(paths.gamerpics, '.png'):
        out.skipped(what, tr('already in gamerpics/', 'já estão em gamerpics/'))
    else:
        run_tool(paths, 'prepare_gamerpics.py', '--package', item['path'], '--out', paths.gamerpics)
        out.did(what, tr('in gamerpics/', 'em gamerpics/'))
    what = tr('Guide sounds', 'Sons do guia')
    if count_files(paths.sounds, '.wav'):
        out.skipped(what, tr('already in sounds/', 'já estão em sounds/'))
    elif not can_decode_xma() and not add_pyav(paths):
        out.skipped(what, tr('they are XMA: they need PyAV (pip install av) or ffmpeg',
                             'são XMA: precisam do PyAV (pip install av) ou do ffmpeg'))
    else:
        add_cryptography(paths)
        run_tool(paths, 'prepare_sounds.py', '--package', item['path'], '--out', paths.sounds)
        out.did(what, tr('in sounds/', 'em sounds/'))


def prepare_awards(paths, out):
    what = tr('Avatar awards', 'Prêmios de avatar')
    package = os.path.join(paths.update, 'AvatarAwards')
    folder = os.path.join(paths.avatar, 'awards')
    if not os.path.isfile(package):
        return
    if count_files(folder, '.strb'):
        return out.skipped(what, tr('already in avatar/awards/', 'já estão em avatar/awards/'))
    sys.path.insert(0, paths.tools)
    from prepare_avatar_awards import prepare
    items = prepare(package, folder)
    out.did(what, ', '.join(name for _, name in items))


GAMERTAG = re.compile(r'[A-Za-z][A-Za-z0-9 ]{0,14}')


def prepare_profile(paths, item, gamertag, out):
    what = tr('The profile', 'O perfil')
    gamertag = (gamertag or '').strip()
    if not gamertag:
        return out.skipped(what, tr('no gamertag given', 'sem gamertag'))
    if not GAMERTAG.fullmatch(gamertag):
        raise SetupError(tr('"%s" can\'t be a gamertag here: 1 to 15 letters, digits and spaces, '
                            'starting with a letter.',
                            '"%s" não serve de gamertag aqui: de 1 a 15 letras, números e espaços, '
                            'começando com uma letra.') % gamertag)
    folder = os.path.join(paths.profiles, gamertag)
    if os.path.isfile(os.path.join(folder, 'profile.toml')):
        return out.skipped(what, tr('%s is already imported', '%s já foi importado') % gamertag)
    run_tool(paths, 'import_profile.py', item['path'], '--gamertag', gamertag,
             '--profiles', paths.profiles)
    # The first one is the player the launcher and the game start with; its
    # avatar is also the one shown without a profile.
    last = os.path.join(paths.profiles, 'last.txt')
    if not os.path.isfile(last):
        with open(last, 'w', encoding='utf-8', newline='\n') as f:
            f.write(gamertag + '\n')
    manifest = os.path.join(folder, 'manifest.bin')
    fallback = os.path.join(paths.avatar, 'manifest.bin')
    if os.path.isfile(manifest) and not os.path.isfile(fallback):
        os.makedirs(paths.avatar, exist_ok=True)
        shutil.copyfile(manifest, fallback)
    out.did(what, tr('imported as %s', 'importado como %s') % gamertag)


def cmd_prepare(paths, args):
    """Everything the README's steps 3, 5 and 6 do by hand, for the packages
    found in a file or folder; what is already done is left as it is."""
    target = os.path.abspath(args.path)
    if not os.path.exists(target):
        raise SetupError(tr('%s does not exist', '%s não existe') % target)
    step('look', tr('Looking for packages', 'Procurando os pacotes'))
    found = {}
    updates = []  # every title update: there are two, and the port takes the most recent it knows
    for item in search(target):
        if item['kind'] == 'title_update':
            updates.append(item)
        else:
            found.setdefault('game' if item['kind'] == 'xex' else item['kind'], item)
    if updates:
        found['title_update'] = pick_title_update(updates)
        if len(updates) > 1 and found['title_update']:
            log(tr('%d title updates: applying %s, the most recent the port knows',
                   '%d title updates: aplicando o %s, o mais recente que o port conhece')
                % (len(updates), found['title_update']['version']))
    if not found and not updates:
        raise SetupError(tr('Nothing the port uses is in %s', 'Nada que o port usa está em %s') % target)

    out = Outcome()
    steps = []
    if 'game' in found:
        steps.append(('game', tr('Extracting the game', 'Extraindo o jogo'),
                      lambda: prepare_game(paths, found['game'], out)))
    if found.get('title_update'):
        steps.append(('title_update', tr('Applying the title update (a few minutes)',
                                         'Aplicando o title update (alguns minutos)'),
                      lambda: prepare_title_update(paths, found['title_update'], out)))
    elif updates:
        steps.append(('title_update', tr('Looking at the title updates', 'Olhando os title updates'),
                      lambda: skip_title_updates(paths, updates, out)))
    if 'dlc' in found:
        steps.append(('dlc', tr('Copying City Lights', 'Copiando a City Lights'),
                      lambda: prepare_dlc(paths, found['dlc'], out)))
    if 'avatar_parts' in found:
        steps.append(('avatar_parts', tr('Taking out the avatar parts', 'Tirando as peças de avatar'),
                      lambda: prepare_avatar_parts(paths, found['avatar_parts'], out)))
    if 'system_update' in found:
        steps.append(('system_update', tr('Taking out the gamer pictures and the guide sounds',
                                          'Tirando as imagens do jogador e os sons do guia'),
                      lambda: prepare_system_update(paths, found['system_update'], out)))
    if 'profile' in found:
        steps.append(('profile', tr('Importing the profile', 'Importando o perfil'),
                      lambda: prepare_profile(paths, found['profile'], args.gamertag, out)))

    xex_before = os.path.getmtime(paths.xex) if os.path.isfile(paths.xex) else None
    for i, (id, title, run) in enumerate(steps):
        step(id, title)
        progress(i / len(steps))
        run()
    # What comes from what was just done: the awards from the title update,
    # the achievements from the game's XEX (with the SDK; else the build does it).
    step('awards', tr('Taking out the avatar awards', 'Tirando os prêmios de avatar'))
    prepare_awards(paths, out)
    xex_after = os.path.getmtime(paths.xex) if os.path.isfile(paths.xex) else None
    if xex_after and (xex_after != xex_before or not achievements_current(paths)):
        step('achievements', tr('Reading the achievements', 'Lendo as conquistas'))
        what = tr('The achievements', 'As conquistas')
        if make_achievements(paths):
            out.did(what, tr('in assets/metadata/', 'em assets/metadata/'))
        else:
            out.skipped(what, tr('when building (it needs the SDK)', 'na compilação (precisa do SDK)'))
    progress(1.0)
    emit('result', lines=out.lines, done=out.done, game=os.path.isfile(paths.xex))


# ---------------------------------------------------------------------------
# Building the port
# ---------------------------------------------------------------------------

# What dev-shell.ps1 takes off the PATH: tools whose cmake says it is "MSYS"
# and turns the win-* presets off.
FOREIGN_PATH = re.compile(r'devkitpro|msys|mysys|cygwin|mingw|git\\usr\\bin', re.I)


# The Visual C++ runtime's DLLs that the game and the SDK load.
VC_RUNTIME = re.compile(r'^(msvcp140|vcruntime140)(_\w+)?\.dll$', re.I)


def file_version(path):
    """A Windows file's version, as a tuple; () when it has none."""
    if not WINDOWS or not os.path.isfile(path):
        return ()
    try:
        import ctypes
        from ctypes import wintypes
        version = ctypes.windll.version
        size = version.GetFileVersionInfoSizeW(path, None)
        if not size:
            return ()
        data = ctypes.create_string_buffer(size)
        if not version.GetFileVersionInfoW(path, 0, size, data):
            return ()
        info, length = ctypes.c_void_p(), wintypes.UINT()
        if not version.VerQueryValueW(data, '\\', ctypes.byref(info), ctypes.byref(length)) or length.value < 16:
            return ()
        fixed = ctypes.cast(info, ctypes.POINTER(ctypes.c_uint32 * 4)).contents  # VS_FIXEDFILEINFO
        return (fixed[2] >> 16, fixed[2] & 0xFFFF, fixed[3] >> 16, fixed[3] & 0xFFFF)
    except Exception:
        return ()


def dotted(numbers):
    """A file version tuple as text: 14.44.35211.0, or - when there is none."""
    return '.'.join(map(str, numbers)) if numbers else '-'


def vc_runtime_folders(paths, env=None):
    """The folders with a copy of the Visual C++ runtime at hand: the SDK's
    (the release has it next to rexglue.exe) and Visual Studio's redist."""
    folders = [os.path.join(paths.sdk, 'bin')]
    redist = next((v for k, v in (env or os.environ).items() if k.upper() == 'VCTOOLSREDISTDIR'), '')
    if redist:
        folders += sorted(glob.glob(os.path.join(redist, 'x64', 'Microsoft.VC*.CRT')))
    return [f for f in folders if os.path.isfile(os.path.join(f, 'msvcp140.dll'))]


def sync_sdk_dlls(paths):
    """The SDK's DLLs next to dcc.exe as the SDK has them now. CMake copies
    them only when dcc.exe links again, and a new SDK (an update of the port)
    can change a DLL without changing dcc.exe: the game would load the old one."""
    if not WINDOWS:
        return
    sdk_bin = os.path.join(paths.sdk, 'bin')
    updated = []
    try:
        names = [n for n in os.listdir(sdk_bin) if n.lower().endswith('.dll') and not VC_RUNTIME.match(n)]
    except OSError:
        return
    for name in names:
        src, dst = os.path.join(sdk_bin, name), os.path.join(paths.exe_dir, name)
        if not os.path.isfile(dst):
            continue  # one dcc.exe doesn't use
        try:
            if os.path.getsize(src) == os.path.getsize(dst) and filecmp.cmp(src, dst, shallow=False):
                continue
            shutil.copy2(src, dst)
            updated.append(name)
        except OSError as e:
            raise GameOpen(tr('%s could not be updated next to dcc.exe (%s): is the game open? Close it and '
                              'build again.',
                              'Não deu para atualizar o %s junto do dcc.exe (%s): o jogo está aberto? Feche e '
                              'compile de novo.') % (name, e.strerror or e))
    if updated:
        log(tr('Updated next to dcc.exe from the SDK: %s.', 'Atualizei junto do dcc.exe a partir do SDK: %s.')
            % ', '.join(updated))


def place_vc_runtime(paths, env):
    """The Visual C++ runtime next to dcc.exe, the newest copy at hand, as
    Microsoft allows for the files on its REDIST list. The game then doesn't
    depend on the one the PC has installed, which can be older than what it
    was built with, and crash."""
    if not WINDOWS:
        return
    folders = vc_runtime_folders(paths, env)
    if not folders:
        log(tr('No copy of the Visual C++ runtime to put next to dcc.exe: the game uses the one Windows has.',
               'Nenhuma cópia do runtime do Visual C++ para pôr junto do dcc.exe: o jogo usa a do Windows.'))
        return
    source = max(folders, key=lambda f: file_version(os.path.join(f, 'msvcp140.dll')))
    try:
        for name in os.listdir(source):
            if not VC_RUNTIME.match(name):
                continue
            src, dst = os.path.join(source, name), os.path.join(paths.exe_dir, name)
            if (not os.path.isfile(dst) or file_version(dst) != file_version(src)
                    or os.path.getsize(dst) != os.path.getsize(src)):
                shutil.copy2(src, dst)
    except OSError as e:
        log(tr('The Visual C++ runtime was not copied next to dcc.exe (%s): the game uses the one Windows has.',
               'O runtime do Visual C++ não foi copiado para junto do dcc.exe (%s): o jogo usa o do Windows.') % e)
        return
    log(tr('Visual C++ runtime %s next to dcc.exe.', 'Runtime do Visual C++ %s junto do dcc.exe.')
        % dotted(file_version(os.path.join(source, 'msvcp140.dll'))))


def build_environment():
    """The environment to build in: on Windows, Visual Studio's x64 developer
    prompt (VsDevCmd.bat, as dev-shell.ps1 enters it), with its Clang first and
    MSYS2 and the like off the PATH."""
    env = dict(os.environ)
    if not WINDOWS:
        return env
    vs = find_visual_studio()
    if not vs:
        raise SetupError(tr('Visual Studio with the Clang component was not found.',
                            'Não achei o Visual Studio com o componente Clang.'))
    bat = os.path.join(vs, 'Common7', 'Tools', 'VsDevCmd.bat')
    with tempfile.TemporaryDirectory() as scratch:
        dump = os.path.join(scratch, 'env.txt')
        # cmd /u writes what its own commands print (set) as UTF-16, so the
        # names of folders come through whatever the code page.
        command = 'cmd /u /s /c ""%s" -arch=amd64 -host_arch=amd64 -no_logo >nul && set > "%s""' % (bat, dump)
        subprocess.run(command, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL, creationflags=NO_WINDOW)
        if not os.path.isfile(dump):
            raise SetupError(tr('Visual Studio\'s developer prompt did not start.',
                                'O prompt de desenvolvedor do Visual Studio não abriu.'))
        with open(dump, 'rb') as f:
            text = f.read().decode('utf-16-le', 'replace')
    env = {}
    for line in text.splitlines():
        name, sep, value = line.partition('=')
        if sep and name:
            env[name] = value
    path_key = next((k for k in env if k.upper() == 'PATH'), 'Path')
    entries = [e for e in env.get(path_key, '').split(';') if e and not FOREIGN_PATH.search(e)]
    llvm = os.path.join(vs, 'VC', 'Tools', 'Llvm', 'x64', 'bin')
    env[path_key] = ';'.join([llvm] + entries)
    return env


class BuildProgress:
    """Ninja's [done/total] lines as the launcher's bar, a few times a second,
    and the build's stages as its steps. While compiling, how long is left:
    the game's files take about the same time each, and Ninja compiles as many
    at once all along, so the pace so far says when the rest will be done."""
    LINE = re.compile(r'^\[(\d+)/(\d+)\]\s*(.*)$')

    def __init__(self, note=''):
        self.stage = None
        self.shown = 0.0
        self.note = note  # after each stage's title
        self.since = None   # (time, done) when compiling started
        self.finish = None  # when it thinks compiling ends, eased

    def remaining(self, now, done, total):
        """Seconds left compiling, or None until it has seen enough to tell."""
        if self.stage != 'compile':
            return None
        if self.since is None:
            self.since = (now, done)
            return None
        t0, d0 = self.since
        if done - d0 < max(8, (total - d0) // 40) or now - t0 < 20:
            return None  # the first ones are the small files: too early
        guess = now + (now - t0) / (done - d0) * (total - done)
        # Eased, so it doesn't jump with each file.
        self.finish = guess if self.finish is None else self.finish * 0.85 + guess * 0.15
        return self.finish - now

    def __call__(self, line):
        m = self.LINE.match(line)
        if not m:
            return False  # to the log: CMake's messages, the compiler's warnings and errors
        done, total, what = int(m.group(1)), int(m.group(2)), m.group(3)
        stage = ('codegen' if 'recompiled code' in what else
                 'link' if what.startswith('Linking') else 'compile')
        if stage != self.stage:
            self.stage = stage
            step(stage, {'codegen': tr('Turning the game\'s code into C++', 'Transformando o código do jogo em C++'),
                         'compile': tr('Compiling', 'Compilando'),
                         'link': tr('Linking', 'Juntando tudo')}[stage] + self.note)
        now = time.monotonic()
        left = self.remaining(now, done, total)
        if now - self.shown > 0.25 or done == total:
            self.shown = now
            # The file, not its whole path.
            name = what.split(' ')[-1].replace('\\', '/').rsplit('/', 1)[-1]
            progress(done / max(1, total), '[%d/%d] %s' % (done, total, name), left)
        return True


class CrashWatch:
    """Whether the compiler itself crashed, rather than finding an error in the
    code: Clang's crash report ("PLEASE ATTACH THE FOLLOWING FILES...") or
    running out of memory. Ninja compiles several of the game's big files at
    once, and on a computer with less memory free one of them can run out."""
    MARKS = ('PLEASE ATTACH THE FOLLOWING FILES', 'PLEASE submit a bug report',
             'frontend command failed', 'LLVM ERROR', 'out of memory', 'std::bad_alloc')

    def __init__(self, inner):
        self.inner = inner
        self.crashed = False

    def __call__(self, line):
        if not self.crashed and any(mark in line for mark in self.MARKS):
            self.crashed = True
        return self.inner(line)


def fewer_jobs(jobs):
    """Half as many files at a time as |jobs| (None: Ninja's own number, the
    processor's threads and 2)."""
    return max(1, (jobs or (os.cpu_count() or 2) + 2) // 2)


def at_a_time(jobs):
    if jobs == 1:
        return tr('one file at a time', 'um arquivo de cada vez')
    return tr('%d files at a time', '%d arquivos de cada vez') % jobs


def fix_future_times(paths):
    """Files dated in the future, from an unpacker that read a zip's times as
    local time in another time zone: Ninja would see them as always newer than
    the build and configure again and again. They get the time it is now."""
    now = time.time()
    fixed = 0
    skip = {os.path.normcase(os.path.join(paths.root, name)) for name in ('out', 'dumps', 'generated')}
    for folder, dirs, files in os.walk(paths.root):
        dirs[:] = [d for d in dirs if os.path.normcase(os.path.join(folder, d)) not in skip]
        for name in files:
            path = os.path.join(folder, name)
            try:
                if os.path.getmtime(path) > now + 60:
                    os.utime(path, (now, now))
                    fixed += 1
            except OSError:
                pass
    if fixed:
        log(tr('%d files were dated in the future: they now have today\'s date.',
               '%d arquivos estavam com data no futuro: agora têm a data de hoje.') % fixed)


# What the game kept next to dcc.exe before 0.1.5, which a clean build leaves
# alone until the game moves it to the port's folder: user/ (the saves, the
# profiles' game data, the DLC installed, the shader cache), dcc.toml (its
# settings) and logs/ (its own logs).
KEEP_NEXT_TO_EXE = ('user', 'dcc.toml', 'logs')


def _writable_and_again(func, path, _):
    """For shutil.rmtree: a read-only file (copied off a console, say) is made
    writable and deleted again."""
    os.chmod(path, stat.S_IWRITE | stat.S_IREAD)
    func(path)


def clean_build(paths):
    """Takes away what earlier builds left, as a clean install would: CMake's
    cache, Ninja's files, the compiled files (out/build/<preset>) and the
    generated C++ (generated/). The next build starts from scratch. What the
    game keeps next to dcc.exe stays (KEEP_NEXT_TO_EXE), and so does everything
    out of those two folders: the game's files, the profiles, the SDK."""
    build = os.path.join(paths.root, 'out', 'build', PRESET)
    doomed = []
    if os.path.isdir(build):
        for name in os.listdir(build):
            path = os.path.join(build, name)
            if name in ('Release', 'Debug', 'RelWithDebInfo') and os.path.isdir(path):
                doomed += [os.path.join(path, n) for n in os.listdir(path) if n not in KEEP_NEXT_TO_EXE]
            else:
                doomed.append(path)
    generated = os.path.join(paths.root, 'generated')
    if os.path.isdir(generated):
        doomed.append(generated)
    for path in doomed:
        try:
            if os.path.isdir(path) and not os.path.islink(path):
                shutil.rmtree(path, onerror=_writable_and_again)
            else:
                try:
                    os.remove(path)
                except PermissionError:
                    _writable_and_again(os.remove, path, None)
        except OSError as e:
            raise GameOpen(tr('%s could not be deleted (%s): is the game open? Close it and try again.',
                              'Não deu para apagar %s (%s): o jogo está aberto? Feche e tente de novo.')
                           % (os.path.relpath(path, paths.root), e.strerror or e))
    log(tr('Cleaned what earlier builds left in out/build/%s and generated/ (the saves and the settings stay).',
           'Limpei o que as compilações anteriores deixaram em out/build/%s e generated/ (os saves e as '
           'configurações ficam).') % PRESET)


def cmd_build(paths, args):
    """The README's step 4: configure with CMake and build the Release
    configuration with Ninja, in Visual Studio's environment."""
    started = time.monotonic()
    step('check', tr('Checking what the build needs', 'Conferindo o que a compilação precisa'))
    if not os.path.isfile(paths.xex):
        raise SetupError(tr('The game is not in assets/ yet: look for it in Game files first.',
                            'O jogo ainda não está em assets/: procure ele em Arquivos do jogo antes.'))
    if not os.path.isfile(paths.sdk_config()):
        raise SetupError(tr('The ReXGlue SDK is not built: run tools\\build_sdk.ps1 once.',
                            'O ReXGlue SDK não está compilado: rode o tools\\build_sdk.ps1 uma vez.'))
    tools = toolchain()
    if not tools['ok']:
        raise SetupError(tr('Missing: %s', 'Falta: %s') % '; '.join(tools['missing']))
    version = xex_version(paths.xex)
    if version and version not in KNOWN_VERSIONS:
        raise SetupError(tr('assets/default.xex is version %s, which the port doesn\'t know (it knows %s). '
                            'Prepare again with a title update it knows: it starts from the original.',
                            'O assets/default.xex é a versão %s, que o port não conhece (ele conhece %s). '
                            'Prepare de novo com um title update que ele conhece: ele parte do original.')
                         % (version, ', '.join(KNOWN_VERSIONS)))
    fix_future_times(paths)
    step('environment', tr('Entering Visual Studio\'s environment', 'Entrando no ambiente do Visual Studio')
         if WINDOWS else tr('Getting the environment ready', 'Preparando o ambiente'))
    env = build_environment()
    if not achievements_current(paths):
        step('achievements', tr('Reading the achievements', 'Lendo as conquistas'))
        make_achievements(paths)
    # CMake and Ninja by the full path of their own .exe: Visual Studio's when
    # it has them (toolchain() looked), else the PATH's, followed through
    # links. WinGet's Links folder holds links, not programs, and CMake can
    # fail to start one ("unknown error") from a process without a console.
    path_key = next((k for k in env if k.upper() == 'PATH'), 'PATH')
    def real(tool):
        exe = tools[tool]['path'] or shutil.which(tool, path=env.get(path_key))
        return os.path.realpath(exe) if exe else tool
    cmake, ninja = real('cmake'), real('ninja')
    log('CMake: %s' % cmake)
    log('Ninja: %s' % ninja)
    if os.path.isabs(ninja):
        env[path_key] = os.path.dirname(ninja) + os.pathsep + env.get(path_key, '')
    # The SDK in this folder, by name: find_package would also look on the
    # PATH, and take another copy's SDK when one is there.
    sdk = os.path.dirname(paths.sdk_config())
    configure = [cmake, '--preset', PRESET, '-DCMAKE_MAKE_PROGRAM=' + ninja, '-Drexglue_DIR=' + sdk]
    # Asked for (Build from scratch), or once after a failure: what earlier
    # builds left goes, as with a clean install, and it builds again.
    cleaned = False
    if getattr(args, 'clean', False):
        step('clean', tr('Cleaning the earlier build', 'Limpando a compilação anterior'))
        clean_build(paths)
        cleaned = True
    step('configure', tr('Configuring (CMake)', 'Configurando (CMake)'))
    try:
        run_streamed(configure, cwd=paths.root, env=env)
    except GameOpen:
        raise
    except SetupError:
        if cleaned:
            raise
        log(tr('CMake failed: cleaning what earlier builds left and trying again.',
               'O CMake falhou: limpando o que as compilações anteriores deixaram e tentando de novo.'))
        step('clean', tr('Cleaning the earlier build', 'Limpando a compilação anterior'))
        clean_build(paths)
        cleaned = True
        step('configure', tr('Configuring (CMake)', 'Configurando (CMake)'))
        run_streamed(configure, cwd=paths.root, env=env)
    step('build', tr('Building', 'Compilando'))
    # When the compiler crashes (memory, most of the time), again with fewer
    # files at a time: Ninja carries on from where it stopped. When the build
    # fails otherwise, once more from scratch: a build that was cut short or
    # files from another version can leave things only a clean build gets past.
    jobs = None
    again = False  # building again from scratch, after a failure
    while True:
        command = [cmake, '--build', '--preset', PRESET + '-release']
        if jobs:
            command += ['--parallel', str(jobs)]
        note = (' (%s)' % at_a_time(jobs) if jobs
                else tr(' (from scratch)', ' (do zero)') if again else '')
        watch = CrashWatch(BuildProgress(note))
        try:
            run_streamed(command, cwd=paths.root, env=env, on_line=watch)
            break
        except GameOpen:
            raise
        except SetupError:
            if not watch.crashed:
                if cleaned:
                    raise  # it failed from scratch too: the log has why
                log(tr('The build failed: cleaning what earlier builds left and building again from scratch '
                       '(this takes as long as the first build).',
                       'A compilação falhou: limpando o que as compilações anteriores deixaram e compilando de '
                       'novo do zero (demora como a primeira compilação).'))
                step('clean', tr('Cleaning the earlier build', 'Limpando a compilação anterior'))
                clean_build(paths)
                cleaned = True
                step('configure', tr('Configuring (CMake)', 'Configurando (CMake)'))
                run_streamed(configure, cwd=paths.root, env=env)
                step('build', tr('Building from scratch', 'Compilando do zero'))
                jobs = None
                again = True
                continue
            if jobs == 1:
                raise SetupError(tr('The compiler crashed even with one file at a time. Close other programs '
                                    'and try again.',
                                    'O compilador travou mesmo compilando um arquivo de cada vez. Feche outros '
                                    'programas e tente de novo.'))
            jobs = fewer_jobs(jobs)
            log(tr('The compiler crashed, most likely out of memory. Trying again with %s.',
                   'O compilador travou, provavelmente por falta de memória. Tentando de novo com %s.')
                % at_a_time(jobs))
    if not os.path.isfile(paths.exe):
        raise SetupError(tr('The build ended without %s.', 'A compilação terminou sem o %s.')
                         % os.path.basename(paths.exe))
    sync_sdk_dlls(paths)
    place_vc_runtime(paths, env)
    keep_build_version(paths)
    progress(1.0)
    took = time.monotonic() - started
    log(tr('Built in %s.', 'Compilou em %s.') % duration(took))
    emit('result', built=True, exe=paths.exe, seconds=int(round(took)))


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


# ---------------------------------------------------------------------------
# A report of a problem, to attach to an issue on GitHub
# ---------------------------------------------------------------------------

ISSUES = 'https://github.com/Otakinho-Radiscal/Nacho-recomp/issues/new'
REPORT_NAME = 'nacho-recomp-report.txt'


def pc_details():
    """The PC, for the report: [(what, text)], and a line of it for the issue."""
    threads = os.cpu_count() or 0
    cpu, memory, graphics, system = platform.processor() or platform.machine(), None, [], platform.platform()
    if WINDOWS:
        import ctypes, winreg
        v = sys.getwindowsversion()
        system = '%s (%d.%d.%d)' % ('Windows 11' if v.build >= 22000 else 'Windows %d' % v.major,
                                    v.major, v.minor, v.build)
        try:
            with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,
                                r'HARDWARE\DESCRIPTION\System\CentralProcessor\0') as key:
                cpu = ' '.join(str(winreg.QueryValueEx(key, 'ProcessorNameString')[0]).split())
        except OSError:
            pass

        class MemoryStatus(ctypes.Structure):
            _fields_ = [('length', ctypes.c_uint32), ('load', ctypes.c_uint32),
                        ('total', ctypes.c_uint64), ('free', ctypes.c_uint64),
                        ('page_total', ctypes.c_uint64), ('page_free', ctypes.c_uint64),
                        ('virtual_total', ctypes.c_uint64), ('virtual_free', ctypes.c_uint64),
                        ('extended', ctypes.c_uint64)]
        m = MemoryStatus()
        m.length = ctypes.sizeof(m)
        if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(m)):
            memory = (m.total, m.free)
        # The display adapters Windows has drivers for, with their versions.
        adapters = r'SYSTEM\CurrentControlSet\Control\Class\{4d36e968-e325-11ce-bfc1-08002be10318}'
        try:
            with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, adapters) as key:
                for i in range(64):
                    try:
                        with winreg.OpenKey(key, winreg.EnumKey(key, i)) as sub:
                            name = str(winreg.QueryValueEx(sub, 'DriverDesc')[0])
                            version = str(winreg.QueryValueEx(sub, 'DriverVersion')[0])
                    except OSError as e:
                        if getattr(e, 'winerror', None) == 259:  # no more
                            break
                        continue
                    text = '%s (driver %s)' % (name, version)
                    if text not in graphics:
                        graphics.append(text)
        except OSError:
            pass
    else:
        try:
            with open('/proc/cpuinfo', encoding='utf-8') as f:
                cpu = next((l.split(':', 1)[1].strip() for l in f if l.startswith('model name')), cpu)
            pages, size = os.sysconf('SC_PHYS_PAGES'), os.sysconf('SC_PAGE_SIZE')
            free = os.sysconf('SC_AVPHYS_PAGES')
            memory = (pages * size, free * size)
        except (OSError, ValueError, StopIteration):
            pass
    gb = lambda n: '%.1f GB' % (n / 1024 ** 3)
    details = [('System', system),
               ('Processor', '%s, %d threads' % (cpu, threads)),
               ('Memory', '%s (%s free)' % (gb(memory[0]), gb(memory[1])) if memory else '?'),
               ('Graphics', '; '.join(graphics) or '?')]
    short = ' / '.join([system, '%s (%d threads)' % (cpu, threads)] +
                       ([gb(memory[0])] if memory else []) +
                       ([g.split(' (driver')[0] for g in graphics] or []))
    return details, short


def redactor(paths):
    """A function that hides who the player is in a text: the gamertags of the
    profiles here, XUIDs (E000... offline, 0009... from Xbox LIVE) and the
    Windows user's name in paths."""
    names = set()
    try:
        for name in os.listdir(paths.profiles):
            if os.path.isdir(os.path.join(paths.profiles, name)) and len(name) >= 3:
                names.add(name)
    except OSError:
        pass
    xuid = re.compile(r'\b(E000|0009)[0-9A-Fa-f]{12}\b')
    home = re.compile(r'([\\/](?:Users|home)[\\/])([^\\/\r\n"\']+)', re.IGNORECASE)
    user = os.environ.get('USERNAME') or os.environ.get('USER') or ''
    tags = [re.compile(r'(?<![\w])%s(?![\w])' % re.escape(n)) for n in sorted(names, key=len, reverse=True)]

    def redact(text):
        text = xuid.sub(lambda m: m.group(1) + 'XXXXXXXXXXXX', text)
        text = home.sub(lambda m: m.group(1) + '<user>', text)
        for tag in tags:
            text = tag.sub('<gamertag>', text)
        if len(user) >= 3:
            text = re.sub(r'(?<![\w])%s(?![\w])' % re.escape(user), '<user>', text)
        return text
    return redact


def read_tail(path, lines):
    """The last |lines| lines of a text file, and how many there were before them."""
    with open(path, encoding='utf-8', errors='replace') as f:
        text = f.read().splitlines()
    return text[-lines:], max(0, len(text) - lines)


def latest_log(prefix, *folders):
    """The newest <prefix>_NNN.log in the folders, or None."""
    logs = []
    for folder in folders:
        try:
            logs += [os.path.join(folder, n) for n in os.listdir(folder)
                     if n.startswith(prefix + '_') and n.endswith('.log')]
        except OSError:
            pass
    return max(logs, key=os.path.getmtime) if logs else None


def latest_game_log(paths):
    """The game's log of its last run: logs/dcc_NNN.log (next to dcc.exe
    before 0.1.5)."""
    return latest_log('dcc', paths.logs, os.path.join(paths.exe_dir, 'logs'))


def latest_rexglue_log(paths):
    """The log of the SDK's rexglue program (the achievements and the code
    generation): rexglue-sdk/out/install/<preset>/bin/logs/rexglue_NNN.log."""
    return latest_log('rexglue', os.path.join(paths.sdk, 'bin', 'logs'))


def cmd_report(paths, args):
    """logs/nacho-recomp-report.txt: the version, the PC, what the port's
    folder has and the logs that matter, with the player's names hidden; and
    GitHub's new issue page, filled in, to attach it to."""
    redact = redactor(paths)
    version = args.version or 'dev'
    failed = args.failed or ''
    # What the launcher showed, without where the log is: the report has it.
    error = re.sub(r'\s*(The whole log is in|O registro completo está em) \S+\.?\s*$', '',
                   redact(args.error or '').strip())
    details, short = pc_details()
    out = ['nacho-recomp problem report, %s' % time.strftime('%Y-%m-%d %H:%M'), '',
           'Version: %s' % version]
    if failed:
        out.append('What failed: %s' % failed)
    if error:
        out.append('Message: %s' % error)
    out += ['', '### PC']
    out += ['%s: %s' % (k, v) for k, v in details]
    try:
        out.append('Free on the drive: %.1f GB' % (shutil.disk_usage(paths.root).free / 1024 ** 3))
    except OSError:
        pass
    if WINDOWS:
        system32 = os.path.join(os.environ.get('SystemRoot', r'C:\Windows'), 'System32', 'msvcp140.dll')
        out.append('Visual C++ runtime: Windows %s, next to dcc.exe %s, next to rexglue.exe %s' % (
            dotted(file_version(system32)),
            dotted(file_version(os.path.join(paths.exe_dir, 'msvcp140.dll'))),
            dotted(file_version(os.path.join(paths.sdk, 'bin', 'msvcp140.dll')))))
    out += ['', '### Compiler']
    tools = toolchain()
    out.append('Visual Studio: %s' % (tools['visual_studio'] or 'not found'))
    for name in ('clang', 'cmake', 'ninja'):
        out.append('%s: %s (%s)' % (name, tools[name]['version'] or 'not found', tools[name]['path'] or '-'))
    out += ['', '### The port\'s folder']
    state = status(paths)
    state['profiles'] = len(state['profiles'])  # how many, not who
    for key in ('root', 'game', 'title_update', 'xex_version', 'achievements', 'dlc', 'avatar_parts', 'avatar',
                'avatar_awards', 'sounds', 'gamerpics', 'profiles', 'sdk', 'built', 'settings'):
        out.append('%s: %s' % (key, state[key]))
    # The settings the guide changed (video, sound), as the game keeps them.
    for path in settings_files(paths):
        if os.path.isfile(path):
            lines, _ = read_tail(path, 80)
            out += ['', '### %s' % os.path.relpath(path, paths.root)] + lines
    # The logs: the one of what failed, else all of them; the game's last one
    # when the game is what failed, or when nothing in particular did.
    logs = []
    names = [failed] if failed in LOGGED else [] if failed == 'play' else list(LOGGED)
    for name in names:
        logs.append(os.path.join(paths.root, 'logs', name + '.log'))
    launcher_log = os.path.join(paths.root, 'logs', 'launcher.log')
    logs.append(launcher_log)
    if failed in ('', 'play'):
        logs.append(latest_game_log(paths))
    # rexglue reads the achievements (prepare, build) and generates the code
    # (build): its own log, apart from the launcher's.
    if failed in ('', 'prepare', 'build'):
        logs.append(latest_rexglue_log(paths))
    for path in logs:
        if not path or not os.path.isfile(path):
            continue
        lines, cut = read_tail(path, 300 if path == launcher_log else 2500)
        try:
            shown = os.path.relpath(path, paths.root)
        except ValueError:  # on another drive
            shown = path
        out += ['', '### %s' % shown]
        if cut:
            out.append('(%d lines before these are left out)' % cut)
        out += lines
    folder = os.path.join(paths.root, 'logs')
    os.makedirs(folder, exist_ok=True)
    report = os.path.join(folder, REPORT_NAME)
    with open(report, 'w', encoding='utf-8', newline='\n') as f:
        f.write(redact('\n'.join(out)) + '\n')

    # The issue: a title from what failed, and a body to fill in.
    what = {'prepare': 'Prepare', 'build': 'Build', 'awards': 'Avatar awards', 'inspect': 'Looking for packages',
            'play': 'The game', 'compiler': 'Installing the compiler'}.get(failed, failed.capitalize())
    first = error.splitlines()[0] if error else ''
    title = '[%s] %s' % (version, ('%s: %s' % (what, first) if what else first) or tr('Problem', 'Problema'))
    body = '\n'.join([
        '**%s**' % tr('What happened', 'O que aconteceu'),
        error or '',
        '',
        '**%s**' % tr('What I was doing', 'O que eu estava fazendo'),
        '',
        '',
        '**PC**: %s' % redact(short),
        '**%s**: %s' % (tr('Version', 'Versão'), version),
        '',
        tr('Attach %s here: it is in the logs folder that just opened, with your gamertag and XUID hidden.',
           'Anexe aqui o %s: ele está na pasta logs que acabou de abrir, com a sua gamertag e o XUID escondidos.')
        % REPORT_NAME,
    ])
    url = ISSUES + '?' + urllib.parse.urlencode({'title': title[:150], 'body': body},
                                                quote_via=urllib.parse.quote)
    emit('result', file=report, folder=folder, url=url, lines=[
        tr('Saved %s.', 'Salvo em %s.') % os.path.join('logs', REPORT_NAME),
        tr('Your gamertags, XUIDs and Windows user name are hidden in it.',
           'As suas gamertags, XUIDs e o nome do usuário do Windows ficam escondidos nele.'),
        tr('The browser opens a new issue on GitHub: attach the file to it.',
           'O navegador abre uma issue nova no GitHub: anexe o arquivo nela.')])


def settings_files(paths):
    """The game's settings (dcc.toml): in the port's folder, and next to
    dcc.exe before 0.1.5."""
    return [paths.settings, os.path.join(paths.exe_dir, 'dcc.toml')]


def cmd_reset_settings(paths, args):
    """The game's settings back to their defaults: dcc.toml becomes
    dcc.previous.toml, which can be renamed back. The saves stay."""
    moved = []
    for path in settings_files(paths):
        if not os.path.isfile(path):
            continue
        previous = os.path.join(os.path.dirname(path), 'dcc.previous.toml')
        try:
            os.replace(path, previous)
        except OSError as e:
            raise GameOpen(tr('%s could not be renamed (%s): is the game open? Close it and try again.',
                              'Não deu para renomear o %s (%s): o jogo está aberto? Feche e tente de novo.')
                           % (os.path.relpath(path, paths.root), e.strerror or e))
        moved.append(os.path.relpath(previous, paths.root))
    if moved:
        lines = [tr('The game starts with its default settings: video, sound and the guide\'s.',
                    'O jogo abre com as configurações padrão: vídeo, som e as do guia.'),
                 tr('The old ones are in %s.', 'As antigas estão em %s.') % ', '.join(moved),
                 tr('The saves and the profiles stay as they were.', 'Os saves e os perfis continuam como estavam.')]
    else:
        lines = [tr('The game already has its default settings.', 'O jogo já está com as configurações padrão.')]
    for line in lines:
        log(line)
    emit('result', reset=bool(moved), lines=lines)


# ---------------------------------------------------------------------------
# Updating to the newest release
# ---------------------------------------------------------------------------

def release_version(text):
    """(1, 0, 0) for v1.0.0 or 1.0.0, and None for anything else: a build
    from git (v1.0.0-3-gabc1234, dev) is no release."""
    m = re.fullmatch(r'v?(\d+)\.(\d+)\.(\d+)', (text or '').strip())
    return tuple(int(n) for n in m.groups()) if m else None


def based_on(text):
    """The release a version is or comes after: (1, 0, 0) for v1.0.0, and for
    a build from git made after it (v1.0.0-3-gabc1234). None for dev."""
    m = re.match(r'v?(\d+)\.(\d+)\.(\d+)', (text or '').strip())
    return tuple(int(n) for n in m.groups()) if m else None


def build_version_file(paths):
    return os.path.join(paths.build, 'nacho-version.txt')


def keep_build_version(paths):
    """After a build: which launcher's release it was, so that after an
    update the launcher knows to build again."""
    if not release_version(LAUNCHER_VERSION):
        return
    try:
        with open(build_version_file(paths), 'w', encoding='utf-8') as f:
            f.write(LAUNCHER_VERSION + '\n')
    except OSError:
        pass


def build_outdated(paths):
    """The build is of another release than the launcher's: the port was
    updated and has to be built again. A release unpacks its files dated two
    days back, older than a build made since, so Ninja wouldn't see them as
    changed: the launcher builds it from scratch."""
    if not release_version(LAUNCHER_VERSION) or not os.path.isfile(paths.exe):
        return False
    try:
        with open(build_version_file(paths), encoding='utf-8') as f:
            built = f.readline().strip()
    except OSError:
        return False  # built before the launcher kept the version
    return built != LAUNCHER_VERSION


def latest_release():
    """GitHub's newest release of the port (not a pre-release): its version,
    its page, its notes and its installer."""
    request = urllib.request.Request('https://api.github.com/repos/%s/releases/latest' % REPO,
                                     headers={'Accept': 'application/vnd.github+json',
                                              'User-Agent': 'nacho-launcher'})
    try:
        with urllib.request.urlopen(request, timeout=20) as r:
            info = json.load(r)
    except urllib.error.HTTPError as e:
        raise SetupError(tr('GitHub did not answer (%s).', 'O GitHub não respondeu (%s).') % e.code)
    except OSError as e:
        raise SetupError(tr('GitHub did not answer (%s): is there internet?',
                            'O GitHub não respondeu (%s): tem internet?') % getattr(e, 'reason', e))
    setup = next((a for a in info.get('assets', []) if a.get('name', '').endswith('-setup.exe')), None)
    return dict(tag=info.get('tag_name', ''),
                page=info.get('html_url', 'https://github.com/%s/releases' % REPO),
                notes=info.get('body') or '',
                published=info.get('published_at', ''),
                setup=setup)


def cmd_update(paths, args):
    """Whether there is a newer release than the launcher's; with --install,
    its installer downloaded, for the launcher to start once it closes."""
    step('check', tr('Looking for a new version', 'Procurando uma versão nova'))
    latest = latest_release()
    current, newest = based_on(LAUNCHER_VERSION), release_version(latest['tag'])
    newer = bool(current and newest and newest > current)
    git = os.path.isdir(os.path.join(paths.root, '.git'))
    setup = latest['setup']
    found = dict(current=LAUNCHER_VERSION, latest=latest['tag'], newer=newer, page=latest['page'],
                 git=git, installer=bool(setup), notes=latest['notes'][:4000])
    if not getattr(args, 'install', False):
        emit('result', **found)
        return
    if not newer:
        raise SetupError(tr('This is already the newest version (%s).', 'Esta já é a versão mais nova (%s).')
                         % (latest['tag'] or LAUNCHER_VERSION))
    if git:
        raise SetupError(tr('This folder is a copy of the repository: update it with git pull.',
                            'Esta pasta é uma cópia do repositório: atualize com git pull.'))
    if not setup or not WINDOWS:
        raise SetupError(tr('The release has no installer for this PC: download it from its page.',
                            'O release não tem instalador para este PC: baixe da página dele.'))
    step('download', tr('Downloading %s', 'Baixando %s') % setup['name'])
    folder = os.path.join(tempfile.gettempdir(), 'nacho-recomp-update')
    os.makedirs(folder, exist_ok=True)
    target = os.path.join(folder, os.path.basename(setup['name']))
    size = int(setup.get('size') or 0)
    digest = hashlib.sha256()
    done, started = 0, time.monotonic()
    request = urllib.request.Request(setup['browser_download_url'], headers={'User-Agent': 'nacho-launcher'})
    try:
        with urllib.request.urlopen(request, timeout=60) as r, open(target + '.part', 'wb') as f:
            while True:
                chunk = r.read(1 << 16)
                if not chunk:
                    break
                f.write(chunk)
                digest.update(chunk)
                done += len(chunk)
                if size:
                    took = time.monotonic() - started
                    left = took / done * (size - done) if done and took > 1 else None
                    progress(min(done / size, 1.0), remaining=left)
    except OSError as e:
        raise SetupError(tr('The download stopped (%s): try again.', 'O download parou (%s): tente de novo.')
                         % getattr(e, 'reason', e))
    if size and done != size:
        raise SetupError(tr('The download came incomplete (%d of %d bytes): try again.',
                            'O download veio incompleto (%d de %d bytes): tente de novo.') % (done, size))
    # GitHub keeps each file's SHA-256 since 2025.
    expected = (setup.get('digest') or '').lower()
    if expected.startswith('sha256:') and expected[7:] != digest.hexdigest():
        raise SetupError(tr('The installer came corrupted: its SHA-256 is not GitHub\'s. Try again.',
                            'O instalador veio corrompido: o SHA-256 não bate com o do GitHub. Tente de novo.'))
    os.replace(target + '.part', target)
    log(tr('%s downloaded (%.1f MB).', '%s baixado (%.1f MB).') % (setup['name'], done / 1048576))
    progress(1.0)
    lines = [tr('nacho-recomp %s is downloaded.', 'O nacho-recomp %s foi baixado.') % latest['tag'],
             tr('A starts its installer, and the launcher closes for it.',
                'O A abre o instalador, e o launcher fecha para ele.'),
             tr('The installer puts the new version in this folder, then opens the launcher.',
                'O instalador põe a versão nova nesta pasta, e depois abre o launcher.'),
             tr('The game\'s files, the profiles, the saves and the settings stay.',
                'Os arquivos do jogo, os perfis, os saves e as configurações ficam.'),
             tr('Then build the game again: Build, Build now.',
                'Depois compile o jogo de novo: Compilar, Compilar agora.')]
    emit('result', installer=target, lines=lines, **{k: v for k, v in found.items() if k != 'installer'})


COMMANDS = {
    'status': (cmd_status, 'what is ready and what is missing'),
    'toolchain': (cmd_toolchain, 'where the compiler and build tools are'),
    'inspect': (cmd_inspect, 'what the packages in a file or folder are'),
    'prepare': (cmd_prepare, 'prepares the game\'s files from the packages in a file or folder'),
    'build': (cmd_build, 'builds the port'),
    'awards': (cmd_awards, 'takes the avatar items the game awards out of the title update'),
    'report': (cmd_report, 'saves logs/nacho-recomp-report.txt, to attach to an issue on GitHub'),
    'compiler': (cmd_compiler, 'opens Microsoft\'s installer with the C++ build tools and Clang selected'),
    'reset-settings': (cmd_reset_settings, 'puts the game\'s settings (dcc.toml) back to their defaults'),
    'update': (cmd_update, 'whether there is a newer release; --install downloads its installer'),
}
# The commands that do work, each with its file in logs/ (status, toolchain
# and inspect only look, and the launcher runs them often).
LOGGED = ('prepare', 'build', 'awards', 'compiler')


def main():
    global LANG, LAUNCHER_VERSION
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--root', default=ROOT)
    ap.add_argument('--lang', choices=('en', 'pt'))
    ap.add_argument('--launcher-version', default='')
    sub = ap.add_subparsers(dest='command', required=True)
    for name, (_, help) in COMMANDS.items():
        p = sub.add_parser(name, help=help)
        if name in ('inspect', 'prepare'):
            p.add_argument('path')
        if name == 'prepare':
            p.add_argument('--gamertag', help='the gamertag to import a profile with')
        if name == 'update':
            p.add_argument('--install', action='store_true', help='download the installer of the newest release')
        if name == 'build':
            p.add_argument('--clean', action='store_true',
                           help='first take away what earlier builds left (out/build, generated/)')
        if name == 'report':
            p.add_argument('--failed', help='the command that failed (prepare, build, play...)')
            p.add_argument('--error', help='what it said')
            p.add_argument('--version', help='the launcher\'s version')
    args = ap.parse_args()
    LANG = args.lang or system_language()
    LAUNCHER_VERSION = args.launcher_version
    paths = Paths(os.path.abspath(args.root))
    if args.command in LOGGED:
        open_log(paths.root, args.command)

    def failed(text):
        """What went wrong, and where the whole log is."""
        if LOG_NAME:
            text = text.rstrip()
            if not text.endswith(('.', '!', '?')):
                text += '.'
            text += ' ' + tr('The whole log is in %s.', 'O registro completo está em %s.') % LOG_NAME
        emit('error', text=text)

    try:
        COMMANDS[args.command][0](paths, args)
    except SetupError as e:
        failed(str(e))
        emit('done', ok=False)
        return 1
    except Exception as e:  # a bug: the launcher shows it, with where it happened
        failed('%s: %s' % (type(e).__name__, e))
        for line in traceback.format_exc().splitlines():
            log(line)
        emit('done', ok=False)
        return 1
    emit('done', ok=True)
    return 0


if __name__ == '__main__':
    sys.exit(main())
