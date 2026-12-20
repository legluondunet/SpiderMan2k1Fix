"""Synthetic tests for the V52 offline coverage reader (no game required)."""
import importlib.util
from pathlib import Path

path = Path(__file__).resolve().parents[1] / 'tools' / 'compare_script_wait_coverage.py'
spec = importlib.util.spec_from_file_location('compare_script_wait_coverage', path)
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)

HEADER = 'FPS-TIMING: trace_version=52'
LIMIT = 'FPS: DirectDraw Flip limiter target=30 FPS'
SUMMARY = ('FPS-SCRIPT-COVERAGE: epoch=1 name=venom first_flip=10 flip=100 '
           'reason=boundary initial=3 environment_refused=1 state_refused=0 '
           'table_refused=0 layout_refused=0 recheck_refused=0 adjusted=0 '
           'short_adjusted=0 detail_omitted=0 observed=2 short_observed=0 mode=observe')
ROWS = [f'FPS-SCRIPT-OBSERVE: id={i} flip_before={t} node=2 original=5 epoch=1 name=venom'
        for i,t in [(1,12),(2,25)]]

def test_observation_intervals():
    r = mod.analyze([LIMIT, HEADER, *ROWS, SUMMARY], 'observe')
    assert not r['errors']
    assert r['epochs'][0]['nodes'][0]['activation_intervals_flips'] == [13]
    assert r['epochs'][0]['complete_segment']

def test_missing_detail():
    assert mod.analyze([LIMIT, HEADER, ROWS[0], SUMMARY], 'observe')['errors']

def test_multiple_sessions():
    assert mod.analyze([LIMIT, HEADER, HEADER, *ROWS, SUMMARY], 'observe')['errors']

def test_counter_mismatch():
    assert mod.analyze([LIMIT, HEADER, *ROWS, SUMMARY.replace('initial=3','initial=4')], 'observe')['errors']

def test_adjustment_mode():
    rows = [s.replace('FPS-SCRIPT-OBSERVE','FPS-SCRIPT-CADENCE').replace(
        'original=5','original=5 adjusted=8 native_span=10 reference_span=12 trial_span=12')
        for s in ROWS]
    s = SUMMARY.replace('adjusted=0 short_adjusted=0','adjusted=2 short_adjusted=0').replace(
        'observed=2','observed=0').replace('mode=observe','mode=adjust')
    r = mod.analyze([LIMIT, HEADER, *rows, s], 'adjust')
    assert not r['errors']
    assert r['epochs'][0]['modeled_excess_ticks'] == 0

def test_exhaustive_native_model():
    counts = {0: 0, 1: 0}
    refused = []
    for duration in range(1, 65536):
        try:
            p = mod.wait_plan(duration)
        except ValueError:
            refused.append(duration)
            continue
        counts[p['trial_span'] - p['reference_span']] += 1
        assert p['native_span'] <= p['reference_span']
    assert counts == {0: 32766, 1: 32765}
    assert refused == [65532, 65533, 65534, 65535]

def test_invalid_modeled_values():
    rows = [s.replace('FPS-SCRIPT-OBSERVE','FPS-SCRIPT-CADENCE').replace(
        'original=5','original=5 adjusted=8 native_span=10 reference_span=100 trial_span=100')
        for s in ROWS]
    assert any('native wait model' in e for e in mod.analyze([LIMIT, HEADER, *rows], 'adjust')['errors'])

def test_limiter_validation():
    assert not mod.analyze([LIMIT.replace('30','20'), HEADER, *ROWS, SUMMARY], 'observe')['errors']
    assert mod.analyze([HEADER, *ROWS, SUMMARY], 'observe')['errors']
    assert mod.analyze([LIMIT, LIMIT.replace('30','20'), HEADER, *ROWS, SUMMARY], 'observe')['errors']
    assert any('limiter target' in e for e in mod.analyze([LIMIT.replace('30','20'), HEADER], 'adjust')['errors'])

def test_observation_model_totals():
    r = mod.analyze([LIMIT, HEADER, *ROWS, SUMMARY], 'observe')
    assert not r['errors']
    assert r['epochs'][0]['hypothetical_native_deficit_ticks'] == 4
    assert r['epochs'][0]['hypothetical_rounding_excess_ticks'] == 0
    assert r['epochs'][0]['modeled_excess_ticks'] is None


def test_new_cap_modes():
    for cap in (0, 21, 60, 120, 144, 240):
        model = mod.wait_plan(5, cap)
        fields = ' '.join(f'{k}={v}' for k,v in model.items())
        rows = [r.replace('FPS-SCRIPT-OBSERVE','FPS-SCRIPT-CADENCE') + f' cap={cap} {fields}' for r in ROWS]
        summary = SUMMARY.replace('adjusted=0 short_adjusted=0','adjusted=2 short_adjusted=0').replace(
            'observed=2','observed=0').replace('mode=observe','mode=adjust')
        limit = LIMIT.replace('30', str(cap))
        report = mod.analyze([limit, HEADER, *rows, summary], 'adjust')
        assert not report['errors'], report['errors']
        assert mod.analyze([LIMIT.replace('30','59'), HEADER, *rows, summary], 'adjust')['errors']
