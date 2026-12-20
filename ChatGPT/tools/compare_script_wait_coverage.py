#!/usr/bin/env python3
"""Compare terminal-wait diagnostics, not actual script completion times.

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

def wait_span(duration, step):
    return (3 + (max(0, duration - 2) + step - 1) // step) * step


def span_at_cap(duration, cap):
    # Phase-zero nominal span (uncapped is the zero-handoff lower bound).
    ticks = max(0, duration - 2)
    if cap == 0:
        return ticks
    updates = (ticks * cap + 59) // 60
    return (updates + 3) * 60 // cap


def wait_plan(duration, cap=30):
    if cap != 0 and not 21 <= cap <= 240:
        raise ValueError('unsupported adjusted cap')
    reference = wait_span(duration, 3)
    adjusted = reference + 2 - (180 // cap if cap else 0)
    trial = span_at_cap(adjusted, cap)
    if not 1 <= duration <= 65535 or not duration <= adjusted <= 65535 or not 0 <= trial - reference <= 3:
        raise ValueError('duration refused by native model')
    return dict(adjusted=adjusted, native_span=span_at_cap(duration, cap),
                reference_span=reference, trial_span=trial)


def analyze(lines, mode):
    errors = []
    versions = []
    limits = set()
    summaries = {}
    details = defaultdict(list)
    ids = []
    for number, line in enumerate(lines, 1):
        if 'FPS-TIMING:' in line and 'trace_version=' in line:
            versions.append(fields(line).get('trace_version'))
        limit = re.search(r"FPS: DirectDraw Flip limiter target=(\d+) FPS", line)
        if limit:
            limits.add(int(limit[1]))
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
                row['cap'] = int(f.get('cap', '30')) if mode == 'adjust' else 30
                plan = wait_plan(row['original'], row['cap'])
                if mode == 'adjust':
                    row.update({k: int(f[k]) for k in ('adjusted', 'native_span', 'reference_span', 'trial_span')})
                    if any(row[k] != v for k, v in plan.items()):
                        raise ValueError('detail disagrees with native wait model')
                ids.append(row['id'])
                details[row['epoch']].append(row)
        except (ValueError, KeyError) as exc:
            errors.append(f'line {number}: {exc}')
    if versions != ['52']:
        errors.append('requires exactly one V52 session')
    if ids != list(range(1, len(ids) + 1)) or len(ids) > 256:
        errors.append('missing, duplicate or out-of-order detail IDs')
    allowed = ({0} | set(range(21, 241))) if mode == 'adjust' else set(range(1, 21)) | {30}
    if len(limits) != 1 or not limits <= allowed:
        errors.append('requires unambiguous supported FPS limiter target')
    if mode == 'adjust' and any(r['cap'] not in limits for rows in details.values() for r in rows):
        errors.append('detail cap disagrees with limiter target')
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
                              activation_flips=flips,
                              activation_intervals_flips=[b-a for a,b in zip(flips, flips[1:])]))
        model = [wait_plan(r['original'], r['cap']) for r in rows]
        epochs.append(dict(epoch=epoch, summary=summary, detail_count=len(rows), nodes=nodes,
                           modeled_excess_ticks=sum(r.get('trial_span', 0)-r.get('reference_span', 0) for r in rows) if mode == 'adjust' else None,
                           hypothetical_native_deficit_ticks=sum(p['reference_span']-p['native_span'] for p in model),
                           hypothetical_rounding_excess_ticks=sum(p['trial_span']-p['reference_span'] for p in model),
                           complete_segment=bool(summary and summary['reason']=='boundary' and summary['detail_omitted']==0)))
    return dict(mode=mode, limiter_targets=sorted(limits), errors=errors, epochs=epochs)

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
