#!/usr/bin/env python3
"""Offline native wait-state audit and render-independent cadence model.

Model only a positive-duration timer followed by the terminal marker, not
the entire actor or the engine. A logical pulse is NOT a native call.
"""
import argparse
import hashlib
import itertools
import json
import re
from pathlib import Path

from inspect_catch_venom_links import SHA256, parse, wait_chain

MASK = 0xffffffff


def distance(a, b):
    return (b-a) & MASK


def read_samples(lines):
    by_node = {}
    report_id = 0
    versions = []
    for line in lines:
        if line.startswith("FPS-TIMING:") and "trace_version=" in line:
            versions.append(int(re.search(r"trace_version=(\d+)", line)[1]))
        if line.startswith("FPS-TRIGGER-WAIT: diagnostic cap"):
            raise ValueError("truncated wait trace")
        if not line.startswith("FPS-TRIGGER-WAIT: id="):
            continue
        row = {k: int(v) for k,v in re.findall(r"\b(\w+)=(-?\d+)\b",line)}
        required = ("id","node","tick","stamp","duration","delta","init","seen",
                    "cursor","wait","frame_wait","active","latched","pulses",
                    "event","timer_b0","timer_b4")
        if any(k not in row for k in required) or row["id"] != report_id+1:
            raise ValueError("incomplete or nonconsecutive reports")
        report_id += 1
        by_node.setdefault(row["node"], []).append(row)
    if versions != [48] or not report_id:
        raise ValueError("requires one complete V48 trace session")
    return by_node


def audit(by_node, points):
    """Verify observable positive-wait, zero-active and inactive stages.

    All sample times refer to BEFORE native class update, not dispatch
    timestamps. Do not invent unobserved intermediate samples.
    """
    if not points or len({p["node"] for p in points}) != len(points):
        raise ValueError("empty or repeated chain")
    result = []
    for p in points:
        rows = by_node.get(p["node"], [])
        if len(rows) < 3:
            raise ValueError("missing stages for node "+str(p["node"]))
        a, z = rows[0], rows[-1]
        duration = p["ticks"]
        if (a["init"],a["seen"],a["wait"],a["active"],a["delta"]) != (1,1,duration,1,2):
            raise ValueError("unexpected initialized state")
        if (z["wait"],z["active"]) != (0,0):
            raise ValueError("missing inactive state")
        if any(r["duration"] != duration or r["stamp"] != r["tick"]
               or not 0 <= r["delta"] <= 6 or not 0 <= r["wait"] <= duration
               or r["cursor"] != p["offset"]+4
               or any(r[k] for k in ("frame_wait","event","latched","pulses","timer_b0","timer_b4"))
               for r in rows):
            raise ValueError("unsupported state for simple terminal wait")
        if any(r["init"] or not r["active"] for r in rows[1:-1]) or z["init"]:
            raise ValueError("reinitialization or ambiguous lifetime")
        zero = rows[-2]
        if zero["wait"] != 0 or zero["active"] != 1 or z["seen"] != zero["seen"]+1:
            raise ValueError("zero-active to inactive must be adjacent")
        for r,s in zip(rows,rows[1:]):
            dt = distance(r["tick"],s["tick"])
            n = s["seen"]-r["seen"]
            if n < 1 or dt > 6*n or (n == 1 and s["delta"] != dt):
                raise ValueError("discontinuous clock/update sequence")
            # Sample is BEFORE native update. With non-capped continuous
            # ticks, sum of deltas of elapsed updates is dt+old-new.
            elapsed = dt+r["delta"]-s["delta"]
            if elapsed < 0 or s["wait"] != max(0,r["wait"]-elapsed):
                raise ValueError("countdown not explained by observed deltas")
        zero_span = distance(a["tick"],zero["tick"])
        span = distance(a["tick"],z["tick"])
        result.append({"node":p["node"],"duration":duration,"first":a["tick"],
                       "zero_active":zero["tick"],"inactive":z["tick"],
                       "zero_span":zero_span,"span":span,
                       "completion_step":distance(zero["tick"],z["tick"])})
    gaps = [distance(a["inactive"],b["first"]) for a,b in zip(result,result[1:])]
    if any(g < 1 or g > 6 for g in gaps):
        raise ValueError("nonadjacent or overlapping activation")
    total = sum(r["span"] for r in result)+sum(gaps)
    if total != distance(result[0]["first"],result[-1]["inactive"]):
        raise ValueError("inconsistent chain endpoints")
    return {"nodes":result,"nominal":sum(r["duration"] for r in result),
            "counter_observation_ticks":sum(r["zero_span"] for r in result),
            "completion_ticks":sum(r["completion_step"] for r in result),
            "activation_gap_ticks":sum(gaps),"first_to_last_inactive":total}


def logical_events(waits, quantum):
    """Native stage model at a chosen fixed logical cadence.

    Initial delta2 is a native special case, even at another cadence.
    A positive wait is decremented; on the NEXT update at zero the
    active flag is cleared; on the following one the completion pulse
    may be sent. A successor starts on a subsequent update. This
    models the ordinary observed single-successor path only.
    """
    if quantum not in (1,2,3,4,5,6):
        raise ValueError("invalid logical tick quantum")
    if not waits or any(not 1 <= d <= 65535 for d in waits):
        raise ValueError("invalid wait durations")
    time = 0
    events = []
    for i, duration in enumerate(waits):
        # Count positive-wait updates including initialization.
        updates = 1+(max(0,duration-2)+quantum-1)//quantum
        zero = time+updates*quantum
        pulse = zero+quantum
        events.append({"index":i,"start":time,"zero_active":zero,
                       "pulse":pulse})
        time = pulse+quantum
    return events


def render_delivery(events, frame_pattern):
    """Map logical deadlines onto render observations, preserving order.

    This is intentionally not a call scheduler for the real game:
    delivering several native actions at one frame can change physics,
    event ordering relative to actors, and allocator lifetimes.
    """
    if not frame_pattern or any(not 1 <= x <= 6 for x in frame_pattern):
        raise ValueError("unsupported render interval")
    wall = 0
    frames = itertools.cycle(frame_pattern)
    out = []
    for event in events:
        deadline = event["pulse"]
        while wall < deadline:
            wall += next(frames)
        out.append({**event,"render_observed":wall,"lateness":wall-deadline})
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trg", type=Path)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    data = args.trg.read_bytes()
    if hashlib.sha256(data).hexdigest() != SHA256:
        parser.exit(2,"unexpected TRG hash\n")
    try:
        points = wait_chain(data,parse(data))["candidate_waits"]
        with args.log.open(encoding="utf-8-sig",errors="replace") as stream:
            observed = audit(read_samples(stream),points)
        waits = [p["ticks"] for p in points]
        native = {str(60//q):logical_events(waits,q)[-1]["pulse"] for q in (1,2,3)}
        # Reference 3 is an experimental comparison, NOT proof of intended FPS.
        reference = logical_events(waits,3)
        delivery = {name:render_delivery(reference,pattern)[-1]
                    for name,pattern in (("20",[3]),("30",[2]),("60",[1]),
                                         ("jitter",[2,1,3,2,2]))}
        print(json.dumps({"observed":observed,"native_constant_step_model":native,
                          "fixed_reference_quantum_ticks":3,
                          "reference_final_delivery":delivery,
                          "note":"Offline model only; 20Hz reference is empirical, not proven design intent."},indent=2))
    except (OSError,ValueError) as e:
        parser.exit(2,f"{e}\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
