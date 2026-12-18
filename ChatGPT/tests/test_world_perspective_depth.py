from pathlib import Path
import math
ROOT=Path(__file__).resolve().parents[2]
CORE=(ROOT/"spiderman2k1fix.c").read_text()
SRC=(ROOT/"world_depth_submit.inc").read_text()
MATH=(ROOT/"world_perspective_depth.h").read_text()
INI=(ROOT/"ini_validation.h").read_text()

def test_shared_submission_scope():
    assert '"WorldPerspectiveDepthTrial"' in INI
    assert 'GetPrivateProfileIntA("Debug","WorldPerspectiveDepthTrial",1,ini)==1' in CORE
    assert 'rva==0x00102c72u || rva==0x00103389u' in CORE
    assert 'world_depth_context=saved;' in CORE
    assert 'SpiderMenubg43_RecordIndex((uintptr_t)verts,&idx)' in CORE
    assert '#define original_draw_primitive(...) world_depth_forward(__VA_ARGS__)' in SRC
    assert 'copy[i]=v[i];' in SRC
    assert 'SpiderWorldDepth_Project(v[i].z,n,f,&copy[i].z)' in SRC
    assert 'zen!=D3DZB_TRUE' in SRC
    assert 'v[i].z!=world_depth_context.source[i].z' in SRC
    assert 'IDirect3DDevice7_SetRenderState' not in SRC
    assert 'WORLD-DEPTH: BUFFER bits=' in SRC
    assert 'WORLD-DEPTH: AUDIT depth-enabled indexed draw outside trial' in CORE
    assert 'p=(double)far_z*z/d;' in MATH

def test_perspective_mapping_and_order():
    n,f=0.0362,43.6
    def mapz(l):return f*l/(n+(f-n)*l)
    assert mapz(0)==0 and math.isclose(mapz(1),1)
    ds=[n,0.2,1,10,30,f]
    zs=[mapz((d-n)/(f-n)) for d in ds]
    assert all(a<b for a,b in zip(zs,zs[1:]))
    d0,d1=1.,10.
    mid=2/(1/d0+1/d1)
    assert math.isclose(mapz((mid-n)/(f-n)), (mapz((d0-n)/(f-n))+mapz((d1-n)/(f-n)))/2)


def test_original_hook_structure_preserved():
    body=CORE.split("static HRESULT WINAPI hooked_draw_primitive(",1)[1].split("static HRESULT WINAPI hooked_draw_indexed_primitive(",1)[0]
    assert "draw_primitive_impl(" not in CORE
    assert body.index("ui_transition_native43_handle_draw(")<body.index("WorldDepthContext saved=world_depth_context;")
    assert body.index("verified_hud_canvas=1")<body.index("WorldDepthContext saved=world_depth_context;")
    assert "!native_esc_primitive && !verified_hud_canvas" in body
    assert body.index("world_depth_context=saved;")<body.index("return hr;")


def test_default_pair_and_logging_are_independent():
    start=CORE.split("/* Field-validated generic pair.",1)[1]
    block=start.split("if(world_depth_trial)",1)[0]
    defaults, overrides=block.split("if(debug_log_enabled && have_ini){",1)
    assert "world_depth_trial=1;" in defaults
    assert "world_cutout_trial=1;" in defaults
    assert 'GetPrivateProfileIntA("Debug","WorldPerspectiveDepthTrial",1,ini)==1' in overrides
    assert 'GetPrivateProfileIntA("Debug","WorldCutoutTrial",1,ini)==1' in overrides
    assert "if(!debug_log_enabled || world_depth_format_device==self)return;" in SRC
    assert "if(debug_log_enabled && (++world_depth_applied" in SRC
    cutout=(ROOT/"world_cutout_trial.inc").read_text()
    assert "if(debug_log_enabled && (++world_cutout_uploads" in cutout
    assert "if(debug_log_enabled && (++world_cutout_hits" in cutout
    assert "if(!world_cutout_trial || !source || source!=drawn" in cutout
    assert "if(ok)*result=original_draw_primitive" in cutout


def test_retired_trials_removed_and_native_surface_creation_preserved():
    for key in ("NewYorkShadowTrace","NewYorkShadowDepthTrial","NewYorkShadowLiftTrial","NewYorkShadowInterpolationTrial","WorldDepthPrecisionTrial"):
        assert '"'+key+'"' in INI  # still accept existing user's INIs
        assert '"'+key+'"' not in CORE
    for retired in ("ny_sign_trial_draw","ny_sign_draw_observe","ny_lift_install","world_depth_create_surface","world_depth_precision_trial"):
        assert retired not in CORE
        assert retired not in SRC
    assert "hr=original_surface_create(self,&native,out,outer);" in CORE
    assert "} else hr=original_surface_create(self,desc,out,outer);" in CORE
    assert "if(SUCCEEDED(hr) && out && *out) instrument_d3d_device(*out);" in CORE
    assert "spark_depth_fix_install(log_line,sign_trace);" in CORE
