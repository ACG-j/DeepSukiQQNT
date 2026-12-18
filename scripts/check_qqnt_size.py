#!/usr/bin/env python3
"""Check the physical line budget of QQNT C++ files changed on a branch."""

import argparse
from pathlib import PurePosixPath
import subprocess

TARGET = 400
LIMIT = 600
SUFFIXES = {'.cc', '.cpp', '.cppm', '.cxx', '.cxxm', '.ixx', '.h', '.hh', '.hpp', '.hxx'}


def git(*args):
    return subprocess.check_output(['git', *args])


def count_lines(blob):
    if not blob.strip('0'):  # A new path has no object at the merge base.
        return 0
    return len(git('cat-file', 'blob', blob).splitlines())


def check(base, head):
    ancestor = git('merge-base', base, head).decode().strip()
    # A new path must meet the limit even if Git would detect a rename or copy.
    records = git('diff', '--raw', '--no-abbrev', '-z', '--no-renames',
                  '--diff-filter=AMT', ancestor, head, '--', 'qqnt/').split(b'\0')
    violations = 0
    checked = 0
    for meta, raw_path in zip(records[::2], records[1::2]):
        path = raw_path.decode(errors='backslashreplace')
        if PurePosixPath(path).suffix.lower() not in SUFFIXES:
            continue
        _, _, old, new, _ = meta.decode().split()
        before, after = count_lines(old), count_lines(new)
        checked += 1
        if after > max(LIMIT, before):
            violations += 1
            print(f'FAIL {path!r}: {before} -> {after} lines (limit {max(LIMIT, before)})')
        elif after > TARGET:
            print(f'REVIEW {path!r}: {before} -> {after} lines; check responsibility boundaries')
    print(f'Checked {checked} changed C++ files; {violations} over budget.')
    return violations


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base', help='base branch or commit')
    parser.add_argument('head', nargs='?', default='HEAD', help='proposed commit (default HEAD)')
    args = parser.parse_args()
    raise SystemExit(int(check(args.base, args.head) != 0))
