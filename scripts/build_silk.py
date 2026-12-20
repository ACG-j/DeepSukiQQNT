#!/usr/bin/env python3
"""Fetch, verify, and build the pinned pure-C SKP_Silk_SDK static library."""

from __future__ import annotations

import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tarfile
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
SILK_COMMIT = "a14c7b07aa4a313238a6d9fd7cef4e11e74ec206"
SILK_URL = f"https://github.com/foyoux/silk-codec/archive/{SILK_COMMIT}.tar.gz"
SILK_SHA256 = "354737b6cca4c8357b3d09a8b8ca6a2294ae6281dbb5f471aa7c72caa0d1c8ce"

SILK_CMAKE = """\
cmake_minimum_required(VERSION 3.16)
project(SKP_Silk_SDK LANGUAGES C)

file(GLOB SILK_C_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c")
add_library(SKP_Silk_SDK STATIC ${SILK_C_SOURCES})
target_include_directories(SKP_Silk_SDK
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/interface" "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
set_target_properties(SKP_Silk_SDK PROPERTIES
    C_STANDARD 99
    POSITION_INDEPENDENT_CODE ON
)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(SKP_Silk_SDK PRIVATE -w)
endif()

install(TARGETS SKP_Silk_SDK ARCHIVE DESTINATION lib)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/interface/" DESTINATION include/silk
    FILES_MATCHING PATTERN "*.h"
)
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE" DESTINATION share/licenses/SKP_Silk_SDK)
"""


def _sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def fetch_silk() -> Path:
    archive_path = ROOT / "build" / "silk-codec.tar.gz"
    source_dir = ROOT / "build" / f"silk-codec-{SILK_COMMIT}"
    archive_path.parent.mkdir(parents=True, exist_ok=True)
    if not archive_path.is_file() or _sha256(archive_path) != SILK_SHA256:
        print(f"downloading {SILK_URL}", flush=True)
        urllib.request.urlretrieve(SILK_URL, archive_path)
    actual = _sha256(archive_path)
    if actual != SILK_SHA256:
        raise SystemExit(f"SILK archive SHA-256 mismatch: {actual}")
    if not (source_dir / "interface" / "SKP_Silk_SDK_API.h").is_file():
        if source_dir.exists():
            shutil.rmtree(source_dir)
        with tarfile.open(archive_path, "r:gz") as archive:
            archive.extractall(ROOT / "build", filter="data")
    (source_dir / "CMakeLists.txt").write_text(SILK_CMAKE, encoding="utf-8")
    return source_dir


def build_silk(build_dir: Path, prefix: Path, extra_cmake_args: list[str] | None = None) -> None:
    source_dir = fetch_silk()
    cmd = [
        "cmake", "-S", str(source_dir), "-B", str(build_dir), "-G", "Ninja",
        "-DCMAKE_BUILD_TYPE=Release",
        f"-DCMAKE_INSTALL_PREFIX={prefix}",
        "-DCMAKE_INSTALL_LIBDIR=lib",
    ]
    if extra_cmake_args:
        cmd.extend(extra_cmake_args)
    print("+", " ".join(cmd), flush=True)
    subprocess.run(cmd, check=True, cwd=ROOT)
    jobs = str(min(6, os.cpu_count() or 1))
    subprocess.run(["cmake", "--build", str(build_dir), "--parallel", jobs], check=True, cwd=ROOT)
    subprocess.run(["cmake", "--install", str(build_dir)], check=True, cwd=ROOT)


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--prefix", type=Path, default=ROOT / "build" / "mcpp-deps")
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build" / "mcpp-silk")
    args = parser.parse_args()
    build_silk(args.build_dir.resolve(), args.prefix.resolve())
