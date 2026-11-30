"""Static contract for #152 read-only timing reconnaissance."""
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]

def test_timing_trace_signature_gated_and_passive():
    h=(ROOT/"fps_timing_trace.h").read_text()
    m=(ROOT/"spiderman2k1fix.c").read_text()
    for addr in ("0x455e62u","0x4de770u","0x4dec2bu","0x4e5d2bu","0x460ed0u"):
        assert "fps_timing_sig("+addr in h
    for addr in ("0x68285cu","0x6b4668u","0x6b4ca0u","0x5fae98u","0x60cfb0u"):
        assert "fps_timing_read("+addr in h
    for forbidden in ("WriteProcessMemory(", "VirtualProtect(", "VirtualAlloc(", "Sleep(", "SpiderFrameLimiter_"):
        assert forbidden not in h
    assert "fps_timing_reports>=FPS_TIMING_LIMIT" in h
    assert "fps_timing_thread!=GetCurrentThreadId()" in h
    assert 'GetPrivateProfileIntA("Debug","FPSTimingTrace",0,escape_ini)==1' in m
    assert "if(fps_timing_enabled && debug_log_enabled)" in m
    assert m.index("SpiderFPSTiming_OnFlip(count,") < m.index("SpiderFrameLimiter_Wait(&g_frame_limiter);")
    assert "FPSTimingTrace=" not in (ROOT/"ChatGPT/tests/fixtures/SpiderMan2k1Fix.generated-example.ini").read_text()

def test_trace_never_accepts_arbitrary_strings_or_dereferences_level_resource():
    h=(ROOT/"fps_timing_trace.h").read_text()
    assert "raw[6]==0" in h
    assert 'else memcpy(dest,"unknown",8)' in h
    assert "now.resource!=0" in h
    assert "fps_timing_read(now.resource" not in h
    assert 'changed?"transition":"sample"' in h
