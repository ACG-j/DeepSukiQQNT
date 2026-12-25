#!/usr/bin/env python3
"""Prepare the native QQNT editor model without building QQNT or running tests."""

import subprocess

from build_release import ROOT


def run(*args):
    subprocess.run(args, cwd=ROOT, check=True)


if __name__ == '__main__':
    # Unlike emit, build also initializes a pristine mcpp home. Configure-only
    # includes dev-dependencies, tests and the CLI entry points in the database.
    run('mcpp', 'build', '--strict', '--configure-only')
