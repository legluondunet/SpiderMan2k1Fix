#!/usr/bin/env python3
"""Compare V42 through V52 motion traces offline at matched script-relative native ticks.

Samples precede the outer physics dispatch. Never infer a native branch
was taken merely because its observed scalar prerequisites are satisfied.
A 20 FPS log is a reference trajectory, not necessarily a successful run.
"""
import argparse
import json
import re
from pathlib import Path

FIELD = re.compile(r"\b([A-Za-z][A-Za-z0-9_]*)=([^\s;]+)")
MASK = 0xffffffff


def words(row, key, count, lo, hi):
    values = tuple(int(x) for x in row[key].split(","))
    if len(values) != count or any(not lo <= x <= hi for x in values):
        raise ValueError(key)
    return values


def scalar(row, key, lo=0, hi=MASK, base=10):
    value = int(row[key], base)
    if not lo <= value <= hi:
        raise ValueError(key)
    return value


def signed16(x):
    return x - 65536 if x >= 32768 else x


def parse_sample(line):
    r = dict(FIELD.findall(line))
    s = {k: scalar(r, k) for k in ("seq", "flip_before", "call", "tick", "delta")}
    s["cursor"] = words(r, "cursor", 2, 0, 13434)
    if not 4022 <= s["cursor"][0] <= 4058:
        raise ValueError("cursor outside observed interval")
    s["after_ok"] = scalar(r, "after_ok", 0, 1)
    s["mode"] = scalar(r, "mode", base=16)
    s["flags"] = scalar(r, "flags", 0, 65535, 16)
    s["contact"] = words(r, "contact", 2, 0, 1)
    s["normal_y"] = tuple(map(signed16, words(r, "normal_y", 2, 0, 65535)))
    s["xyz"] = words(r, "xyz", 3, -2147483648, 2147483647)
    s["movement"] = words(r, "movement", 3, -2147483648, 2147483647)
    s["anim"] = words(r, "anim", 3, 0, 65535)
    s["op"] = words(r, "op", 2, 0, MASK)
    s["head_valid"] = words(r, "head_valid", 2, 0, 1)
    s["action"] = scalar(r, "action")
    s["remain"] = scalar(r, "remain")
    s["context"] = words(r, "context", 2, 0, 255)
    # Only partial, pre-input prerequisites. Native input, material,
    # geometry result and actual dispatch state are not observed here.
    s["candidate_C"] = (s["movement"][1] <= 0 and bool(s["flags"] & 0x100)
                        and s["contact"][1] == 1 and s["normal_y"][1] > 3400)
    s["candidate_B"] = (bool(s["mode"] & 4) and bool(s["flags"] & 1)
                        and s["contact"][0] == 1 and -2600 <= s["normal_y"][0] <= 3400)
    return s


