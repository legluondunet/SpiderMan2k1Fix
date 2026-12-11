#!/usr/bin/env python3
"""Read-only, offline static research of the exact retail SpideyPC.exe.

Collect bounded disassembly windows and candidate vtable targets for Venom
commands and graphical lifetimes. No executable patches, runtime hooks,
or automatic inference of native constructor or opcode semantics.
Requires GNU objdump or llvm-objdump; no third-party Python packages.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

from inspect_spidey_native_reader import (
    EXPECTED_SHA256, EXPECTED_SIZE, EXPECTED_IMAGE_BASE, InvalidExecutable, parse_pe,
)

# Windows are grounded in the existing authenticated retail research notes.
# Some start/end positions are contextual, not guaranteed function boundaries.
WINDOWS = (
    ("command_constructors_and_dispatch", 0x4E9C71, 0x4EA454),
    ("command_handlers_context", 0x4EA444, 0x4EB000),
    ("command_allocation_unlink_context", 0x4E9900, 0x4E9B23),
    ("helper_constructor_and_lifecycle", 0x4F6F00, 0x4F7270),
    ("web_constructor_destructor_segments", 0x4F8E80, 0x4F9170),
    ("effect_constructor_context", 0x40DA80, 0x40DBA0),
    ("shared_slot_setter_context", 0x408CF0, 0x408D70),
)
VTABLES = {
    "helper": 0x53C784,
    "web": 0x53C758,
    "effect": 0x53B39C,
    "strip": 0x53B420,
}
MAX_WINDOW = 4096
MAX_VTABLE_ENTRIES = 3
LINE = re.compile(r"^\s*([0-9a-fA-F]+):\s+(.+)$")


def authenticate(data: bytes):
    if len(data) != EXPECTED_SIZE or hashlib.sha256(data).hexdigest() != EXPECTED_SHA256:
        raise InvalidExecutable("unsupported EXE: exact SHA-256 and size required")
    pe = parse_pe(data)
    if pe.base != EXPECTED_IMAGE_BASE:
        raise InvalidExecutable("unexpected image base")
    return pe


def text_range(pe, start: int, stop: int) -> bool:
    if not 0 < stop - start <= MAX_WINDOW:
        return False
    if not any(
        sec.name == ".text" and pe.base + sec.rva <= start
        and stop <= pe.base + sec.rva + sec.raw_size
        for sec in pe.sections
    ):
        return False
    try:
        pe.read(start, stop - start)
    except InvalidExecutable:
        return False
    return True


def vtable_candidates(pe, address: int) -> list[dict]:
    raw = pe.read(address, 4 * MAX_VTABLE_ENTRIES)
    entries = []
    for index, (target,) in enumerate(struct.iter_unpack("<I", raw)):
        entries.append({
            "index": index,
            "target": "0x%08X" % target,
            "file_backed_text": text_range(pe, target, target + 1),
        })
    return entries


def instruction_lines(output: str, start: int, stop: int) -> list[str]:
    """Accept only addresses within the requested interval, not headers/paths."""
    lines = []
    for line in output.splitlines():
        match = LINE.match(line)
        if match and start <= int(match.group(1), 16) < stop:
            lines.append("0x%08X: %s" % (int(match.group(1), 16), match.group(2).strip()))
    return lines


def disassemble(objdump: str, llvm: bool, path: Path, start: int, stop: int) -> list[str]:
    syntax = ["--x86-asm-syntax=intel"] if llvm else ["-M", "intel"]
    args = [objdump, "-d", "--no-show-raw-insn", *syntax,
            "--start-address=0x%X" % start, "--stop-address=0x%X" % stop, str(path)]
    result = subprocess.run(args, check=True, capture_output=True, text=True,
                            errors="replace", timeout=30)
    lines = instruction_lines(result.stdout, start, stop)
    if not lines:
        raise InvalidExecutable("no disassembly in window 0x%08X" % start)
    return lines


def inspect(data: bytes, objdump: str) -> dict:
    pe = authenticate(data)
    version = subprocess.run([objdump, "--version"], check=True, capture_output=True,
                             text=True, errors="replace", timeout=10).stdout
    llvm = "LLVM" in version.upper()
    if not llvm and "GNU" not in version.upper():
        raise InvalidExecutable("only GNU objdump or llvm-objdump supported")
    windows = list(WINDOWS)
    tables = {}
    seen = set()
    for name, address in VTABLES.items():
        tables[name] = {"address": "0x%08X" % address,
                        "entries": vtable_candidates(pe, address)}
        for entry in tables[name]["entries"]:
            target = int(entry["target"], 16)
            if entry["file_backed_text"] and target not in seen:
                seen.add(target)
                if text_range(pe, target, target + 0x100):
                    windows.append(("vtable_candidate_%s_%d" % (name, entry["index"]),
                                    target, target + 0x100))
    evidence = []
    # Analyze a temporary copy of the exact bytes that passed authentication,
    # never execute or modify the original input path.
    with tempfile.TemporaryDirectory(prefix="spidey-static-") as directory:
        copy = Path(directory) / "verified.exe"
        copy.write_bytes(data)
        for name, start, stop in windows:
            if not text_range(pe, start, stop):
                raise InvalidExecutable("window not in file-backed .text: " + name)
            evidence.append({
                "name": name, "start": "0x%08X" % start, "stop": "0x%08X" % stop,
                "instructions": disassemble(objdump, llvm, copy, start, stop),
                "status": "linear_disassembly_manual_control_flow_review_required",
            })
    return {
        "verified_original_sha256": EXPECTED_SHA256,
        "verified_original_size": EXPECTED_SIZE,
        "vtable_candidates": tables,
        "windows": evidence,
        "opcode15_semantics_verified": False,
        "native_lifetime_verified": False,
        "live_restore_authorized": False,
    }


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path, help="User-owned exact retail SpideyPC.exe")
    parser.add_argument("--objdump", help="Path to GNU objdump or llvm-objdump")
    args = parser.parse_args(argv)
    try:
        if args.exe.stat().st_size != EXPECTED_SIZE:
            raise InvalidExecutable("unsupported EXE: exact SHA-256 and size required")
        data = args.exe.read_bytes()
        authenticate(data)
        objdump = args.objdump or shutil.which("llvm-objdump") or shutil.which("objdump")
        if not objdump:
            raise InvalidExecutable("GNU objdump or llvm-objdump not found")
        result = inspect(data, objdump)
    except (OSError, InvalidExecutable, subprocess.SubprocessError) as error:
        print("ERROR: %s" % error, file=sys.stderr)
        return 2
    print(json.dumps(result, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
