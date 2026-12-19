#!/usr/bin/env python3
"""Exercise the project's mcpp source globs and module cache without linking the QQNT runtime."""

import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
FIXTURES = ROOT / 'scripts/module_probe'


def verify(root, expected):
    output = subprocess.check_output(
        ['mcpp', 'run', '--offline', 'qqnt_probe'], cwd=root, text=True)
    if f'probe={expected}' not in output.splitlines():
        raise SystemExit(f'Expected probe={expected}, got {output!r}')
    print(f'probe={expected} OK', flush=True)


def prepare(root):
    # Keep the real manifest, but not the native dependency linker in build.mcpp.
    shutil.copyfile(ROOT / 'mcpp.toml', root / 'mcpp.toml')
    for folder in ('include', 'tools', 'tests', 'src/probe', 'src/util'):
        (root / 'qqnt' / folder).mkdir(parents=True)
    shutil.copyfile(ROOT / 'qqnt/src/qqnt.cppm', root / 'qqnt/src/qqnt.cppm')
    saturation = Path('qqnt/src/util/saturating_u32.cppm')
    shutil.copyfile(ROOT / saturation, root / saturation)
    version = Path('qqnt/include/deepsuki/qqnt/version.hpp')
    (root / version).parent.mkdir(parents=True)
    shutil.copyfile(ROOT / version, root / version)
    interface = root / 'qqnt/src/probe/value.cppm'
    implementation = root / 'qqnt/src/probe/value.cpp'
    shutil.copyfile(FIXTURES / 'value.cppm', interface)
    shutil.copyfile(FIXTURES / 'value.cpp', implementation)
    shutil.copyfile(FIXTURES / 'main.cpp', root / 'qqnt/tools/qqnt_probe.cpp')
    (root / 'qqnt/tools/qqnt_onebot.cpp').write_text('int main() {}\n')
    subprocess.run(['mcpp', 'build', '--offline', '--strict'], cwd=root, check=True)
    return interface, implementation


def check(root):
    interface, implementation = prepare(root)
    verify(root, 11)
    implementation.write_text(implementation.read_text().replace('return 10;', 'return 20;'))
    verify(root, 21)
    interface.write_text(interface.read_text().replace('revision = 1;', 'revision = 2;'))
    verify(root, 22)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--prepare', type=Path, metavar='NEW_DIR',
                        help='build a fresh workspace for mcppls without the incremental edits')
    args = parser.parse_args()
    if args.prepare is None:
        with tempfile.TemporaryDirectory(prefix='qqnt-modules-') as tmp:
            check(Path(tmp))
    else:
        if args.prepare.exists():
            parser.error('--prepare requires a new directory')
        args.prepare.mkdir(parents=True)
        prepare(args.prepare)
        print(f'Open {args.prepare.resolve()} and inspect qqnt/tools/qqnt_probe.cpp')