def analyze(lines):
    versions, limits, samples, errors = [], [], [], []
    capped = False
    heading = {"ground": {"observed": 0, "changed": 0}, "air": {"observed": 0, "changed": 0}}
    gameover_count = 0
    for line in lines:
        if "FPS-TIMING: read-only" in line:
            m = re.search(r"trace_version=(\d+)", line)
            if m:
                versions.append(int(m[1]))
        m = re.search(r"FPS: DirectDraw Flip limiter target=(\d+) FPS", line)
        if m:
            limits.append(int(m[1]))
        if "FPS-PLAYER-MOTION: diagnostic sample cap reached" in line:
            capped = True
        if "SDL3-GAMEOVER-NATIVE: entered exact original" in line:
            gameover_count += 1
        for kind, prefix in (("ground", "FPS-PLAYER-HEADING: flip_before="),
                             ("air", "FPS-PLAYER-AIR-HEADING: flip_before=")):
            if prefix in line:
                try:
                    r = dict(FIELD.findall(line))
                    changed = scalar(r, "changed", 0, 1)
                    requested = scalar(r, "requested", 0, 4095)
                    applied = scalar(r, "applied", 0, 4095)
                    if changed != int(requested != applied):
                        raise ValueError("inconsistent heading change")
                    heading[kind]["observed"] += 1
                    heading[kind]["changed"] += changed
                except (KeyError, ValueError):
                    errors.append("malformed heading sample")
        if "FPS-PLAYER-MOTION: seq=" in line:
            try:
                samples.append(parse_sample(line))
            except (KeyError, ValueError):
                errors.append("malformed motion sample")
    result = {"versions": versions, "limiter_targets": sorted(set(limits)),
              "samples": len(samples), "capped": capped, "errors": errors,
              "aligned": False, "transitions": [], "samples_by_tick": [],
              "heading": heading, "native_gameover_entries": gameover_count,
              "release": None, "script_dispatches": []}
    if len(versions) != 1 or versions[0] not in (42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52):
        errors.append("requires one supported V42-V52 session")
    if len(set(limits)) != 1:
        errors.append("ambiguous limiter target")
    if capped:
        errors.append("sample cap reached")
    if not samples:
        errors.append("no motion samples")
    anchors = [s for s in samples if s["cursor"] == (4022, 4030) and s["after_ok"] == 1]
    if len(anchors) != 1:
        errors.append("requires exactly one 4022->4030 dispatch")
    if any(s["after_ok"] != 1 for s in samples):
        errors.append("refused post-input sample")
    if any(b["seq"] != a["seq"] + 1 or b["call"] != a["call"] + 1
           or (b["tick"] - a["tick"]) & MASK > 6
           for a, b in zip(samples, samples[1:])):
        errors.append("nonconsecutive samples or native tick gap")
    if samples and (samples[0]["seq"] != 1 or samples[-1]["context"][1] != 0):
        errors.append("missing start or observed context release")
    if errors:
        return result
    anchor = anchors[0]["tick"]
    previous = None
    for s in samples:
        relative = (s["tick"] - anchor) & MASK
        if relative >= 0x80000000:
            relative -= 0x100000000
        s["relative_tick"] = relative
        if relative < 0:
            continue
        key = (s["cursor"][0], s["mode"], s["anim"][0], s["candidate_B"], s["candidate_C"])
        if key != previous:
            result["transitions"].append(s)
            previous = key
        result["samples_by_tick"].append(s)
        if s["cursor"][0] != s["cursor"][1]:
            result["script_dispatches"].append(s)
    result["release"] = result["samples_by_tick"][-1]
    result["aligned"] = True
    return result


def compare(a, b):
    if not a["aligned"] or not b["aligned"]:
        return {"comparable": False, "reason": "incomplete or ambiguous input"}
    # Only compare observations at exactly matching native ticks, not
    # interpolated positions or assumed equivalent physics steps.
    left, right = {}, {}
    for result, index in ((a, left), (b, right)):
        for s in result["samples_by_tick"]:
            index.setdefault(s["relative_tick"], []).append(s)
    matches = []
    for tick in sorted(left.keys() & right.keys()):
        if len(left[tick]) != 1 or len(right[tick]) != 1:
            continue
        x, y = left[tick][0], right[tick][0]
        if x["cursor"][0] != y["cursor"][0]:
            continue
        matches.append({"tick": tick, "cursor": x["cursor"][0],
                        "mode": [x["mode"], y["mode"]],
                        "animation": [x["anim"][0], y["anim"][0]],
                        "xyz_delta_raw": [v-u for u, v in zip(x["xyz"], y["xyz"])],
                        "candidate_B": [x["candidate_B"], y["candidate_B"]],
                        "candidate_C": [x["candidate_C"], y["candidate_C"]]})
    first = next((s for s in matches if s["mode"][0] != s["mode"][1]
                  or s["animation"][0] != s["animation"][1]), None)
    # Release is a matched script milestone, not a simultaneous physics sample.
    x, y = a["release"], b["release"]
    release = None
    if x["cursor"] == y["cursor"] == (4058, 4058):
        raw = [v-u for u, v in zip(x["xyz"], y["xyz"])]
        release = {"relative_ticks": [x["relative_tick"], y["relative_tick"]],
                   "xyz_delta_raw": raw,
                   "xyz_delta_world": [v/4096 for v in raw],
                   "animation": [x["anim"], y["anim"]]}
    return {"comparable": bool(matches), "matched_samples": len(matches),
            "first_observed_mode_or_animation_difference": first,
            "release_comparison": release,
            "matches": matches, "cause_proven": False}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="+", type=Path)
    args = parser.parse_args()
    results = []
    for p in args.logs:
        try:
            with p.open(encoding="utf-8-sig", errors="replace") as stream:
                report = analyze(stream)
        except OSError as e:
            parser.exit(2, f"{p.name}: {e}\n")
        report["file"] = p.name
        results.append(report)
    output = {"sessions": results,
              "comparison": compare(*results) if len(results) == 2 else None,
              "note": "Partial pre-input conditions are not proof of a collision branch or a successful level."}
    print(json.dumps(output, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
