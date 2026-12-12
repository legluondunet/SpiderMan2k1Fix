"""Offline native text-entry inspector tests, without the retail executable."""
import importlib
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]


def load_tool(monkeypatch):
    monkeypatch.syspath_prepend(str(ROOT / "ChatGPT/tools"))
    return importlib.import_module("inspect_spidey_text_entry")


def test_unknown_binary_refused_before_objdump(monkeypatch):
    mod = load_tool(monkeypatch)
    def forbidden(*args, **kwargs):
        pytest.fail("unknown binary reached subprocess")
    monkeypatch.setattr(mod.subprocess, "run", forbidden)
    with pytest.raises(mod.InvalidExecutable, match="exact SHA-256"):
        mod.inspect(b"not the retail executable", "unused")


def test_key_name_signature_and_bounded_windows(monkeypatch):
    mod = load_tool(monkeypatch)
    assert mod.KEY_NAME_CALL + 5 + int.from_bytes(mod.KEY_NAME_SIGNATURE[1:], "little", signed=True) == mod.KEY_NAME
    assert all(0 < stop - start <= 4096 for _, start, stop in mod.WINDOWS)
    assert mod.WINDOWS[0][1] <= mod.KEY_NAME_CALL < mod.WINDOWS[0][2]


def test_candidate_limit_and_conversion(monkeypatch):
    mod = load_tool(monkeypatch)
    monkeypatch.setattr(mod, "direct_relative_call_candidates",
                        lambda pe, target: ["0x0049E600", "0x0048E900"])
    assert mod.caller_candidates(None) == [0x49E600, 0x48E900]
    monkeypatch.setattr(mod, "direct_relative_call_candidates",
                        lambda pe, target: ["0x0049E600"] * (mod.MAX_CALLERS + 1))
    with pytest.raises(mod.InvalidExecutable, match="unexpected number"):
        mod.caller_candidates(None)


def test_editor_calls_match_targets_and_refuse_changed_bytes(monkeypatch):
    mod = load_tool(monkeypatch)
    class PE:
        def read(self, address, size):
            return signatures[address][:size]
    signatures = {address: signature for address, signature, _, _ in mod.EDITOR_CALLS}
    assert [r["role"] for r in mod.verify_editor_calls(PE())] == ["fresh_character", "confirm", "cancel"]
    signatures[mod.EDITOR_CALLS[0][0]] = bytes(5)
    with pytest.raises(mod.InvalidExecutable, match="editor call mismatch"):
        mod.verify_editor_calls(PE())


def test_editor_label_table_requires_unique_complete_alphabet(monkeypatch):
    import struct
    mod = load_tool(monkeypatch)
    labels = sorted(mod.EDITOR_LABELS)
    pointers = [0x1000 + i * 8 for i in range(len(labels))] + [0] * (256 - len(labels))
    memory = {ptr + j: bytes([byte]) for ptr, label in zip(pointers, labels)
              for j, byte in enumerate(label.encode("ascii") + b"\0")}
    class PE:
        def read(self, address, size):
            if address == mod.KEY_TABLE and size == 1024:
                return struct.pack("<256I", *pointers)
            if size == 1 and address in memory:
                return memory[address]
            raise mod.InvalidExecutable("unmapped")
    assert mod.editor_key_labels(PE()) == {label: i for i, label in enumerate(labels)}
    pointers[-1] = pointers[0]
    with pytest.raises(mod.InvalidExecutable, match="ambiguous"):
        mod.editor_key_labels(PE())
    pointers[-1] = 0
    pointers[0] = 0
    with pytest.raises(mod.InvalidExecutable, match="incomplete"):
        mod.editor_key_labels(PE())
