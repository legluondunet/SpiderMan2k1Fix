#!/usr/bin/env python3
"""Correlate a static TRG audit with V52 activation observations.

Only inspect complete segments of the explicitly selected level. A unique
ordered occurrence is a temporal candidate, never proof of causal ownership.
The caller must supply the original TRG for that level; the trace does not
authenticate its hash. Never use this output to enable runtime carry.
"""
import argparse
import json
from pathlib import Path


def correlate(graph, coverage, level):
    results = []
    for run in coverage['runs']:
        if run['errors']:
            results.append({'mode': run['mode'], 'status': 'invalid_trace'})
            continue
        for epoch in run['epochs']:
            summary = epoch['summary']
            if not summary or summary['name'] != level:
                continue
            if not epoch['complete_segment']:
                results.append({'mode': run['mode'], 'epoch': epoch['epoch'],
                                'status': 'incomplete_segment'})
                continue
            by_node = {}
            for row in epoch['nodes']:
                by_node.setdefault(row['node'], []).append(row)
            paths = []
            for candidate in graph['linear_candidates']:
                nodes, durations = candidate['nodes'], candidate['durations']
                flips = []
                reason = None
                if len(nodes) < 2 or len(nodes) != len(durations) or len(set(nodes)) != len(nodes):
                    raise ValueError('invalid static path')
                for node, duration in zip(nodes, durations):
                    rows = by_node.get(node, [])
                    if not rows:
                        reason = 'missing_activation'
                        break
                    if len(rows) != 1 or rows[0]['count'] != 1 or len(rows[0]['activation_flips']) != 1:
                        reason = 'ambiguous_activation'
                        break
                    if rows[0]['original'] != duration:
                        reason = 'duration_mismatch'
                        break
                    flips.append(rows[0]['activation_flips'][0])
                if reason is None and any(b <= a for a, b in zip(flips, flips[1:])):
                    reason = 'not_strictly_ordered'
                row = {'nodes': nodes, 'status': reason or 'ordered_candidate'}
                if reason is None:
                    row['activation_flips'] = flips
                    row['intervals_flips'] = [b-a for a,b in zip(flips, flips[1:])]
                paths.append(row)
            results.append({'mode': run['mode'], 'epoch': epoch['epoch'],
                            'status': 'inspected', 'paths': paths})
    return {'level': level, 'static_sha256': graph['sha256'],
            'unknown_layout_count': len(graph['unknown_layout']),
            'malformed_count': len(graph['malformed']),
            'results': results, 'runtime_carry_authorized': False,
            'warning': 'TRG identity is caller-supplied; ordered activations do not prove causal ownership. Flip intervals are not native ticks.'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('graph', type=Path)
    parser.add_argument('coverage', type=Path)
    parser.add_argument('--level', required=True)
    args = parser.parse_args()
    graph = json.loads(args.graph.read_text(encoding='utf-8-sig'))
    coverage = json.loads(args.coverage.read_text(encoding='utf-8-sig'))
    print(json.dumps(correlate(graph, coverage, args.level), indent=2))


if __name__ == '__main__':
    main()
