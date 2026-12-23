#!/usr/bin/env python3
"""Build the native static dependencies consumed by the ARM64 mcpp build."""

from __future__ import annotations

import argparse
from pathlib import Path

from build_release import ROOT, build_silk, build_trantor, check_version


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--triplet', required=True)
    parser.add_argument('--vcpkg-root', required=True, type=Path)
    parser.add_argument('--work', type=Path, default=ROOT / 'build/windows-arm64-mcpp')
    args = parser.parse_args()
    check_version()
    toolchain = args.vcpkg_root.resolve() / 'scripts' / 'buildsystems' / 'vcpkg.cmake'
    if not toolchain.is_file():
        raise SystemExit(f'missing vcpkg toolchain: {toolchain}')
    work = args.work.resolve()
    prefix = work / 'deps'
    link = [
        '-DCMAKE_CXX_FLAGS=-stdlib=libc++ -Wno-error=deprecated-declarations -Wno-error=unused-result -Wno-unused-command-line-argument',
        '-DCMAKE_EXE_LINKER_FLAGS_RELEASE=-static',
    ]
    build_trantor(work / 'trantor', prefix, toolchain, args.triplet, link)
    build_silk(work / 'silk', prefix, [
        f'-DCMAKE_TOOLCHAIN_FILE={toolchain}',
        f'-DVCPKG_TARGET_TRIPLET={args.triplet}',
        f'-DVCPKG_INSTALLED_DIR={ROOT / "vcpkg_installed"}',
        '-DVCPKG_MANIFEST_MODE=OFF',
    ])
    print(prefix)


if __name__ == '__main__':
    main()
