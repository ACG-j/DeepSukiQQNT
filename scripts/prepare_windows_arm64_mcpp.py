#!/usr/bin/env python3
"""Build the native static dependencies consumed by the ARM64 mcpp build."""

from __future__ import annotations

import argparse
from pathlib import Path

from build_release import ROOT, build_silk, check_version


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--work', type=Path, default=ROOT / 'build/windows-arm64-mcpp')
    args = parser.parse_args()
    check_version()
    work = args.work.resolve()
    prefix = work / 'deps'
    build_silk(work / 'silk', prefix, [])
    print(prefix)


if __name__ == '__main__':
    main()
