"""Static Venom inspector regression tests without the original game binary."""
import importlib
import struct
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
TOOL = ROOT / "ChatGPT/tools/inspect_spidey_venom_lifecycle.py"


def load_tool(monkeypatch):
    monkeypatch.syspath_prepend(str(TOOL.parent))
    return importlib.import_module("inspect_spidey_venom_lifecycle")


def test_unknown_binary_refused_before_disassembly(monkeypatch):
    mod = load_tool(monkeypatch)
    def forbidden(*args, **kwargs):
        pytest.fail("unknown binary must never reach objdump")
    monkeypatch.setattr(mod.subprocess, "run", forbidden)
    with pytest.raises(mod.InvalidExecutable, match="exact SHA-256"):
        mod.inspect(b"not the retail executable", "unused")


def test_bounded_text_and_vtable_candidate_filter(monkeypatch):
    mod = load_tool(monkeypatch)
    from inspect_spidey_native_reader import PE, Section
    raw = bytearray(0x500)
    struct.pack_into("<III", raw, 0x300, 0x401020, 0x402020, 0)
    pe = PE(data=bytes(raw), base=0x400000, headers=0x100,
            sections=(Section(".text", 0x1000, 0x100, 0x200),
                      Section(".data", 0x2000, 0x300, 0x200)))
    assert mod.text_range(pe, 0x401020, 0x401100)
    assert not mod.text_range(pe, 0x401020, 0x401201)
    assert not mod.text_range(pe, 0x402020, 0x402040)
    assert not mod.text_range(pe, 0x401020, 0x401020)
    assert not mod.text_range(pe, 0x401020, 0x401020 + 4097)
    entries = mod.vtable_candidates(pe, 0x402000)
    assert [entry["file_backed_text"] for entry in entries] == [True, False, False]


def test_disassembly_parser_does_not_emit_headers_or_outside_addresses(monkeypatch):
    mod = load_tool(monkeypatch)
    sample = "some.exe: file format pei-i386\n 401000: nop\n 401002: ret\n 401004: nop\n"
    assert mod.instruction_lines(sample, 0x401002, 0x401004) == ["0x00401002: ret"]
    assert all(0 < end - start <= mod.MAX_WINDOW for _, start, end in mod.WINDOWS)


def test_cli_refusal_does_not_touch_input(tmp_path):
    exe = tmp_path / "unknown.exe"
    original = b"invalid"
    exe.write_bytes(original)
    result = subprocess.run([sys.executable, str(TOOL), str(exe)], capture_output=True, text=True)
    assert result.returncode == 2 and "exact SHA-256" in result.stderr
    assert exe.read_bytes() == original
    assert list(tmp_path.iterdir()) == [exe]
