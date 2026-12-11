import importlib.util
from pathlib import Path

TOOL = Path(__file__).resolve().parents[2] / "ChatGPT/tools/compare_catch_venom_sync.py"
spec = importlib.util.spec_from_file_location("sync_compare", TOOL)
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)


def session(rate=30, anchor=9193):
    offsets = [-679, -278, 0, -395, -134, -33, 85] if rate == 30 else [
        -690, -288, 0, -285, -12, 90, 210]
    lines = ["FPS-TIMING: read-only; trace_version=45;",
             f"FPS: DirectDraw Flip limiter target={rate} FPS"]
    for i, ((_, (kind, fields)), offset) in enumerate(zip(mod.MILESTONES.items(), offsets)):
        fields = {"op": "0,0", "event": "0,0", **fields}
        if kind == "VENOM" and fields["cursor"] == "7626,7632" and rate == 30:
            fields["event"] = "1,0"
        tick = (anchor + offset) & mod.MASK
        lines.append(f"FPS-{kind}-SCRIPT: id={i+1} after_ok=1 tick={tick},{tick} "
                     + " ".join(f"{k}={v}" for k, v in fields.items()))
    return lines


def test_observed_relative_timing_and_wrap():
    a, b = mod.analyze(session()), mod.analyze(session(20, anchor=100))
    assert a["valid"] and b["valid"]
    assert a["player_wait_ticks"] == 401 and b["player_wait_ticks"] == 402
    assert a["signal_minus_player_wait_end_ticks"] == -117
    assert b["signal_minus_player_wait_end_ticks"] == 3
    assert a["node191_signal_already_present_at_dispatch"]
    assert not b["node191_signal_already_present_at_dispatch"]
    assert a["relative_ticks"]["venom_next_motion"] == -33
    assert b["relative_ticks"]["venom_next_motion"] == 90


def test_ambiguous_or_invalid_not_silently_matched():
    lines = session()
    for bad in (lines[:-1], lines+[lines[-1]], lines+[lines[0]],
                lines+[lines[1].replace("30", "20")],
                [line.replace("after_ok=1", "after_ok=0") for line in lines]):
        assert not mod.analyze(bad)["valid"]
