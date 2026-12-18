#!/usr/bin/env python3
"""Check QQNT's literal project-local includes and C++ module dependencies.

This is a source check, not a preprocessor or build scanner. It considers all
conditional branches, ignores macro expansion and external dependencies, and
reads the include roots used by the project (the including directory for
quoted headers, then qqnt/include).
"""

import argparse
from collections import defaultdict
from pathlib import Path, PurePosixPath
import re


CPP_SUFFIXES = {'.c', '.cc', '.cpp', '.cppm', '.cxx', '.cxxm', '.ixx', '.h', '.hh', '.hpp', '.hxx'}
# Outside these known business boundaries, check for directory cycles without
# imposing an order on unrelated folders. Adapters can call the runtime, not vice versa.
LAYER = {'protocol': 0, 'session': 1, 'runtime': 2, 'onebot11': 3, 'milky': 3, 'native': 3}

# Keep offsets/newlines when masking comments and literals, so fake directives
# in (including raw) strings are ignored and header arguments can be read back.
NON_CODE = re.compile(r'''
    /\*(?s:.*?)\*/ | //[^\n]*
    | R"(?P<delimiter>[^()\\\s]{0,16})\((?s:.*?)\)(?P=delimiter)"
    | (?P<quoted>"(?:\\[^\n]|[^"\\\n])*")
    | (?<![\w'])'(?:\\[^\n]|[^'\\\n])+'
''', re.VERBOSE)
MODULE_NAME = r'[a-zA-Z_]\w*(?:\s*\.\s*[a-zA-Z_]\w*)*'
MODULE_ID = rf'(?:{MODULE_NAME}(?:\s*:\s*{MODULE_NAME})?|:\s*{MODULE_NAME})'
HEADER = r'"[^"\n]+"|<[^>\n]+>'
DIRECTIVE = re.compile(
    rf'^[ \t]*\#[ \t]*include[ \t]*(?P<include>{HEADER})'
    rf'|(?:^|(?<=;))[ \t]*(?P<export>export\s+)?(?P<kind>module|import)\s+'
    rf'(?:(?P<header>{HEADER})|(?P<name>{MODULE_ID}))\s*;',
    re.MULTILINE,
)


def mask(match):
    if match.group('quoted'):
        return '"' + ' ' * (len(match[0]) - 2) + '"'
    return re.sub(r'[^\n]', ' ', match[0])


def directives(path):
    text = path.read_text(encoding='utf-8-sig')
    for match in DIRECTIVE.finditer(NON_CODE.sub(mask, text)):
        line = text.count('\n', 0, match.start()) + 1
        kind = match['kind'] or '#include'
        if match['export']:
            kind = 'export ' + kind
        if match['include'] or match['header']:
            start, end = match.span('include' if match['include'] else 'header')
            yield line, kind, text[start:end]
        else:
            yield line, kind, ''.join(match['name'].split())


def module_unit(kind, name):
    return kind in {'module', 'export module'} and not name.startswith((':', '"', '<'))


def directory(file):
    path = PurePosixPath(file)
    for root in (PurePosixPath('qqnt/include/deepsuki/qqnt'), PurePosixPath('qqnt/src')):
        if path.is_relative_to(root):
            parts = path.relative_to(root).parts
            # A top-level leaf (e.g. version.hpp) is not an aggregate directory.
            return parts[0] if len(parts) > 1 else file
    return path.parts[1]


def cycles(graph):
    """Yield concrete DFS back-edge chains, not every permutation of a cycle."""
    visited = set()
    active = {}
    stack = []

    def visit(node):
        visited.add(node)
        active[node] = len(stack)
        stack.append(node)
        for target in sorted(graph.get(node, ())):
            if target in active:
                yield stack[active[target]:] + [target]
            elif target not in visited:
                yield from visit(target)
        stack.pop()
        del active[node]

    for node in sorted(graph):
        if node not in visited:
            yield from visit(node)


def reverse_edges(files):
    # Follow actual files through unclassified facades. Joining unrelated
    # files just because they share a directory would invent import paths.
    for source in files:
        left = directory(source)
        if left not in LAYER:
            continue
        pending = [(source, '')]
        seen = set()
        while pending:
            current, chain = pending.pop()
            for target, detail in files.get(current, {}).items():
                right = directory(target)
                if right in LAYER:
                    if LAYER[left] < LAYER[right]:
                        yield f'reverse directory dependency ({left} -> {right}): {chain}{detail}'
                elif target not in seen:
                    seen.add(target)
                    pending.append((target, chain + detail + '\n  '))


def check(root):
    sources = sorted({path for folder in ('include', 'src', 'tests', 'tools')
                      for path in (root / 'qqnt' / folder).rglob('*')
                      if path.suffix.lower() in CPP_SUFFIXES and path.is_file()})
    if not sources:
        print(f'FAIL: no QQNT sources under {root}')
        return 1
    units = {path.relative_to(root).as_posix(): list(directives(path)) for path in sources}
    paths = {path.resolve(): path.relative_to(root).as_posix() for path in sources}
    modules = {}
    errors = []
    for source, refs in units.items():
        for line, kind, name in refs:
            # Primary implementation units consume the interface, not provide it.
            # An unexported partition can still provide a target for import :part.
            if module_unit(kind, name) and (kind == 'export module' or ':' in name):
                previous = modules.setdefault(name, source)
                if previous != source:
                    errors.append(f'{source}:{line}: duplicate module {name} (also {previous})')

    files = defaultdict(dict)
    for source, refs in units.items():
        owner = ''
        for line, kind, name in refs:
            target = None
            if name.startswith(('"', '<')):
                header = name[1:-1]
                roots = [root / 'qqnt/include']
                if name.startswith('"'):
                    roots.insert(0, (root / source).parent)
                for include_root in roots:
                    if target := paths.get((include_root / header).resolve()):
                        break
            elif module_unit(kind, name):
                owner = name.split(':', 1)[0]
                if kind == 'module' and ':' not in name:
                    target = modules.get(name)  # Implicit import of the primary interface.
            elif kind in {'import', 'export import'}:
                target = modules.get(owner + name if name.startswith(':') else name)
            if target:
                files[source].setdefault(target, f'{source}:{line}: {kind} {name} -> {target}')

    directories = defaultdict(dict)
    for source, edges in files.items():
        for target, detail in edges.items():
            left, right = directory(source), directory(target)
            if left == right:
                continue
            directories[left].setdefault(right, detail)
    errors.extend(reverse_edges(files))

    for title, graph in (('file dependency cycle', files), ('directory dependency cycle', directories)):
        for cycle in cycles(graph):
            details = '\n  '.join(graph[a][b] for a, b in zip(cycle, cycle[1:]))
            errors.append(f'{title}: {" -> ".join(cycle)}\n  {details}')
    for error in errors:
        print(f'FAIL {error}')
    print(f'Checked {len(units)} QQNT C/C++ files; {len(errors)} dependency violations.')
    return int(bool(errors))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path(__file__).resolve().parents[1],
                        help='source checkout to scan (default: this repository)')
    raise SystemExit(check(parser.parse_args().root.resolve()))
