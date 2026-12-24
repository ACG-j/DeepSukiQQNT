#!/usr/bin/env python3
"""Prepare the native QQNT editor model without building QQNT or running tests."""

import argparse
import os
import subprocess
import sys

from build_release import ROOT
from build_silk import build_silk


def run(*args):
    subprocess.run(args, cwd=ROOT, check=True)


def install_silk():
    build_silk(ROOT / 'build/mcpp-silk', ROOT / 'build/mcpp-deps')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--silk', action='store_true', help='install local static SKP_Silk_SDK on Linux')
    parser.add_argument('--trantor', action='store_true', help=argparse.SUPPRESS)
    args = parser.parse_args()
    if args.silk or args.trantor:
        if not sys.platform.startswith('linux') or os.getenv('DEEPSUKI_MCPP_PREFIX'):
            parser.error('--silk requires native Linux with no explicit dependency prefix')
        install_silk()
    # Unlike emit, build also initializes a pristine mcpp home. Configure-only
    # includes dev-dependencies, tests and the CLI entry points in the database.
    run('mcpp', 'build', '--strict', '--configure-only')
