"""Static correlation must never claim causal ownership."""
import importlib.util
from pathlib import Path

path = Path(__file__).resolve().parents[1] / 'tools' / 'correlate_script_wait_graph.py'
spec = importlib.util.spec_from_file_location('correlate_script_wait_graph', path)
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)


def fixture(flips=(12, 25), complete=True, duration=4):
    graph = dict(sha256='example', unknown_layout=[0], malformed=[],
                 linear_candidates=[dict(nodes=[2, 3], durations=[5, 4])])
    epoch = dict(epoch=1, summary=dict(name='venom'), complete_segment=complete,
                 nodes=[dict(node=2, original=5, count=1, activation_flips=[flips[0]]),
                        dict(node=3, original=duration, count=1, activation_flips=[flips[1]])])
    coverage = dict(runs=[dict(errors=[], mode='observe', epochs=[epoch])])
    return graph, coverage


def test_ordered_temporal_candidate_only():
    graph, coverage = fixture()
    report = mod.correlate(graph, coverage, 'venom')
    assert report['runtime_carry_authorized'] is False
    assert report['unknown_layout_count'] == 1
    assert report['results'][0]['paths'][0]['intervals_flips'] == [13]


def test_simultaneous_and_reverse_order():
    for flips in [(12, 12), (25, 12)]:
        graph, coverage = fixture(flips)
        assert mod.correlate(graph, coverage, 'venom')['results'][0]['paths'][0]['status'] == 'not_strictly_ordered'


def test_duration_and_missing_activation():
    graph, coverage = fixture(duration=8)
    assert mod.correlate(graph, coverage, 'venom')['results'][0]['paths'][0]['status'] == 'duration_mismatch'
    coverage['runs'][0]['epochs'][0]['nodes'].pop()
    assert mod.correlate(graph, coverage, 'venom')['results'][0]['paths'][0]['status'] == 'missing_activation'


def test_ambiguous_activation():
    graph, coverage = fixture()
    row = coverage['runs'][0]['epochs'][0]['nodes'][0]
    row.update(count=2, activation_flips=[12, 15])
    assert mod.correlate(graph, coverage, 'venom')['results'][0]['paths'][0]['status'] == 'ambiguous_activation'


def test_incomplete_invalid_and_other_level():
    graph, coverage = fixture(complete=False)
    assert mod.correlate(graph, coverage, 'venom')['results'][0]['status'] == 'incomplete_segment'
    assert mod.correlate(graph, coverage, 'other')['results'] == []
    coverage['runs'][0]['errors'] = ['invalid']
    assert mod.correlate(graph, coverage, 'venom')['results'][0]['status'] == 'invalid_trace'
