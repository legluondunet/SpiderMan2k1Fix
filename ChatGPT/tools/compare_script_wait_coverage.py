#!/usr/bin/env python3
"""Compare V52 terminal-wait diagnostics, not actual script completion times.

Usage: python compare_script_wait_coverage.py OFF.log ON.log
Epochs are local to a run: report separately, never match epoch numbers
across runs or infer causal edges from repeated node activations.
"""
import argparse
from collections import defaultdict
import json
from pathlib import Path
import re

REFUSALS = ('environment_refused', 'state_refused', 'table_refused',
            'layout_refused', 'recheck_refused')
COUNTS = ('initial', *REFUSALS, 'adjusted', 'short_adjusted',
          'detail_omitted', 'observed', 'short_observed')

def fields(line):
    return dict(re.findall(r'(\w+)=([^\s;]+)', line))

def analyze(lines, mode):
    errors = []
    versions = []
    summaries = {}
    details = defaultdict(list)
    ids = []
    for number, line in enumerate(lines, 1):
        if 'FPS-TIMING:' in line and 'trace_version=' in line:
            versions.append(fields(line).get('trace_version'))
        try:
            if 'FPS-SCRIPT-COVERAGE: epoch=' in line:
                f = fields(line)
                epoch = int(f['epoch'])
                values = {k: int(f[k]) for k in COUNTS}
                if min(values.values()) < 0 or f['mode'] != mode:
                    raise ValueError('negative counter or unexpected mode')
                if values['initial'] != sum(values[k] for k in REFUSALS) + values['observed'] + values['adjusted']:
                    raise ValueError('coverage counters do not reconcile')
                inactive = 'adjusted' if mode == 'observe' else 'observed'
                active = 'observed' if mode == 'observe' else 'adjusted'
                if values[inactive] or values['short_' + inactive] or values['short_' + active] > values[active] or values['detail_omitted'] > values[active]:
                    raise ValueError('inconsistent mode/subset counters')
                first, flip = int(f['first_flip']), int(f['flip'])
                if first > flip or f['reason'] not in ('sample', 'boundary'):
                    raise ValueError('invalid summary boundary')
                prev = summaries.get(epoch)
                if prev and (prev['name'] != f['name'] or prev['first_flip'] != first or prev['flip'] > flip or prev['reason'] == 'boundary' or any(prev[k] > values[k] for k in COUNTS)):
                    raise ValueError('inconsistent cumulative summary')
                summaries[epoch] = dict(values, name=f['name'], first_flip=first, flip=flip, reason=f['reason'])
            elif 'FPS-SCRIPT-OBSERVE: id=' in line or 'FPS-SCRIPT-CADENCE: id=' in line:
                f = fields(line)
                actual = 'observe' if 'FPS-SCRIPT-OBSERVE:' in line else 'adjust'
                if actual != mode:
                    raise ValueError('unexpected detail mode')
                row = {k: int(f[k]) for k in ('id', 'epoch', 'flip_before', 'node', 'original')}
                row['name'] = f['name']
                if not 1 <= row['original'] <= 65535 or row['node'] < 0:
                    raise ValueError('invalid detail values')
                if mode == 'adjust':
                    row.update({k: int(f[k]) for k in ('adjusted', 'native_span', 'reference_span', 'trial_span')})
                    if row['trial_span'] - row['reference_span'] not in (0, 1):
                        raise ValueError('unexpected modeled rounding error')
                ids.append(row['id'])
                details[row['epoch']].append(row)
        except (ValueError, KeyError) as exc:
            errors.append(f'line {number}: {exc}')
    if versions != ['52']:
        errors.append('requires exactly one V52 session')
    if ids != list(range(1, len(ids) + 1)) or len(ids) > 256:
        errors.append('missing, duplicate or out-of-order detail IDs')
    if not summaries:
        errors.append('no coverage summaries')
    epochs = []
    for epoch in sorted(summaries.keys() | details.keys()):
        summary = summaries.get(epoch)
        rows = details[epoch]
        if summary:
            if any(r['name'] != summary['name'] or r['flip_before'] < summary['first_flip'] for r in rows):
                errors.append(f'epoch {epoch}: inconsistent detail identity')
            active = 'observed' if mode == 'observe' else 'adjusted'
            if summary['reason'] == 'boundary' and (any(r['flip_before'] >= summary['flip'] for r in rows) or len(rows) + summary['detail_omitted'] != summary[active]):
                errors.append(f'epoch {epoch}: closed summary/detail mismatch')
        groups = defaultdict(list)
        for row in rows:
            groups[(row['node'], row['original'])].append(row['flip_before'])
        nodes = []
        for (node, duration), flips in sorted(groups.items()):
            if flips != sorted(flips):
                errors.append(f'epoch {epoch}: out-of-order activation flips')
            nodes.append(dict(node=node, original=duration, count=len(flips),
                              activation_intervals_flips=[b-a for a,b in zip(flips, flips[1:])]))
        epochs.append(dict(epoch=epoch, summary=summary, detail_count=len(rows), nodes=nodes,
                           modeled_excess_ticks=sum(r.get('trial_span', 0)-r.get('reference_span', 0) for r in rows) if mode == 'adjust' else None,
                           complete_segment=bool(summary and summary['reason']=='boundary' and summary['detail_omitted']==0)))
    return dict(mode=mode, errors=errors, epochs=epochs)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('off', type=Path)
    parser.add_argument('on', type=Path)
    args = parser.parse_args()
    reports = [analyze(path.read_text(encoding='utf-8-sig', errors='replace').splitlines(), mode)
               for path, mode in ((args.off, 'observe'), (args.on, 'adjust'))]
    print(json.dumps({'warning': 'Activation intervals are flip counts, not wait duration or causal ownership. Modeled excess is not measured drift. Epoch IDs are run-local.', 'runs': reports}, indent=2))
    return int(any(r['errors'] for r in reports))

if __name__ == '__main__':
    raise SystemExit(main())
