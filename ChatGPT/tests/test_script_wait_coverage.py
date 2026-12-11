"""Synthetic tests for the V52 offline coverage reader (no game required)."""
import importlib.util
from pathlib import Path

path = Path(__file__).resolve().parents[1] / 'tools' / 'compare_script_wait_coverage.py'
spec = importlib.util.spec_from_file_location('compare_script_wait_coverage', path)
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)

HEADER = 'FPS-TIMING: trace_version=52'
SUMMARY = ('FPS-SCRIPT-COVERAGE: epoch=1 name=venom first_flip=10 flip=100 '
           'reason=boundary initial=3 environment_refused=1 state_refused=0 '
           'table_refused=0 layout_refused=0 recheck_refused=0 adjusted=0 '
           'short_adjusted=0 detail_omitted=0 observed=2 short_observed=0 mode=observe')
ROWS = [f'FPS-SCRIPT-OBSERVE: id={i} flip_before={t} node=2 original=5 epoch=1 name=venom'
        for i,t in [(1,12),(2,25)]]

def test_observation_intervals():
    r = mod.analyze([HEADER, *ROWS, SUMMARY], 'observe')
    assert not r['errors']
    assert r['epochs'][0]['nodes'][0]['activation_intervals_flips'] == [13]
    assert r['epochs'][0]['complete_segment']

def test_missing_detail():
    assert mod.analyze([HEADER, ROWS[0], SUMMARY], 'observe')['errors']

def test_multiple_sessions():
    assert mod.analyze([HEADER, HEADER, *ROWS, SUMMARY], 'observe')['errors']

def test_counter_mismatch():
    assert mod.analyze([HEADER, *ROWS, SUMMARY.replace('initial=3','initial=4')], 'observe')['errors']

def test_adjustment_mode():
    rows = [s.replace('FPS-SCRIPT-OBSERVE','FPS-SCRIPT-CADENCE').replace(
        'original=5','original=5 adjusted=8 native_span=10 reference_span=12 trial_span=12')
        for s in ROWS]
    s = SUMMARY.replace('adjusted=0 short_adjusted=0','adjusted=2 short_adjusted=0').replace(
        'observed=2','observed=0').replace('mode=observe','mode=adjust')
    r = mod.analyze([HEADER, *rows, s], 'adjust')
    assert not r['errors']
    assert r['epochs'][0]['modeled_excess_ticks'] == 0
