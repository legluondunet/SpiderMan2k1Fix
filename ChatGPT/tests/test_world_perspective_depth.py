from pathlib import Path
import math
ROOT=Path(__file__).resolve().parents[2]
CORE=(ROOT/"spiderman2k1fix.c").read_text()
SRC=(ROOT/"world_depth_submit.inc").read_text()
MATH=(ROOT/"world_perspective_depth.h").read_text()
INI=(ROOT/"ini_validation.h").read_text()

def test_shared_submission_scope():
    assert '"WorldPerspectiveDepthTrial"' in INI
    assert 'GetPrivateProfileIntA("Debug","WorldPerspectiveDepthTrial",0,ini)==1' in CORE
    assert 'rva==0x00102c72u || rva==0x00103389u' in CORE
    assert 'world_depth_context=saved;' in CORE
    assert 'ny_sign_interp_trial=0; /* separate A/B' in CORE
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
