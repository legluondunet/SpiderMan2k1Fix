#!/usr/bin/env python3
"""Read-only local inspection of retail PC text entry for issue #193.

Requires the owner's supported SpideyPC.exe and GNU objdump or llvm-objdump.
Reports static evidence, never patches or executes the game.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

from inspect_spidey_native_reader import InvalidExecutable, direct_relative_call_candidates
from inspect_spidey_venom_lifecycle import authenticate, disassemble, text_range

INPUT_NAME = 0x48DC10
CHEATS = 0x49E5A0
KEY_NAME_CALL = 0x48E048
KEY_NAME_SIGNATURE = bytes.fromhex("e8 03 35 07 00")
KEY_NAME = 0x501550
KEY_TABLE = 0x562FF4
EDITOR_CALLS = (
    (0x48E032, bytes.fromhex('e8 19 c6 07 00'), 0x50A650, 'fresh_character'),
    (0x48E111, bytes.fromhex('e8 6a e0 07 00'), 0x50C180, 'confirm'),
    (0x48E301, bytes.fromhex('e8 7a de 07 00'), 0x50C180, 'cancel'),
)
EDITOR_LABELS = frozenset('ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789') | {'BACK', 'SPACE'}
WINDOWS = (
    ("input_name_context", INPUT_NAME, 0x48E4A9),
    ("cheats_context", CHEATS, CHEATS + 0x500),
    ("key_name_context", KEY_NAME, KEY_NAME + 0x100),
    ("fresh_key_reader", 0x50A650, 0x50A680),
    ("menu_action_reader", 0x50C180, 0x50C462),
)
MAX_CALLERS = 32


def caller_candidates(pe):
    """E8 byte-pattern matches only; not verified instruction boundaries."""
    matches = direct_relative_call_candidates(pe, INPUT_NAME)
    if len(matches) > MAX_CALLERS:
        raise InvalidExecutable("unexpected number of input-name call candidates")
    return [int(value, 16) for value in matches]


def editor_key_labels(pe):
    """Read only the exact original table; not the layout-remapped live table."""
    labels = {}
    for scan, (ptr,) in enumerate(struct.iter_unpack("<I", pe.read(KEY_TABLE, 256 * 4))):
        try:
            raw = bytearray()
            for offset in range(6):
                b = pe.read(ptr + offset, 1)
                if b == b"\0":
                    break
                raw += b
            else:
                continue
            label = raw.decode("ascii")
        except (InvalidExecutable, UnicodeDecodeError):
            continue
        if label in EDITOR_LABELS:
            if label in labels:
                raise InvalidExecutable("ambiguous original editor label: " + label)
            labels[label] = scan
    if set(labels) != EDITOR_LABELS:
        raise InvalidExecutable("incomplete original editor label table")
    return labels


def verify_editor_calls(pe):
    results = []
    for address, signature, target, role in EDITOR_CALLS:
        raw = pe.read(address, 5)
        if raw != signature or address + 5 + struct.unpack("<i", raw[1:])[0] != target:
            raise InvalidExecutable("editor call mismatch: " + role)
        results.append({"address": hex(address), "target": hex(target), "role": role})
    return results


def inspect(data: bytes, objdump: str) -> dict:
    pe = authenticate(data)
    if pe.read(KEY_NAME_CALL, len(KEY_NAME_SIGNATURE)) != KEY_NAME_SIGNATURE:
        raise InvalidExecutable("known key-name call does not match")
    editor_calls = verify_editor_calls(pe)
    editor_labels = editor_key_labels(pe)
    callers = caller_candidates(pe)
    version = subprocess.run([objdump, "--version"], check=True, capture_output=True,
                             text=True, errors="replace", timeout=10).stdout
    llvm = "LLVM" in version.upper()
    if not llvm and "GNU" not in version.upper():
        raise InvalidExecutable("GNU objdump or llvm-objdump required")
    result = []
    with tempfile.TemporaryDirectory(prefix="spidey-text-static-") as directory:
        copy = Path(directory) / "verified.exe"
        copy.write_bytes(data)
        windows = list(WINDOWS)
        for address in callers:
            # The preceding arbitrary offset may be mid-instruction.
            # Its decode is contextual only and must be reviewed manually.
            windows.append(("candidate_caller_%08X" % address, address - 0x80, address + 0x100))
        for name, start, stop in windows:
            if not text_range(pe, start, stop):
                raise InvalidExecutable("window outside file-backed .text: " + name)
            result.append({
                "name": name, "start": hex(start), "stop": hex(stop),
                "instructions": disassemble(objdump, llvm, copy, start, stop),
                "status": "linear_disassembly_manual_review_required",
            })
    return {
        "original_sha256": hashlib.sha256(data).hexdigest(),
        "input_name_entry": hex(INPUT_NAME),
        "known_key_name_call": hex(KEY_NAME_CALL),
        "caller_byte_pattern_candidates": [hex(x) for x in callers],
        "windows": result,
        "verified_editor_calls": editor_calls,
        "original_editor_scan_codes": editor_labels,
        "save_name_owner_verified": False,
        "text_edit_semantics_verified": False,
        "runtime_hook_authorized": False,
    }


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("--objdump")
    args = parser.parse_args(argv)
    try:
        from inspect_spidey_native_reader import EXPECTED_SIZE
        if args.exe.stat().st_size != EXPECTED_SIZE:
            raise InvalidExecutable("unsupported EXE: exact SHA-256 and size required")
        data = args.exe.read_bytes()
        authenticate(data)
        objdump = args.objdump or shutil.which("llvm-objdump") or shutil.which("objdump")
        if not objdump:
            raise InvalidExecutable("GNU objdump or llvm-objdump not found")
        report = inspect(data, objdump)
    except (OSError, InvalidExecutable, subprocess.SubprocessError) as error:
        print("ERROR: %s" % error, file=sys.stderr)
        return 2
    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
