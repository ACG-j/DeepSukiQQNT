#!/usr/bin/env python3
"""Exercise the project's mcpp source globs and module cache without QQNT dependencies."""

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


def check(root):
    # Keep the real manifest, but not the native dependency linker in build.mcpp.
    shutil.copyfile(ROOT / 'mcpp.toml', root / 'mcpp.toml')
    for folder in ('include', 'tools', 'tests', 'src/probe'):
        (root / 'qqnt' / folder).mkdir(parents=True)
    shutil.copyfile(ROOT / 'qqnt/src/qqnt.cppm', root / 'qqnt/src/qqnt.cppm')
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
    verify(root, 11)
    implementation.write_text(implementation.read_text().replace('return 10;', 'return 20;'))
    verify(root, 21)
    interface.write_text(interface.read_text().replace('revision = 1;', 'revision = 2;'))
    verify(root, 22)


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='qqnt-modules-') as tmp:
        check(Path(tmp))
