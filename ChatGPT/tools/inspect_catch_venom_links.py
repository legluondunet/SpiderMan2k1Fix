#!/usr/bin/env python3
"""Read the original Catch Venom TRG, without launching or modifying the game."""
import argparse
import hashlib
import json
import struct
from pathlib import Path

SIZE = 13434
NODES = 344
TABLE_END = 12 + 4*NODES
SHA256 = "148728a450eda9b95212c8842a13f3ad156eeadab5e0bd0b73e0d3c40f2445f5"
# Same conservative subset as native Trig_GetLinksPointer research / V37.
LINK_OFFSETS = {1: 6, 2: 2, 3: 2, 6: 2, 8: 2, 9: 2, 10: 2,
                12: 2, 13: 2, 1000: 2, 1001: 2, 5: 4, 20: 4, 1002: 4}


def u16(data, offset):
    return struct.unpack_from("<H", data, offset)[0]


def parse(data):
    """Check original on-disk offsets, not relocated pointers.

    Native loader 0x4DECBE..0x4DECD6 adds resource base to every
    table entry. Unknown layouts are not guessed.
    """
    if len(data) != SIZE or struct.unpack_from("<4sII", data) != (b"_TRG", 0x10002, NODES):
        raise ValueError("unexpected resource length, header or node count")
    offsets = struct.unpack_from(f"<{NODES}I", data, 12)
    if any(x < TABLE_END or x > SIZE-2 or x & 1 for x in offsets):
        raise ValueError("invalid node offset")
    if any(a >= b for a,b in zip(offsets, offsets[1:])):
        raise ValueError("node offsets not strictly increasing")
    if u16(data, offsets[-1]) != 255:
        raise ValueError("missing final node marker")
    nodes = []
    for i, (start, end) in enumerate(zip(offsets, (*offsets[1:], SIZE))):
        kind = u16(data, start)
        entry = {"node": i, "offset": start, "type": kind, "links": None,
                 "status": "unknown_layout"}
        skip = LINK_OFFSETS.get(kind)
        if skip is not None:
            entry["status"] = "malformed"
            if end-start >= skip+2:
                count = u16(data, start+skip)
                if count <= (end-start-skip-2)//2:
                    links = [u16(data, start+skip+2+2*j) for j in range(count)]
                    if all(j < NODES for j in links):
                        entry["links"] = links
                        entry["status"] = "decoded"
        # 0x4E3650..0x4E36B8: after type6 links, align to 4,
        # read the hash DWORD, and point to the following command.
        # Classify only complete simple lists with verified opcodes.
        if kind == 6 and entry["links"] is not None:
            header = (start + 4 + 2*len(entry["links"]) + 3) & ~3
            if end-header >= 8:
                entry["command_hash"] = struct.unpack_from("<I", data, header)[0]
                entry["command_offset"] = header+4
                tail = bytes(data[header+4:end])
                entry["command_pattern"] = {
                    struct.pack("<HH", 10, 65535): "SendSignal",
                    struct.pack("<HH", 11, 65535): "SendKill",
                    struct.pack("<HHHH", 134, 1, 3, 65535): "SetInitialPulses(1);SendPulse",
                }.get(tail, "unclassified")
        nodes.append(entry)
    return nodes


def report(nodes, targets=(4, 191)):
    out = {}
    for t in targets:
        if not 0 <= t < NODES:
            raise ValueError("target outside node table")
        out[str(t)] = {
            "target_type": nodes[t]["type"],
            "eligible_for_linked_signal": nodes[t]["type"] in (1, 7),
            "incoming": [
                {k: n[k] for k in ("node", "type", "offset", "command_hash",
                                    "command_offset", "command_pattern") if k in n}
                for n in nodes if n["links"] is not None and t in n["links"]
            ],
        }
    return {"targets": out,
            "note_command_patterns": "Only exact simple type6 command lists classified; never evidence of execution.",
            "counts": {s: sum(n["status"] == s for n in nodes)
                       for s in ("decoded", "malformed", "unknown_layout")},
            "note": "Structural links only; not proof of actual signal production. Direct signals and unknown layouts can be absent."}


def estimate_wait_ticks(waits, step, overhead_updates):
    """Illustrative constant-delta model, not an engine simulation."""
    if step not in (2, 3) or overhead_updates not in (0, 1, 2):
        raise ValueError("unsupported model inputs")
    if not waits or any(not 1 <= w <= 65535 for w in waits):
        raise ValueError("invalid wait duration")
    return sum(((w+step-1)//step+overhead_updates)*step for w in waits)


def wait_chain(data, nodes):
    # Backtrack only the unique structural path to actor94; node21 also
    # accepts several other sources. The path is not a dynamic trace.
    current, path = 94, []
    while current != 70:
        if current in path or len(path) >= NODES:
            raise ValueError("cycle in candidate wait chain")
        path.append(current)
        parents = [n["node"] for n in nodes
                   if n["links"] is not None and current in n["links"]]
        if len(parents) != 1:
            raise ValueError("ambiguous candidate wait chain")
        current = parents[0]
    path.reverse()
    if 21 not in (nodes[94]["links"] or []):
        raise ValueError("candidate path no longer targets signal21")
    waits = []
    for n in path:
        start = nodes[n]["offset"]
        end = nodes[n+1]["offset"] if n+1 < NODES else SIZE
        if nodes[n]["type"] != 1 or end-start < 10 or u16(data,start+2) != 203:
            raise ValueError("unexpected actor class")
        opcode, wait, marker = struct.unpack_from("<HHH", data, end-6)
        if opcode != 0x4280 or marker != 0x4100 or not wait:
            raise ValueError("unexpected terminal wait")
        waits.append({"node": n, "offset": end-6, "ticks": wait})
    values = [w["ticks"] for w in waits]
    return {"start": 70, "signal": 21, "candidate_waits": waits,
            "nominal_sum": sum(values),
            "models": [{"extra_updates_per_node": h,
                        "ticks_30": estimate_wait_ticks(values,2,h),
                        "ticks_20": estimate_wait_ticks(values,3,h)}
                       for h in (0,1,2)],
            "note": "Static path and constant-delta hypothesis, not proof of executed path or exact overhead."}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trg", type=Path)
    args = parser.parse_args()
    try:
        # Refuse a different edition/file before interpreting its offsets.
        with args.trg.open("rb") as stream:
            data = stream.read(SIZE+1)
        if len(data) != SIZE or hashlib.sha256(data).hexdigest() != SHA256:
            raise ValueError("file does not match the recorded original L5A1_T.trg")
        nodes = parse(data)
        result = report(nodes)
        result["candidate_wait_chain"] = wait_chain(data, nodes)
    except (OSError, ValueError) as e:
        parser.exit(2, f"{e}\n")
    result["sha256"] = SHA256
    print(json.dumps(result, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
