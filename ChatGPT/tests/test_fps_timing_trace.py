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


def test_v3_object_observer_is_scoped_and_calls_original_once_per_path():
    h=(ROOT/"fps_object_timing_trace.h").read_text()
    timing=(ROOT/"fps_timing_trace.h").read_text()
    for site in ("0x460f99u","0x460faeu","0x461111u","0x461126u","0x4f6c19u"):
        assert site in h
    assert "fps_timing_sig(fps_obj_site[i]-16u,fps_obj_context[i],32)" in h
    assert "fps_timing_sig(fps_obj_site[i],fps_obj_expected[i],5)" in h
    assert h.index("++opened;") < h.index("memcpy((void *)fps_obj_site[i],patch[i],5)")
    assert "fps_obj_original(obj,edx);return;" in h
    assert "fps_obj_original(obj,edx);\n    after_tick" in h
    assert "GetCurrentThreadId()!=fps_obj_thread" in h
    assert "fps_obj_busy" in h and "FPS_OBJ_CALL_LIMIT" in h
    assert "FPS_OBJ_WINDOW_LIMIT" in h
    assert "before_tick!=after_tick" in h
    assert "now.context==0x12u" in timing and '"l5a1_t"' in timing
    assert "now.ms-last.ms>250u" in timing
    for forbidden in ("Sleep(", "WriteProcessMemory(", "SpiderFrameLimiter_"):
        assert forbidden not in h
    # Object field access remains read-only. Only authenticated CALL bytes change.
    assert "const volatile uint32_t" in h and "const volatile uint16_t" in h
