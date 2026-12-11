import importlib.util
from pathlib import Path

TOOL = Path(__file__).resolve().parents[2] / "ChatGPT/tools/compare_catch_venom_motion.py"
spec = importlib.util.spec_from_file_location("motion_compare", TOOL)
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)

START = "FPS-TIMING: read-only level/timer sampling armed; trace_version=42;"


def sample(seq, tick, cursor, mode=4, animation=21, end=1):
    return (f"FPS-PLAYER-MOTION: seq={seq} flip_before={seq} call={seq} tick={tick} delta=2 "
            f"cursor={cursor} after_ok=1 context=1,{end} head_valid=1,1 op=3,3 action=9 remain=28 "
            f"mode={mode:08X} flags=0101 contact=1,1 normal_y=65535,3401 "
            f"movement=0,-1,2 xyz=10,20,30 anim={animation},1,0")


def run(animation=21, rate=30, tick=100):
    return [START, f"FPS: DirectDraw Flip limiter target={rate} FPS",
            sample(1, tick, "4022,4030"),
            sample(2, tick+2, "4030,4030", animation=animation),
            sample(3, tick+4, "4058,4058", end=0)]


def test_alignment_and_partial_candidates():
    a, b = mod.analyze(run()), mod.analyze(run(227, 20, 200))
    assert a["aligned"] and b["aligned"]
    s = a["samples_by_tick"][0]
    assert s["normal_y"] == (-1, 3401) and s["candidate_B"] and s["candidate_C"]
    diff = mod.compare(a, b)
    assert diff["matched_samples"] == 3
    assert diff["first_observed_mode_or_animation_difference"]["tick"] == 2
    assert not diff["cause_proven"]


def test_incomplete_or_repeated_trace_refused():
    for lines in (run()[:-1], run()+[START], run()+[sample(4, 106, "4022,4030")],
                  run()+["FPS-PLAYER-MOTION: diagnostic sample cap reached"],
                  run()[:3]+[sample(5, 120, "4058,4058", end=0)]):
        a = mod.analyze(lines)
        assert not a["aligned"]
        assert not mod.compare(a, mod.analyze(run()))["comparable"]


def test_never_interpolates():
    b = run()
    b[3] = sample(2, 103, "4030,4030", animation=227)
    diff = mod.compare(mod.analyze(run()), mod.analyze(b))
    assert diff["matched_samples"] == 2
    assert diff["first_observed_mode_or_animation_difference"] is None
