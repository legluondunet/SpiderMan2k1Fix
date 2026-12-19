"""Optional DirectSound voice trace: bounded, read-only, no audio behavior changes."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HOOK = (ROOT / "pkr_audio_play_hook.c").read_text()
HEAD = (ROOT / "pkr_audio_play_hook.h").read_text()
MAIN = (ROOT / "spiderman2k1fix.c").read_text()
INI = (ROOT / "ini_validation.h").read_text()

def test_trace_is_explicitly_opt_in_and_ini_validator_knows_it():
    assert '"ExperimentalPKRAudioPlayTrace"' in INI
    assert 'GetPrivateProfileIntA("Debug","ExperimentalPKRAudioPlayTrace",0,ini)==1' in MAIN
    assert 'SpiderPKRAudioPlayHook_Init(log_line,pkr_index||pkr_play_trace||pkr_heli_declick,pkr_play_trace)' in MAIN
    assert 'SpiderPKRAudioPlayHook_Init(void (*logger)(const char*),int enabled,int trace)' in HEAD
    assert 'trace_enabled=(trace==1);' in HOOK

def test_trace_uses_exact_native_play_and_read_only_queries():
    assert 'MAX_PLAY_TRACE 256u' in HOOK
    assert 'trace_count<MAX_PLAY_TRACE' in HOOK
    assert 'trace_voice(n,"before"' in HOOK
    assert 'trace_voice(n,"after"' in HOOK
    assert 'slot_buffer(slot)' in HOOK
    assert 'SpiderPKRAudioIndex_TryTailRestore' not in HOOK
    assert 'SpiderPKRAudioIndex_TryHeli1Declick(slot,buffer,looping)' in HOOK
    assert HOOK.count('NATIVE_PLAY(slot,looping);') == 1
    assert HOOK.index('trace_voice(n,"before"') < HOOK.index('NATIVE_PLAY(slot,looping);') < HOOK.index('trace_voice(n,"after"')
    for read_api in ('GetCaps(', 'GetFormat(', 'GetStatus(', 'GetCurrentPosition('):
        assert 'IDirectSoundBuffer_'+read_api in HOOK
    for mutator in ('IDirectSoundBuffer_Stop(', 'IDirectSoundBuffer_Play(',
                    'IDirectSoundBuffer_Lock(', 'IDirectSoundBuffer_SetCurrentPosition(',
                    'IDirectSoundBuffer_SetVolume('):
        assert mutator not in HOOK
    assert 'PKR-AUDIO: PLAY-TRACE n=' in HOOK
    assert 'PLAY-TRACE ARMED read-only' in HOOK


def test_mix_measurements_are_bounded_and_read_only():
    index = (ROOT / "pkr_audio_index.c").read_text()
    mix = index.split("void SpiderPKRAudioIndex_TraceMix(",1)[1].split("/* Helper shared",1)[0]
    assert "IDirectSoundBuffer_GetVolume(buf,&volume)" in HOOK
    assert "IDirectSoundBuffer_GetPan(buf,&pan)" in HOOK
    assert "volume_hr=0x%08lX" in HOOK
    assert HOOK.index('trace_voice(n,"before"') < HOOK.index("SpiderPKRAudioIndex_TraceMix(n,slot,buffer,looping);") < HOOK.index("NATIVE_PLAY(slot,looping);")
    assert "caps.dwBufferBytes>MAX_FULL_COMPARE_BYTES" in mix
    assert "sum+=(uint64_t)magnitude*magnitude;" in mix
    assert "sum/(caps.dwBufferBytes/2u)" in mix
    assert "memcmp(p,w->pcm,a)" in mix and "memcmp(q,w->pcm+a,b)" in mix
    assert 'matches==1u?winner->name:"-"' in mix
    assert "IDirectSoundBuffer_Unlock" in mix
    for forbidden in ("SetVolume(", "SetPan(", "SetCurrentPosition(", "memcpy(p,", "memcpy(q,"):
        assert forbidden not in mix


def test_allocator_recycle_observer_preserves_original_policy():
    body = HOOK.split("static void __cdecl native_allocator_stop_trace",1)[1].split("static void install_allocator_trace",1)[0]
    install = HOOK.split("static void install_allocator_trace",1)[1].split("static void __cdecl native_play_with_pkr",1)[0]
    assert "MAX_RECYCLE_TRACE 512u" in HOOK
    assert "recycle_count<MAX_RECYCLE_TRACE" in body
    assert "status&DSBSTATUS_PLAYING" in body and "status&DSBSTATUS_LOOPING" in body
    assert body.index("IDirectSoundBuffer_GetStatus") < body.index("NATIVE_STOP(slot);")
    assert body.count("NATIVE_STOP(slot);") == 1
    assert "0x4725EEu,0x47261Fu" in install
    assert "0x504488u,predicate" in install
    assert install.index("memcmp((const void*)sites[i],original[i],5u)") < install.index("memcpy((void*)sites[i],patch[i],5u)")
    assert "memcpy((void*)sites[i],original[i],5u)" in install
    assert "if(trace_enabled)install_allocator_trace();" in HOOK
    assert "last_play_buffer[slot]==buf && last_play_seq[slot]" in body
    assert "last_play_seq[slot]=n;" in HOOK
    assert "code=0x%08lX" in HOOK
