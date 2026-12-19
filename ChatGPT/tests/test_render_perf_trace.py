"""Guarded sampled CPU profiling: no change in main draw routing."""
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
CORE=(ROOT/"spiderman2k1fix.c").read_text()
DEPTH=(ROOT/"world_depth_submit.inc").read_text()


def test_profiler_default_off_and_frame_scope():
    assert 'static int render_perf_enabled;' in CORE
    assert '"RenderPerfTrace"' in (ROOT/"ini_validation.h").read_text()
    block=CORE.split('if(debug_log_enabled && have_ini){\n      if(GetPrivateProfileIntA("Debug","RenderPerfTrace"',1)[1]
    assert ',0,ini)==1)render_perf_init();' in block[:100]
    assert 'if(!render_perf.active || render_perf.thread!=GetCurrentThreadId())return 0;' in CORE
    assert 'if(!gameplay || flip%30!=0 || !QueryPerformanceCounter(&now))return;' in CORE
    assert 'if(gameplay && render_perf.active && render_perf.thread==thread' in CORE
    assert 'render_perf_on_flip(count,' in CORE
    assert CORE.count('RENDER-PERF: flip=')==1


def test_draw_phase_timing_preserves_original_caller_and_driver_pointer():
    draw=CORE.split('static HRESULT WINAPI hooked_draw_primitive(',1)[1].split('static HRESULT WINAPI hooked_draw_indexed_primitive(',1)[0]
    for phase in ('EARLY','LEGACY_UI','CANVAS','CONTEXT','DISPATCH'):
        assert 'render_perf_phase(&sample,RP_'+phase+');' in draw
    assert '__builtin_return_address(0)' in draw
    assert 'world_depth_context=saved;' in draw
    assert 'return native43_result;' in draw
    assert 'HRESULT hr=original_draw_primitive(self,type,fvf,verts,count,flags);' in CORE
    assert 'HRESULT hr=original_draw_indexed_primitive(self,type,fvf,verts,count,indices,icount,flags);' in CORE
    assert 'render_perf_driver_draw(self,type,fvf,copy,count,flags);' in DEPTH
    assert '#define original_draw_primitive(...) world_depth_forward(__VA_ARGS__)' in DEPTH
    assert 'vt[25]==(void*)original_draw_primitive' in CORE
