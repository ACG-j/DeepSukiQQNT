#!/usr/bin/env python3
"""Build a relocatable QQNT executable with native mcpp for packaging."""

import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def build_binary(destination: Path) -> Path:
    env = os.environ.copy()
    args = ['mcpp', 'build', '--release', '--strict', '-j', 'auto', '--message-format', 'json']
    if sys.platform == 'linux':
        # The target needs the runtime image's glibc, not mcpp's private loader.
        args += ['--sysroot', 'glibc@system']
        if platform.machine() == 'aarch64':
            env['MCPP_TOOLCHAIN'] = 'path:' + str(Path(shutil.which('mcpp')).parents[1] / 'native')
        else:
            args += ['--toolchain', 'gcc@latest']
        env['DEEPSUKI_MCPP_DISTRIBUTE'] = '1'
    result = subprocess.run(args, cwd=ROOT, env=env, stdout=subprocess.PIPE)
    if result.returncode:
        sys.stderr.buffer.write(result.stdout[-4096:])
        result.check_returncode()
    return copy_binary(result.stdout, destination)


def copy_binary(report: bytes, destination: Path) -> Path:
    """Stage a copy; never strip or patch the compiler's own output."""
    data = json.loads(report.splitlines()[-1])['data']
    if data['status'] != 'ok' or data['configuration']['profile'] != 'release':
        raise SystemExit('expected a successful mcpp release build')
    binary, = (item['path'] for item in data['artifacts'] if item['name'] == 'qqnt_onebot')
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(binary, destination)
    if sys.platform == 'linux':
        loader = {'x86_64': '/lib64/ld-linux-x86-64.so.2',
                  'aarch64': '/lib/ld-linux-aarch64.so.1'}[platform.machine()]
        interpreter = subprocess.check_output(['patchelf', '--print-interpreter', destination], text=True)
        if not Path(interpreter.strip()).samefile(loader):
            raise SystemExit(f'expected system loader {loader}, got {interpreter.strip()}')
        subprocess.run(['patchelf', '--remove-rpath', destination], check=True)
    return destination


if __name__ == '__main__':
    build_binary(Path(sys.argv[1]))
