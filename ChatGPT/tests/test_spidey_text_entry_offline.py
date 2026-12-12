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
