#!/usr/bin/env python3
"""Prepare the native QQNT editor model without building QQNT or running tests."""

import argparse
import os
import subprocess
import sys

from build_release import ROOT, fetch_trantor


def run(*args):
    subprocess.run(args, cwd=ROOT, check=True)


def install_trantor():
    build = ROOT / 'build/mcpp-trantor'
    run('cmake', '-S', fetch_trantor(), '-B', build, '-G', 'Ninja',
        '-DCMAKE_BUILD_TYPE=Release', '-DBUILD_TESTING=OFF', '-DBUILD_SHARED_LIBS=OFF',
        '-DCMAKE_INSTALL_LIBDIR=lib', f'-DCMAKE_INSTALL_PREFIX={ROOT / "build/mcpp-deps"}',
        '-DCMAKE_CXX_FLAGS=-Wno-error=deprecated-declarations')
    run('cmake', '--build', build, '--parallel', str(min(6, os.cpu_count() or 1)))
    run('cmake', '--install', build)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--trantor', action='store_true', help='install local static Trantor on Linux')
    args = parser.parse_args()
    if args.trantor:
        if not sys.platform.startswith('linux') or os.getenv('DEEPSUKI_MCPP_PREFIX'):
            parser.error('--trantor requires native Linux with no explicit dependency prefix')
        install_trantor()
    # Unlike an ordinary build, the editor plan resolves dev-dependencies too.
    output = ROOT / 'target/compile_commands.json'
    output.parent.mkdir(exist_ok=True)
    run('mcpp', 'emit', 'build-database', '--strict', '--spec', 'compile-commands', '-o', output)
