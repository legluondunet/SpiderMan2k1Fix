"""Only the bounded native read helpers remain in production."""
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]

def test_shadow_native_reads_are_bounded_and_passive():
    h=(ROOT/"pickup_shadow_trace.h").read_text()
    m=(ROOT/"spiderman2k1fix.c").read_text()
    assert "ReadProcessMemory(GetCurrentProcess()" in h
    assert "received==length" in h and "address>UINTPTR_MAX-length" in h
    assert "n<=sizeof(actual)" in h
    for forbidden in ("WriteProcessMemory(", "VirtualProtect(", "VirtualAlloc(", "malloc(", "SendInput(", "shadow_trace_snapshot(", "shadow_trace_native_code(", "shadow_descriptor_words"):
        assert forbidden not in h
    assert "shadow_trace_snapshot(" not in m
    assert "shadow_trace_init(" not in m
    assert 'GetPrivateProfileIntA("Debug","ShadowWorldTrace"' not in m
