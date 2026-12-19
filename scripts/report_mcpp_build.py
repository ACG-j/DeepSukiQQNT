#!/usr/bin/env python3
"""Report the mcpp build time and the compiler's named-module dependency graph."""

from collections import Counter
from graphlib import TopologicalSorter
import json
from pathlib import Path
import sys


def summarize(report):
    result = json.loads(report.read_text(encoding='utf-8').splitlines()[-1])['data']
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
    summarize(Path(sys.argv[1]))
