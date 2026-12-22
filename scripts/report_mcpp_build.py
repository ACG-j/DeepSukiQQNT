#!/usr/bin/env python3
"""Report the mcpp build time and the compiler's named-module dependency graph."""

from collections import Counter
from graphlib import TopologicalSorter
import json
import os
from pathlib import Path
import sys


def record_summary(record):
    if not record or not record.is_file():
        return
    edges = []
    cached_units = 0
    for line in record.read_text(encoding='utf-8').splitlines():
        try:
            row = json.loads(line)
        except json.JSONDecodeError:
            continue
        if row.get('cached') is True:
            cached_units += int(row.get('units', 0) or 0)
            continue
        # mcpp emits one edge row per compile. Do not rely on a relative
        # output prefix: Windows records use absolute paths and separators.
        if 'output' in row and ('ms' in row or 'started_ms' in row or 'served' in row):
            edges.append(row)
    if not edges and not cached_units:
        return
    hits = sum(row.get('served') is True for row in edges)
    total = len(edges) + cached_units
    print(f'\n#### Incremental unit cache\n\nUnits: **{total}** · hits: **{hits + cached_units}** · compiled: **{len(edges) - hits}** · hit rate: **{(hits + cached_units) / total:.1%}**')


def summarize(report, record=None):
    result = json.loads(report.read_text(encoding='utf-8').splitlines()[-1])['data']
    record_summary(record)
    seconds = (result['finishedAt'] - result['startedAt']) / 1000
    print(f"### mcpp {result['configuration']['triple']} ({result['configuration']['profile']})")
    print(f'\nBuild: **{seconds:.2f} s** (excludes test suite and dependency setup).')
    root = Path(result['configuration']['outputDir'])
    # A warm cache can omit scanner results. Missing measurements are not zero.
    if not (root / '.ninja_log').is_file():
        return
    costs = {}
    for row in (root / '.ninja_log').read_text().splitlines()[1:]:
        start, end, _, output, _ = row.split('\t')
        costs[output] = int(end) - int(start)

    edges, outputs, consumers = {}, {}, Counter()
    for path in (root / 'obj').rglob('*.ddi'):
        for rule in json.loads(path.read_text())['rules']:
            imports = {r['logical-name'] for r in rule.get('requires', [])
                       if r['logical-name'].startswith('deepsuki.')}
            consumers.update(imports)
            for module in rule.get('provides', []):
                name = module['logical-name']
                if name.startswith('deepsuki.'):
                    edges[name] = imports
                    outputs[name] = rule['primary-output']
    if not edges or consumers.keys() - edges.keys() or set(outputs.values()) - costs.keys():
        print('Module scan or timing data incomplete; no path estimate.')
        return
    # Only interface-to-interface edges constrain this chain. Implementation
    # imports count as consumers, not as prerequisites of their own interface.
    paths = {}
    for name in TopologicalSorter(edges).static_order():
        cost, chain = max((paths[dep] for dep in edges[name]), default=(0, []))
        paths[name] = cost + costs[outputs[name]], chain + [name]
    cost, chain = max(paths.values())
    deepest = {}
    for name in paths:
        deepest[name] = max((deepest[d] for d in edges[name]), key=len, default=[]) + [name]
    print('\nDeepest interface chain: ' + ' → '.join(max(deepest.values(), key=len)))
    print(f'\nLongest observed interface chain ({len(edges)} modules/partitions, '
          f'{cost / 1000:.2f} s of compile steps): ' + ' → '.join(chain))
    print('\nDirect importers: ' + ', '.join(f'{k} ({v})' for k, v in consumers.most_common(5)))


if __name__ == '__main__':
    if hasattr(sys.stdout, 'reconfigure'):
        sys.stdout.reconfigure(encoding='utf-8')
    record = Path(sys.argv[2]) if len(sys.argv) > 2 else (Path(os.environ['MCPP_BUILD_RECORD']) if os.getenv('MCPP_BUILD_RECORD') else None)
    summarize(Path(sys.argv[1]), record)
