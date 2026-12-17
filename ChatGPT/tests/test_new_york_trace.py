from pathlib import Path
import re
ROOT=Path(__file__).resolve().parents[2]
SRC=(ROOT/"new_york_trace.h").read_text()
CORE=(ROOT/"spiderman2k1fix.c").read_text()
INI=(ROOT/"ini_validation.h").read_text()

def test_passive_trace_opt_in_and_original_calls():
    assert 'GetPrivateProfileIntA("Debug","NewYorkTrace",0,ini)==1' in CORE
    assert '"NewYorkTrace"' in INI
    assert '((NYVisibilityFn)(uintptr_t)0x4e6a40u)(prefix,first,last,visible);' in SRC
    assert '((NYLookupFn)(uintptr_t)0x4c9230u)(checksum);' in SRC
    assert '((NYSparkFn)(uintptr_t)0x40f480u)(self,position,a,b,c);' in SRC
    assert '((NYDrawFn)(uintptr_t)0x507470u)(a,b,c,d,e,f,g,h,i,j,k);' in SRC
    assert 'ny_creation_count<256u' in SRC and 'ny_draw_count<1024u' in SRC
    assert 'ny_visibility_count<128u' in SRC
    assert 'WriteProcessMemory' not in SRC

def test_signatures_preflight_and_rollback():
    assert '0x4e10e9u,0x4e6b83u,0x406404u,0x40f36eu' in SRC
    assert SRC.index('memcmp(actual,original[i],5u)') < SRC.index('memcpy((void*)sites[i],patch[i],5u)')
    assert 'memcpy((void*)sites[i],original[i],5u)' in SRC
    assert '0x649f2c11u' in SRC and '0x31c1c986u' in SRC and '0x46c6f910u' in SRC

def test_depth_trial_is_opt_in_and_guarded():
    assert 'GetPrivateProfileIntA("Debug","NewYorkSparkDepthTrial",0,ini)==1' in CORE
    assert '"NewYorkSparkDepthTrial"' in INI
    assert '0x40f1dbu' in SRC
    assert '((NYProjectFn)(uintptr_t)0x402700u)(out,in)' in SRC
    assert 'ny_project_valid && ny_project_thread==GetCurrentThreadId()' in SRC
    assert 'ny_project_valid=0; /* consume' in SRC
    assert 'fabsf(raw-(1.0f/ny_clip[3]-ny_depth_bias))<=0.001f' in SRC
    assert '4096.0f*(biased_z-near_z)/(far_z-near_z)' in SRC
    assert 'if(ny_depth_trial && candidate_ok && raw<0.0f)' in SRC
    assert 'memcpy(&j,&forward,4u)' in SRC
    assert SRC.count('((NYDrawFn)(uintptr_t)0x507470u)(a,b,c,d,e,f,g,h,i,j,k);') == 1
