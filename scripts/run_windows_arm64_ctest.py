#!/usr/bin/env python3
"""Build and run the Windows ARM64 offline suite with release dependencies."""

import argparse
import json
import subprocess
import sys
from pathlib import Path

from build_release import ROOT, build_silk, build_trantor, check_version, cmake_configure, run

INTEGRATION_TESTS = {
    "qqnt_c_consumer", "qqnt_config_integration", "qqnt_management_integration",
    "qqnt_onebot_message_integration", "qqnt_probe_integration",
}


def check_test_registration(ctest: list[str], integration_only: bool) -> None:
    listing = subprocess.check_output(ctest + ["--show-only=json-v1"], cwd=ROOT)
    tests = json.loads(listing)["tests"]
    missing = INTEGRATION_TESTS - {test["name"] for test in tests if test.get("command")}
    if missing:
        raise SystemExit("Missing CTest integration tests: " + ", ".join(sorted(missing)))
    if integration_only:
        return
    catch_tests = sum(
        Path(test["command"][0]).stem == "deepsuki_qqnt_tests"
        for test in tests if test.get("command")
    )
    if not catch_tests:
        raise SystemExit("CTest did not discover any Catch2 test cases")
    print(f"CTest discovered {catch_tests} Catch2 cases and {len(INTEGRATION_TESTS)} QQNT integration tests", flush=True)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--triplet", required=True)
    parser.add_argument("--vcpkg-root", required=True, type=Path)
    parser.add_argument("--integration-only", action="store_true")
    args = parser.parse_args()
    check_version()
    toolchain = args.vcpkg_root.resolve() / "scripts" / "buildsystems" / "vcpkg.cmake"
    if not toolchain.is_file():
        raise SystemExit(f"missing vcpkg toolchain: {toolchain}")
    work = ROOT / "build" / "windows-arm64-ci"
    prefix = work / "deps"
    build = work / "qqnt"
    link = ["-DCMAKE_EXE_LINKER_FLAGS_RELEASE=-static"]
    build_trantor(work / "trantor", prefix, toolchain, args.triplet, link)
    build_silk(work / "silk", prefix, [
        f"-DCMAKE_TOOLCHAIN_FILE={toolchain}",
        f"-DVCPKG_TARGET_TRIPLET={args.triplet}",
        f"-DVCPKG_INSTALLED_DIR={ROOT / 'vcpkg_installed'}",
        "-DVCPKG_MANIFEST_MODE=OFF",
    ])
    cmake_configure(ROOT, build, prefix, toolchain, args.triplet, link + [
        "-DDEEPSUKI_QQNT_BUILD_TESTS=ON",
        f"-DDEEPSUKI_QQNT_BUILD_CATCH2={'OFF' if args.integration_only else 'ON'}",
        "-DDEEPSUKI_QQNT_BUILD_TOOLS=ON",
        f"-DPython3_EXECUTABLE={Path(sys.executable).as_posix()}",
    ])
    run(["cmake", "--build", str(build)])
    # Match the other compatibility jobs: no QSign service suite in QQNT CI.
    ctest = ["ctest", "--test-dir", str(build), "-E", "^qsign_auth$"]
    check_test_registration(ctest, args.integration_only)
    run(ctest + ["--no-tests=error", "--output-on-failure", "--timeout", "90"])


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as exc:
        sys.exit(exc.returncode)
