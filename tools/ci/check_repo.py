"""Check that the repository holds no proprietary or private files.

Rules (see CLAUDE.md):
- original/ holds only README.md and MANIFEST.sha256. The game files are proprietary.
- No config.txt: the server config files have passwords.
- No build/ and no Ghidra project: they are local and large, and build/recordings has
  player names and chat.
- libogg and libvorbis are the files of their authors (third_party/vorbis/ORIGINAL.sha256).
- No game data or executables, except the plugin DLLs of the friend's server manager.

Usage: python -I tools/ci/check_repo.py    (exit code 1 when a rule fails)
"""
import hashlib
import re
import subprocess
import sys
from pathlib import Path

ALLOWED_ORIGINAL = {'original/README.md', 'original/MANIFEST.sha256'}
BINARY = re.compile(r'\.(exe|dll|so|dylib|bin|srk|sbl|sbb|sbc|csm|pak|ogg|wav|gbf|gpr)$', re.I)
# The short recordings of the gate: only the memory pages the calls read, with names, addresses and
# paths replaced (instrumentation/recording/trim_snapshot.py). One folder for each recording.
# The sounds of the example mods are free files. The CREDITS.txt of each mod names the source and the license of each one, so the rule names each file.
ALLOWED_BINARY = re.compile(r'^(third_party/server-manager/plugins/native/[^/]+\.dll'
                            r'|data/gate/[^/]+/[^/]+/sv_snapshot\.bin'
                            r'|examples/demo-guns/sound/(nail_gun|nail_reload|toy_blaster|toy_reload)\.wav'
                            r'|examples/attachments/sound/quiet_shot\.wav|examples/containers/sound/(safe_open|safe_lock|safe_rattle)\.wav|examples/props/sound/(door_open|door_close|rattle)\.wav'
                            r'|examples/shops/sound/register\.wav|examples/sounds/sound/(motor|siren|bar)\.wav|examples/lights/sound/siren\.wav'
                            r'|library/overrosa\.lib/sound/(explosion_near_[1-4]|explosion_far_[12]|nuclear_near|nuclear_far)\.wav)$')
LEGACY_INSTRUMENTATION = ('hook/', 'src/tests/', 'tools/ghidra/', 'tools/recording/')



def changed_library():
    """The files of third_party/vorbis that are not the ones of ORIGINAL.sha256."""
    folder = Path('third_party/vorbis')
    listed = dict(reversed(line.split(None, 1)) for line in (folder / 'ORIGINAL.sha256').read_text().splitlines() if not line.startswith('#'))
    own = {'README.md', 'ORIGINAL.sha256', 'include/ogg/os_types.h'}
    for path in folder.rglob('*'):
        name = path.relative_to(folder).as_posix()
        if path.is_file() and name not in own:
            # A checkout on Windows can have other ends of lines.
            if listed.pop(name, None) != hashlib.sha256(path.read_bytes().replace(b'\r\n', b'\n')).hexdigest():
                yield name, 'is not the file of ORIGINAL.sha256'
    for name in listed:
        yield name, 'is missing'


def main():
    files = subprocess.run(['git', 'ls-files'], capture_output=True, text=True, check=True).stdout.split('\n')
    bad = []
    for f in filter(None, files):
        if f.startswith('original/') and f not in ALLOWED_ORIGINAL:
            bad.append((f, 'proprietary game file in original/'))
        elif f.split('/')[-1].lower() == 'config.txt':
            bad.append((f, 'server config (passwords)'))
        elif f.startswith(('build/', 'ghidra-project/')) or '.rep/' in f:
            bad.append((f, 'local build or Ghidra project'))
        elif (f.startswith(LEGACY_INSTRUMENTATION)
              or (f.startswith('tools/lift/') and f != 'tools/lift/pipeline.sh')
              or f in ('src/platform/plat_test.c', 'src/platform/plat_test.h',
                       'src/standalone/record_shim.c')):
            bad.append((f, 'verification source outside instrumentation/'))
        elif BINARY.search(f) and not ALLOWED_BINARY.match(f):
            bad.append((f, 'binary or game data'))
    bad += [('third_party/vorbis/' + f, why) for f, why in changed_library()]
    for f, why in bad:
        print(f'{f}: {why}')
    print(f'{len(files) - 1} files checked, {len(bad)} problem(s)')
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
