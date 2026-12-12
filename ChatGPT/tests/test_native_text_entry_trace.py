"""Source contracts for the first native ownership diagnostic."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]


def test_native_editor_trace_scopes_only_verified_calls():
    h = (ROOT / "native_text_entry_trace.h").read_text()
    core = (ROOT / "spiderman2k1fix.c").read_text()
    targets = [0x48DC10] * 4 + [0x505720]
    sites = [0x49E5B3, 0x49E609, 0x4A02B5, 0x4A04E0, 0x48DFE5]
    block = h.split("static const BYTE expected[][5]={", 1)[1].split("};", 1)[0]
    signatures = re.findall(r"\{([^{}]+)\}", block)
    assert len(signatures) == 5
    for site, target, signature in zip(sites, targets, signatures):
        raw = bytes(int(value, 16) for value in signature.split(","))
        assert raw[0] == 0xE8 and len(raw) == 5
        assert site + 5 + int.from_bytes(raw[1:], "little", signed=True) == target
        assert hex(site) + "u" in h
    assert h.index("memcmp((const void*)sites[i],expected[i],5u)") < h.index("memcpy((void*)sites[i],patches[i],5u)")
    assert "if(protected_count!=n)" in h
    assert "result=original(buffer,first,second,label);" in h
    assert "return result;" in h
    assert "original();" in h
    assert "native_text_thread==GetCurrentThreadId()" in h
    assert "if(debug_log_enabled)native_text_trace_install(log_line);" in core
    assert core.index("if (!supported_exe())") < core.index("native_text_trace_install(log_line)")
    for forbidden in ("SendInput(", "buffer[", "strlen(buffer", "text_editor_adapter.h", "text_selector.h"):
        assert forbidden not in h
