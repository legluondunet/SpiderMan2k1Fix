#!/usr/bin/env python3
"""Read-only inventory of literal terminal waits and candidate linear links.

Structural edges are NOT proof of runtime provenance. Unknown layouts,
direct signals, fan-in, fan-out and reentry require native observation.
Do not use this report to authorize runtime edits.
"""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import struct

from inspect_catch_venom_links import LINK_OFFSETS


def u16(b, p):
    return struct.unpack_from("<H", b, p)[0]


def inventory(b):
    if len(b) < 20 or len(b) > 32*1024*1024:
        raise ValueError("unsupported resource size")
    magic, version, n = struct.unpack_from("<4sII", b)
    if magic != b"_TRG" or version != 0x10002 or not 2 <= n <= 8192:
        raise ValueError("unsupported header")
    table_end = 12+4*n
    if len(b) < table_end:
        raise ValueError("truncated table")
    offsets = struct.unpack_from(f"<{n}I", b, 12)
    if any(x < table_end or x > len(b)-2 or x & 1 for x in offsets):
        raise ValueError("invalid node offsets")
    if any(a >= z for a,z in zip(offsets, offsets[1:])):
        raise ValueError("unordered node offsets")
    if u16(b, offsets[-1]) != 255:
        raise ValueError("missing final node marker")
    links, waits, unknown, malformed = {}, {}, [], []
    for i,(a,z) in enumerate(zip(offsets,(*offsets[1:],len(b)))):
        kind = u16(b,a)
        skip = LINK_OFFSETS.get(kind)
        if skip is None:
            unknown.append({"node":i,"type":kind})
            continue
        if z-a < skip+2:
            malformed.append(i)
            continue
        count = u16(b,a+skip)
        start = a+skip+2
        if count > (z-start)//2:
            malformed.append(i)
            continue
        targets = [u16(b,start+2*j) for j in range(count)]
        if any(j >= n for j in targets):
            malformed.append(i)
            continue
        links[i] = targets
        if kind != 1 or z-a < 32 or z-a > 512 or u16(b,a+2)!=203:
            continue
        ff = b.find(b"\xff",start,min(start+32,z))
        if ff < 0:
            continue
        position = (ff+4)&~3
        if z-position != 24:
            continue
        opcode,duration,terminal = struct.unpack_from("<HHH",b,position+18)
        if opcode == 0x4280 and duration and terminal == 0x4100:
            waits[i] = duration
    return links,waits,unknown,malformed


def cyclic_nodes(links):
    """SCCs of the full decoded graph, before filtering any edges.

    Iterative Kosaraju avoids recursion on long original level graphs.
    Unknown layouts are still unknown, not evidence of absent links.
    """
    vertices = set(links)
    reverse = defaultdict(list)
    for source, targets in links.items():
        vertices.update(targets)
        for target in targets:
            reverse[target].append(source)
    seen, order = set(), []
    for root in sorted(vertices):
        if root in seen:
            continue
        seen.add(root)
        stack = [(root, iter(links.get(root, ())))]
        while stack:
            node, children = stack[-1]
            target = next(children, None)
            if target is None:
                order.append(node)
                stack.pop()
            elif target not in seen:
                seen.add(target)
                stack.append((target, iter(links.get(target, ()))))
    seen, cycles = set(), set()
    for root in reversed(order):
        if root in seen:
            continue
        seen.add(root)
        stack, component = [root], []
        while stack:
            node = stack.pop()
            component.append(node)
            for parent in reverse[node]:
                if parent not in seen:
                    seen.add(parent)
                    stack.append(parent)
        if len(component) > 1 or root in links.get(root, ()):
            cycles.update(component)
    return cycles


def linear_candidates(links, waits):
    cycles = cyclic_nodes(links)
    incoming = defaultdict(list)
    for source, targets in links.items():
        for target in targets:
            incoming[target].append(source)
    edges = {}
    for source in sorted(waits):
        targets = links.get(source, [])
        if len(targets) != 1 or source in cycles:
            continue
        target = targets[0]
        if target != source and target not in cycles and target in waits and incoming[target] == [source]:
            edges[source] = target
    roots = sorted(set(edges)-set(edges.values()))
    paths,visited = [],set()
    for root in roots:
        path=[root]
        while path[-1] in edges:
            if path[-1] in visited:
                raise ValueError("ambiguous chain traversal")
            visited.add(path[-1])
            path.append(edges[path[-1]])
        paths.append(path)
    if visited != set(edges):
        raise ValueError("unexpected cycle after full-graph exclusion")
    return paths, sorted(cycles)


def wait_span(duration, step):
    return (3+(max(0,duration-2)+step-1)//step)*step


def duration_profile(waits):
    """Offline V50 constant-step estimate; not a runtime eligibility test."""
    rows = []
    for duration, count in sorted(Counter(waits.values()).items()):
        native = wait_span(duration,2)
        reference = wait_span(duration,3)
        adjusted = reference-4
        eligible = duration <= adjusted <= 65535
        trial = wait_span(adjusted,2) if eligible else None
        rows.append({"duration":duration,"count":count,
                     "native_successor_span":native,
                     "reference_successor_span":reference,
                     "adjusted_literal":adjusted if eligible else None,
                     "trial_successor_span":trial,
                     "trial_added_ticks":trial-native if eligible else None,
                     "rounding_excess":trial-reference if eligible else None,
                     "very_short_literal":duration<=4})
    return rows


def report(b):
    links,waits,unknown,malformed=inventory(b)
    paths,cycles=linear_candidates(links,waits)
    return {
        "sha256":hashlib.sha256(b).hexdigest(),
        "literal_wait_count":len(waits),
        "duration_counts":dict(sorted(Counter(waits.values()).items())),
        "duration_profile":duration_profile(waits),
        "very_short_wait_count":sum(d<=4 for d in waits.values()),
        "decoded_links":len(links),
        "unknown_layout":unknown,
        "malformed":malformed,
        "linear_candidates":[{"nodes":p,"durations":[waits[i] for i in p]} for p in paths],
        "excluded_cycle_sources":cycles,
        "cycle_scope":"All decoded graph nodes in a cycle, including non-wait nodes and self-loops.",
        "note":"Candidates only: static links cannot establish actual activation provenance; no runtime edit authorized."
    }


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trg",type=Path)
    args=parser.parse_args()
    try:
        with args.trg.open("rb") as f:
            data=f.read(32*1024*1024+1)
        print(json.dumps(report(data),indent=2))
    except (OSError,ValueError) as e:
        parser.exit(2,f"{e}\n")


if __name__=="__main__":
    main()
