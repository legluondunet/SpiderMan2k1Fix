#!/usr/bin/env python3
"""Summarize opt-in SpiderMan2k1Fix timing logs; no game or network access.

Each input file is one independent session. Compare 30 FPS with a
known-good 20 FPS baseline only if both are available. Never infer
completion from a missing line or a numeric route match.
"""
import argparse
import json
import re
from collections import Counter
from pathlib import Path
from statistics import median

FIELD = re.compile(r"\b([A-Za-z][A-Za-z0-9_]*)=([^\s;]+)")
KINDS = ("FPS-PLAYER-SCRIPT", "FPS-PLAYER-ROUTE", "FPS-PLAYER-DISTANCE",
         "FPS-VENOM-SCRIPT", "FPS-VENOM-GATE", "FPS-VENOM-PLAYER",
         "FPS-TIMING", "FPS-MARK")
PREFIX = re.compile(r"\b(" + "|".join(KINDS) + r"):\s*(.*)")
TRACE = re.compile(r"\btrace_version=(\d+)\b")
LIMITER = re.compile(r"FPS: DirectDraw Flip limiter target=(\d+) FPS")


def fields(line):
    return dict(FIELD.findall(line))


def number(record, key):
    value = record.get(key)
    if value is None or not re.fullmatch(r"-?\d+", value):
        raise ValueError("invalid or missing " + key)
    return int(value)


def pair(record, key):
    values = record.get(key, "").split(",")
    if len(values) != 2 or any(not re.fullmatch(r"\d+", v) for v in values):
        raise ValueError("invalid or missing pair " + key)
    return tuple(map(int, values))


