#!/usr/bin/env python3
"""Compare the scripted pursuit's relative player/Venom timing, V41-V52.

Observe consumption of signals, not their production; no claim that
a matching cursor means identical physical state or camera shot.
"""
import argparse
import json
import re
from pathlib import Path

FIELDS = re.compile(r"\b(\w+)=([^ ;]+)")
MASK = 0xffffffff
MILESTONES = {
    "player_wait_begin": ("PLAYER", {"cursor": "3996,4004"}),
    "player_wait_end": ("PLAYER", {"cursor": "4004,4016"}),
    "player_run_begin": ("PLAYER", {"cursor": "4022,4030"}),
    "venom_signal_consumed": ("VENOM", {"node": "4", "cursor": "2158,2158",
                                        "op": "15,0", "event": "1,0", "enabled": "0,1"}),
    "venom_next_dispatch": ("VENOM", {"node": "191", "cursor": "7626,7632"}),
    "venom_next_motion": ("VENOM", {"node": "191", "cursor": "7632,7638"}),
    "venom_later_motion": ("VENOM", {"node": "191", "cursor": "7638,7644"}),
}
def relative(tick, anchor):
    n = (tick - anchor) & MASK
    return n if n < 0x80000000 else n - 0x100000000


def analyze(lines):
    versions, limits, errors = [], [], []
    found = {name: [] for name in MILESTONES}
    for number, line in enumerate(lines, 1):
        m = re.search(r"FPS-TIMING:.*trace_version=(\d+)", line)
        if m:
            versions.append(int(m[1]))
        m = re.search(r"FPS: DirectDraw Flip limiter target=(\d+) FPS", line)
        if m:
            limits.append(int(m[1]))
        kind = next((k for k in ("PLAYER", "VENOM")
                     if line.startswith(f"FPS-{k}-SCRIPT: id=")), None)
        if not kind:
            continue
        row = dict(FIELDS.findall(line))
        for name, (expected, fields) in MILESTONES.items():
            if kind != expected or any(row.get(k) != v for k, v in fields.items()):
                continue
            try:
                ticks = tuple(map(int, row["tick"].split(",")))
                if (len(ticks) != 2 or ticks[0] != ticks[1]
                    or not 0 <= ticks[0] <= MASK or row["after_ok"] != "1"):
                    raise ValueError("invalid paired sample")
                found[name].append({"line": number, "tick": ticks[0],
                                    "op": row["op"], "event": row["event"]})
            except (KeyError, ValueError):
                errors.append(f"{name}: invalid sample on line {number}")
    if len(versions) != 1 or versions[0] not in range(41, 53):
        errors.append("requires one supported trace session")
    if len(set(limits)) != 1 or limits[0] not in (20, 30):
        errors.append("requires unambiguous 20 or 30 FPS configuration")
    for name, samples in found.items():
        if len(samples) != 1:
            errors.append(f"{name}: expected one observation, found {len(samples)}")
    out = {"version": versions, "limiter_targets": sorted(set(limits)),
           "valid": not errors, "errors": errors, "observations": found}
    if errors:
        return out
    events = {k: v[0] for k, v in found.items()}
    anchor = events["player_run_begin"]["tick"]
    offsets = {k: relative(v["tick"], anchor) for k, v in events.items()}
    begin, end = offsets["player_wait_begin"], offsets["player_wait_end"]
    signal, dispatch, motion, later = (offsets[k] for k in (
        "venom_signal_consumed", "venom_next_dispatch", "venom_next_motion",
        "venom_later_motion"))
    if not begin < end < 0 or not signal < dispatch < motion < later:
        out["valid"] = False
        errors.append("unexpected event order")
        return out
    out.update({"relative_ticks": offsets,
                "player_wait_ticks": end - begin,
                "signal_minus_player_wait_end_ticks": signal - end,
                "venom_signal_to_dispatch_ticks": dispatch - signal,
                "dispatch_to_motion_ticks": motion - dispatch,
                "node191_signal_already_present_at_dispatch":
                    events["venom_next_dispatch"]["event"] == "1,0"})
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="+", type=Path)
    args = parser.parse_args()
    reports = []
    for path in args.logs:
        with path.open(encoding="utf-8-sig", errors="replace") as stream:
            report = analyze(stream)
        report["file"] = path.name
        reports.append(report)
    print(json.dumps({"sessions": reports,
                      "note": "Signal consumption is not producer identity; configured limiter is not measured rate."},
                     indent=2))
    return 0 if all(r["valid"] for r in reports) else 1


if __name__ == "__main__":
    raise SystemExit(main())
