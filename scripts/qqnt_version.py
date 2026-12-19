#!/usr/bin/env python3
"""Check or update kFrameworkVersion and its mcpp package.version mirror."""

from __future__ import annotations

import argparse
import os
import re
import sys
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VERSION_HEADER = "qqnt/include/deepsuki/qqnt/version.hpp"
MANIFEST = "mcpp.toml"
VERSION = re.compile(
    r"(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)"
    r"(?:-(alpha|beta|rc)\.([1-9][0-9]*))?"
)
PHASE = {"alpha": 0, "beta": 1, "rc": 2, None: 3}
HEADER_VERSION = re.compile(
    r'^[ \t]*inline[ \t]+constexpr[ \t]+std::string_view[ \t]+kFrameworkVersion\s*=\s*"([^"\r\n]*)"\s*;',
    re.MULTILINE,
)
# The manifest uses a simple [package] entry; no TOML dependency or reserialization.
PACKAGE_TABLE = re.compile(r"^[ \t]*\[package\][ \t]*(?:#[^\r\n]*)?\r?$", re.MULTILINE)
TABLE = re.compile(r"^[ \t]*\[", re.MULTILINE)
PACKAGE_VERSION_KEY = re.compile(r"^[ \t]*version[ \t]*=", re.MULTILINE)
PACKAGE_VERSION = re.compile(r'[ \t]*"([^"\r\n]*)"[ \t]*(?:#[^\r\n]*)?\r?$', re.MULTILINE)


def version_key(value: str) -> tuple[int, int, int, int, int]:
    match = VERSION.fullmatch(value)
    if not match:
        raise SystemExit(f"invalid version {value!r}: expected X.Y.Z or X.Y.Z-(alpha|beta|rc).N")
    major, minor, patch, phase, number = match.groups()
    return int(major), int(minor), int(patch), PHASE[phase], int(number or 0)


@dataclass(frozen=True)
class VersionField:
    path: Path
    text: str
    start: int
    end: int

    @property
    def value(self) -> str:
        return self.text[self.start:self.end]

    def replacement(self, value: str) -> bytes:
        return (self.text[:self.start] + value + self.text[self.end:]).encode("utf-8")


def read_text(path: Path) -> str:
    # Unlike Path.read_text(), this does not normalize CRLF on reading.
    try:
        return path.read_bytes().decode("utf-8")
    except (OSError, UnicodeError) as exc:
        raise SystemExit(f"cannot read {path}: {exc}") from exc


def read_header(root: Path) -> VersionField:
    path = root / VERSION_HEADER
    text = read_text(path)
    # Ignore commented-out declarations without shifting the replacement span.
    code = re.sub(r"//[^\r\n]*|/\*.*?\*/", lambda m: re.sub(r"[^\r\n]", " ", m[0]), text, flags=re.DOTALL)
    matches = list(HEADER_VERSION.finditer(code))
    if not matches:
        raise SystemExit(f"{VERSION_HEADER}: kFrameworkVersion was not found")
    if len(matches) != 1:
        raise SystemExit(f"{VERSION_HEADER}: multiple kFrameworkVersion declarations")
    return VersionField(path, text, *matches[0].span(1))


def read_manifest(root: Path) -> VersionField:
    path = root / MANIFEST
    text = read_text(path)
    tables = list(PACKAGE_TABLE.finditer(text))
    if len(tables) > 1:
        raise SystemExit(f"{MANIFEST}: multiple [package] tables")
    if tables:
        start = tables[0].end()
        next_table = TABLE.search(text, start)
        end = next_table.start() if next_table else len(text)
        keys = list(PACKAGE_VERSION_KEY.finditer(text, start, end))
        if len(keys) > 1:
            raise SystemExit(f"{MANIFEST}: multiple [package] version entries")
        if keys:
            version = PACKAGE_VERSION.match(text, keys[0].end(), end)
            if version:
                return VersionField(path, text, *version.span(1))
    raise SystemExit(f"{MANIFEST}: missing [package] version string")


def read_versions(root: Path) -> tuple[VersionField, VersionField]:
    header = read_header(root)
    manifest = read_manifest(root)
    version_key(header.value)
    version_key(manifest.value)
    if manifest.value != header.value:
        raise SystemExit(f"mcpp.toml package.version {manifest.value} does not match kFrameworkVersion {header.value}")
    return header, manifest


def check_version(root: Path = ROOT) -> str:
    header, _ = read_versions(root)
    actual = header.value
    ref = os.environ.get("GITHUB_REF", "")
    if ref.startswith("refs/tags/v") and ref != f"refs/tags/v{actual}":
        raise SystemExit(
            f"tag {ref.removeprefix('refs/tags/')} does not match kFrameworkVersion {actual}; "
            f"update {VERSION_HEADER} before tagging"
        )
    return actual


def set_version(root: Path, value: str, *, dry_run: bool = False) -> None:
    target = version_key(value)
    header, manifest = read_versions(root)
    if target < version_key(header.value):
        raise SystemExit(f"cannot downgrade kFrameworkVersion from {header.value} to {value}")
    if value == header.value:
        print(f"Version already {value}; no changes")
        return

    # Prepare both edits only after validating the source, mirror and target.
    updates = [(field.path, field.replacement(value)) for field in (header, manifest)]
    for field in (header, manifest):
        print(f"{field.path.relative_to(root)}: {field.value} -> {value}")
    if dry_run:
        print("Dry run; no files changed")
        return
    for path, data in updates:
        path.write_bytes(data)


def release_flag(root: Path, stable_tags: list[str]) -> str:
    """Decide the GitHub channel; older maintenance lines must not take Latest."""
    version = check_version(root)
    if "-" in version or (root / f".github/release-notes/v{version}.prerelease").is_file():
        return "--prerelease"
    current = version_key(version)
    for tag in stable_tags:
        if tag.startswith("v") and VERSION.fullmatch(tag[1:]) and version_key(tag[1:]) >= current:
            return "--latest=false"
    return "--latest"


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("check", help="verify source, mirror and release tag")
    commands.add_parser("release-flag", help="read published stable tags from stdin, one per line")
    update = commands.add_parser("set", help="update source and mirror together")
    update.add_argument("version")
    update.add_argument("--dry-run", action="store_true", help="preview changes without writing files")
    args = parser.parse_args()
    if args.command == "check":
        print(check_version())
    elif args.command == "release-flag":
        print(release_flag(ROOT, sys.stdin.read().splitlines()))
    else:
        set_version(ROOT, args.version, dry_run=args.dry_run)


if __name__ == "__main__":
    main()