def analyze(lines):
    versions, limits, installs = [], [], {}
    timing, markers = [], []
    groups = {"PLAYER": {}, "VENOM": {}}
    warnings = Counter()
    for line in lines:
        if "FPS-TIMING: read-only" in line:
            match = TRACE.search(line)
            if match:
                versions.append(int(match[1]))
        match = LIMITER.search(line)
        if match:
            limits.append(int(match[1]))
        match = PREFIX.search(line)
        if not match:
            continue
        kind, payload = match.groups()
        data = fields(payload)
        if kind == "FPS-TIMING":
            if (data.get("name") != "l5a1_t" or data.get("window") != "sample"
                    or data.get("context") != "0x12" or data.get("resource") != "1"
                    or data.get("gate1") != "0" or data.get("gate2") != "0"):
                continue
            try:
                frames, ms = number(data, "dflip"), number(data, "ms")
                dt = data["dticks"].split(",")
                if frames <= 0 or ms <= 0 or len(dt) != 3:
                    raise ValueError("bad window")
                timing.append({"flip": number(data, "flip"), "frames": frames,
                               "ms": ms, "fps": round(frames * 1000 / ms, 3),
                               "third_ticks_per_second": round(int(dt[2]) * 1000 / ms, 3)})
            except (ValueError, KeyError):
                warnings["malformed timing window"] += 1
            continue
        if kind == "FPS-MARK":
            try:
                key = data["key"]
                if key in ("F7", "F8") and data.get("name") == "l5a1_t":
                    markers.append({"key": key, "flip": number(data, "flip"),
                                    "event": data.get("event")})
            except (ValueError, KeyError):
                warnings["malformed milestone"] += 1
            continue
        actor = "PLAYER" if kind.startswith("FPS-PLAYER-") else "VENOM"
        if "observer installed" in payload:
            installs[actor] = "installed"
            continue
        if "signature/install refused" in payload:
            installs[actor] = "refused"
            continue
        try:
            seq, flip = number(data, "id"), number(data, "flip_before")
            if seq < 1 or seq > 256 or flip < 0:
                raise ValueError("bad report identity")
        except ValueError:
            warnings["unrecognized " + kind] += 1
            continue
        group = groups[actor].setdefault(seq, {})
        if kind in group:
            warnings["duplicate " + kind] += 1
            group["duplicate"] = True
        else:
            group[kind] = data
    # Repeated startup means IDs may belong to separate process runs.
    if len(versions) != 1:
        warnings["expected exactly one trace startup; report joins disabled"] += 1
    summary = {"trace_versions": versions, "limiter_targets": sorted(set(limits)),
               "timing_windows": timing,
               "median_measured_fps": round(median(w["fps"] for w in timing), 3) if timing else None,
               "markers": markers, "observer_install": installs,
               "actors": {}, "warnings": {}, "cause_proven": False}
    for actor, reports in groups.items():
        stats = {"reports": len(reports), "paired_valid": 0, "sample_refused": 0,
                 "after_refused": 0, "head_transitions": [], "event_consumed": [],
                 "gate_reports": 0, "positive_excess_reports": [],
                 "distance_reports": 0, "inside_reports": [], "retreat_candidates": [],
                 "last_report_id": max(reports, default=0), "report_cap_reached": 256 in reports}
        summary["actors"][actor] = stats
        if len(versions) != 1:
            continue
        prefix = "FPS-" + actor
        for seq, group in sorted(reports.items()):
            if group.get("duplicate"):
                continue
            main = group.get(prefix + "-SCRIPT")
            if not main:
                warnings["orphan report " + actor] += 1
                continue
            try:
                flip = number(main, "flip_before")
                if any(number(record, "flip_before") != flip for record in group.values()):
                    warnings["flip mismatch " + actor] += 1
                    continue
                if "after_ok" not in main:
                    stats["sample_refused"] += 1
                    continue
                if number(main, "after_ok") != 1:
                    stats["after_refused"] += 1
                    continue
                before_op, after_op = pair(main, "op")
                before_event, after_event = pair(main, "event")
                # Player's head opcode is only validated if both queue
                # flags say so, or that side is explicitly empty (0).
                if actor == "PLAYER":
                    q0, q1 = pair(main, "queue_valid")
                    heads_known = (q0 == 1 or before_op == 0) and (q1 == 1 or after_op == 0)
                else:
                    heads_known = True
                stats["paired_valid"] += 1
                if heads_known and before_op != after_op:
                    stats["head_transitions"].append({"id": seq, "flip": flip,
                                                     "before": before_op, "after": after_op})
                if before_event == 1 and after_event == 0:
                    stats["event_consumed"].append({"id": seq, "flip": flip, "head": before_op})
                gate = group.get(prefix + ("-ROUTE" if actor == "PLAYER" else "-GATE"))
                if gate and number(gate, "gate_valid" if actor == "PLAYER" else "valid") == 1:
                    stats["gate_reports"] += 1
                    excess = number(gate, "excess" if actor == "PLAYER" else "overshoot")
                    if excess > 0 and number(gate, "ready") == 1:
                        stats["positive_excess_reports"].append({"id": seq, "flip": flip, "ticks": excess})
                dist = group.get(prefix + "-DISTANCE")
                if dist:
                    sq = number(dist, "sq")
                    inside, retreat = number(dist, "inside"), number(dist, "retreat")
                    minimum, count = number(dist, "min_sq"), number(dist, "samples")
                    if (not 0 <= minimum <= sq <= 0x7fffffff or inside != int(sq < 4096)
                            or retreat not in (0, 1) or count < 1):
                        raise ValueError("inconsistent distance")
                    item = {"id": seq, "flip": flip, "op": number(dist, "op"),
                            "squared": sq, "min_squared": minimum, "samples": count}
                    stats["distance_reports"] += 1
                    if inside:
                        stats["inside_reports"].append(item)
                    if retreat:
                        stats["retreat_candidates"].append(item)
            except ValueError:
                warnings["malformed paired report " + actor] += 1
    summary["warnings"] = dict(warnings)
    summary["interpretation"] = [
        "Measured FPS is the median of eligible Catch Venom Flip windows, not the configured cap.",
        "Positive excess is a first-gate prediction on emitted reports, not a total lost-tick count.",
        "A retreat candidate is not proof of missing a target, a collision, or the cause of the bug.",
        "Report IDs are actor-local; use flip/tick and milestones to compare across actors or runs.",
        "No observed report is not evidence that an event did not occur.",
    ]
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="+", type=Path)
    args = parser.parse_args()
    results = []
    for path in args.logs:
        try:
            with path.open(encoding="utf-8-sig", errors="replace") as stream:
                result = analyze(stream)
        except OSError as error:
            parser.exit(2, f"{path.name}: {error}\n")
        result["file"] = path.name
        results.append(result)
    print(json.dumps(results, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
