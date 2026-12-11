"""Synthetic fixtures: no retail executable or game required."""
import importlib.util
from pathlib import Path

TOOL = Path(__file__).resolve().parents[2] / "ChatGPT/tools/analyze_catch_venom_trace.py"
spec = importlib.util.spec_from_file_location("catch_venom_analyzer", TOOL)
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)

START = "FPS-TIMING: read-only level/timer sampling armed; trace_version=41;"
MAIN = "FPS-PLAYER-SCRIPT: id=1 flip_before=120 after_ok=1 op=2,2 queue_valid=1,1 event=0,0"
ROUTE = "FPS-PLAYER-ROUTE: id=1 flip_before=120 gate_valid=1 excess=1 ready=1"
DIST = "FPS-PLAYER-DISTANCE: id=1 flip_before=120 op=2 sq=5200 min_sq=5000 samples=12 inside=0 retreat=1"


def test_measured_fps_and_retreat_are_observations():
    data = mod.analyze([START, "FPS: DirectDraw Flip limiter target=30 FPS (0=disabled)",
        "FPS-TIMING: flip=120 name=l5a1_t resource=1 context=0x12 gate1=0 gate2=0 window=sample dflip=120 ms=4000 dticks=240,0,240",
        "FPS-TIMING: flip=240 name=l5a1_t resource=1 context=0x1A gate1=0 gate2=0 window=sample dflip=120 ms=9000 dticks=0,0,0",
        MAIN, ROUTE, DIST])
    assert data["median_measured_fps"] == 30
    assert len(data["timing_windows"]) == 1
    player = data["actors"]["PLAYER"]
    assert player["paired_valid"] == 1
    assert player["positive_excess_reports"][0]["ticks"] == 1
    assert player["retreat_candidates"][0]["min_squared"] == 5000
    assert not data["cause_proven"]


def test_repeated_sessions_duplicate_and_mismatched_flip_are_not_joined():
    repeated = mod.analyze([START, MAIN, START, DIST])
    assert not repeated["actors"]["PLAYER"]["paired_valid"]
    assert repeated["warnings"]
    duplicate = mod.analyze([START, MAIN, MAIN, DIST])
    assert not duplicate["actors"]["PLAYER"]["retreat_candidates"]
    mismatch = mod.analyze([START, MAIN, DIST.replace("120", "121", 1)])
    assert not mismatch["actors"]["PLAYER"]["paired_valid"]


def test_invalid_after_and_older_log():
    data = mod.analyze([START, MAIN.replace("after_ok=1", "after_ok=0"), DIST])
    assert data["actors"]["PLAYER"]["after_refused"] == 1
    assert not data["actors"]["PLAYER"]["distance_reports"]
    old = mod.analyze([START.replace("41", "29")])
    assert old["median_measured_fps"] is None
    assert not old["actors"]["PLAYER"]["reports"]


def test_actor_ids_independent_and_event_bit_transition():
    data = mod.analyze([START, MAIN,
        "FPS-VENOM-SCRIPT: id=1 flip_before=120 after_ok=1 op=15,0 event=1,0",
        "FPS-VENOM-GATE: id=1 flip_before=120 valid=0"])
    assert data["actors"]["VENOM"]["event_consumed"][0]["head"] == 15
    assert not data["actors"]["PLAYER"]["event_consumed"]


def test_orphan_and_inconsistent_distance():
    orphan = mod.analyze([START, DIST])
    assert orphan["warnings"]["orphan report PLAYER"] == 1
    bad = mod.analyze([START, MAIN, DIST.replace("inside=0", "inside=1")])
    assert bad["warnings"]["malformed paired report PLAYER"] == 1
    assert not bad["actors"]["PLAYER"]["retreat_candidates"]
