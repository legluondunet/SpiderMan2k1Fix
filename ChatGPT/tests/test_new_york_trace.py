from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
SRC=(ROOT/"new_york_trace.h").read_text()
FIX=(ROOT/"spark_depth_fix.h").read_text()
CORE=(ROOT/"spiderman2k1fix.c").read_text()
INI=(ROOT/"ini_validation.h").read_text()

def test_passive_sign_trace_is_independent():
    assert 'GetPrivateProfileIntA("Debug","NewYorkTrace",0,ini)==1' in CORE
    assert '"NewYorkTrace"' in INI
    assert 'if(sign_trace)ny_trace_install(log_line);' in CORE
    assert '((NYVisibilityFn)(uintptr_t)0x4e6a40u)(prefix,first,last,visible);' in SRC
    assert '((NYLookupFn)(uintptr_t)0x4c9230u)(checksum);' in SRC
    assert '((NYSparkFn)(uintptr_t)0x40f480u)(self,position,a,b,c);' in SRC
    assert 'ny_creation_count<256u' in SRC and 'ny_visibility_count<128u' in SRC
    assert '0x4e10e9u,0x4e6b83u,0x406404u' in SRC
    assert '0x649f2c11u' in SRC and '0x31c1c986u' in SRC and '0x46c6f910u' in SRC

def test_built_in_shared_spark_depth():
    assert 'spark_depth_fix_install(log_line,sign_trace);' in CORE
    assert 'GetPrivateProfileIntA("Debug","NewYorkSparkDepthTrial"' not in CORE
    assert '0x40f36eu,0x40f1dbu' in FIX
    assert '((SparkProjectFn)(uintptr_t)0x402700u)(out,in)' in FIX
    assert 'spark_depth_project_valid && spark_depth_project_thread==GetCurrentThreadId()' in FIX
    assert 'spark_depth_project_valid=0; /* consume' in FIX
    assert 'fabsf(raw-(1.0f/spark_depth_clip[3]-spark_depth_bias))<=0.001f' in FIX
    assert '4096.0f*(biased_z-near_z)/(far_z-near_z)' in FIX
    assert 'if(candidate_ok && raw<0.0f)' in FIX
    assert 'memcpy(&j,&forward,4u)' in FIX
    assert FIX.count('((SparkDrawFn)(uintptr_t)0x507470u)(a,b,c,d,e,f,g,h,i,j,k);') == 1
    assert 'if(!result || !in)return result;' in FIX
    assert 'if(!spark_depth_trace_log' not in FIX
    assert 'spark_depth_trace_log=diagnostic?logger:NULL' in FIX
    assert 'NewYork' not in FIX and 'NYSign' not in FIX and 'depth_trial' not in FIX
    assert 'spark_depth_draw_count<1024u' in FIX
    assert 'WriteProcessMemory' not in FIX+SRC

def test_atomic_original_call_preflight():
    assert FIX.index('memcmp(actual,original[i],5u)') < FIX.index('memcpy((void*)sites[i],patch[i],5u)')
    assert 'memcpy((void*)sites[i],original[i],5u)' in FIX
    assert 'spark_install_calls(logger,sites,original,hooks,2u)' in FIX
    assert 'spark_install_calls(logger,sites,original,hooks,3u)' in SRC
