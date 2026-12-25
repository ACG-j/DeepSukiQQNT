#!/usr/bin/env python3
"""Prepare the ARM64 mcpp build directory (all deps are managed by mcpp.toml)."""

from __future__ import annotations

import argparse
from pathlib import Path

from build_release import ROOT, check_version


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--work', type=Path, default=ROOT / 'build/windows-arm64-mcpp')
    args = parser.parse_args()
    check_version()
    prefix = args.work.resolve() / 'deps'
    prefix.mkdir(parents=True, exist_ok=True)
    print(prefix)


if __name__ == '__main__':
    main()
