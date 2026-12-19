"""Passive mixer instrumentation: no change to the original native calls."""
from pathlib import Path
import re
ROOT=Path(__file__).resolve().parents[2]
SRC=(ROOT/"audio_mix_trace.h").read_text()
CORE=(ROOT/"spiderman2k1fix.c").read_text()
PLAY=(ROOT/"pkr_audio_play_hook.c").read_text()

def test_passive_calls_and_gates():
    assert "if(pkr_play_trace)mix_trace_install(log_line);" in CORE
    assert "((MixVolumeFn)(uintptr_t)0x5042f0u)(slot,volume);" in SRC
    assert "((MixDistanceFn)(uintptr_t)0x4e6d90u)(position,near_distance,far_distance)" in SRC
    assert "((MixUpdateFn)(uintptr_t)0x471d40u)(mask,left,right);" in SRC
    assert SRC.count("((MixStartFn)(uintptr_t)0x472490u)(code,pitch,left,right,param,coeff)") == 2
    assert "mix_trial" not in SRC and "GetEnvironmentVariable" not in SRC
    assert "mix_trace_update_count>=1800u" in SRC and "mix_trace_other_count>=900u" in SRC
    assert "mix_trace_last_code[slot]==code" in SRC
    assert "SFX_STRIDE+0x24u" in PLAY
    assert "mix_trace_read(base+14,code,4)" in SRC
    assert "mix_trace_read(base+5,&loop,1) && loop" not in SRC

def test_all_original_calls_are_preflighted():
    sites=SRC.split("static const uintptr_t sites[]={",1)[1].split("};",1)[0]
    assert len(re.findall(r"0x[0-9a-f]+u",sites))==11
    assert SRC.index("memcmp(actual,expected[i],5)") < SRC.index("memcpy((void*)sites[i],patches[i],5)")
    assert "memcpy((void*)sites[i],expected[i],5)" in SRC
