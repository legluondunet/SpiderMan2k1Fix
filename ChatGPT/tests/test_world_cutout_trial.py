from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
SRC=(ROOT/"world_cutout_trial.inc").read_text()
CORE=(ROOT/"spiderman2k1fix.c").read_text()
INI=(ROOT/"ini_validation.h").read_text()
def test_upload_and_draw_guards():
    assert '"WorldCutoutTrial"' in INI
    assert 'debug_log_enabled && spider_path_ini_a(ini,sizeof(ini)) &&\n       GetPrivateProfileIntA("Debug","WorldCutoutTrial",0,ini)==1' in CORE
    for guard in ['rva!=0x0010fea7u','flags!=DDBLT_WAIT','DDSCAPS_SYSTEMMEMORY','DDLOCK_READONLY|DDLOCK_WAIT','mask!=0xf000u','(total-zero-full)*5u<=total','world_cutout_invalidate(dest);','source!=drawn','world_depth_context.source!=v','world_depth_context.rva!=0x00102c72u','!(v[0].diffuse&0xffffffu)','entry->surface!=material || !entry->eligible','(uintptr_t)tex!=material','WC_SET(2u,D3DRENDERSTATE_ALPHAREF,128u)','WC_SET(8u,D3DRENDERSTATE_ZWRITEENABLE,TRUE)','WC_RESTORE(8u,D3DRENDERSTATE_ZWRITEENABLE,zw)','WC_RESTORE(4u,D3DRENDERSTATE_ALPHATESTENABLE,at)','WC_RESTORE(2u,D3DRENDERSTATE_ALPHAREF,ar)','WC_RESTORE(1u,D3DRENDERSTATE_ALPHAFUNC,af)']:
        assert guard in SRC
    assert 'world_cutout_invalidate(*out);' in CORE
    assert 'if(SUCCEEDED(hr) && !(flags&DDLOCK_READONLY))world_cutout_invalidate(self);' in CORE
    assert 'ny_sign_keys' not in SRC and 'L1A1' not in SRC
def test_classification_examples():
    def cutout(zero,full,total):
        return total and zero+full<=total and zero>=(total+99)//100 and full>=(total+99)//100 and (total-zero-full)*5<=total
    assert cutout(7000,2600,10000)
    assert not cutout(0,10000,10000)
    assert not cutout(5000,0,10000)
    assert not cutout(3000,3000,10000)


def test_cutout_lock_hook_is_independent_of_f9():
    body=CORE.split("static void instrument_surface(IDirectDrawSurface7 *surface) {",1)[1]
    block=body.split("if(world_cutout_trial) {",1)[1].split("\n    }",1)[0]
    assert "original_surface_lock=(SurfaceLockFn)vtable[25];" in block
    assert "patched_surface_vtable[25]=(void *)hooked_f9_surface_lock;" in block
    assert "patched_surface_vtable[17]" not in block
    assert "patched_surface_vtable[32]" not in block
    assert "InterlockedCompareExchange(&f9_backbuffer_fix_enabled,0,0)==1) {" in body


def test_field_alpha_histograms_and_boundary():
    # Build 470, log 10e0183 lines 602–608; all seven were excluded at 5%.
    def cutout(zero, full, total):
        return total and zero+full<=total and zero>=(total+99)//100 and full>=(total+99)//100 and (total-zero-full)*5<=total
    for zero, full in [(8555,4965),(8395,5384),(9174,4830),(11547,3506),(6567,6658),(8039,5429),(7123,6124)]:
        assert cutout(zero,full,16384)
    assert cutout(4000,4000,10000)
    assert not cutout(3999,4000,10000)
    assert not cutout(0,8000,10000)
    assert not cutout(8000,0,10000)


def test_cutout_can_use_native_depth_without_remap():
    depth=(ROOT/"world_depth_submit.inc").read_text()
    context=CORE.split("WorldDepthContext saved=world_depth_context;",1)[1].split("if(!native_esc_primitive && verified_hud_canvas",1)[0]
    assert "if(world_depth_trial || world_cutout_trial){" in context
    assert "SpiderMenubg43_RecordIndex((uintptr_t)verts,&idx)" in context
    assert 'world_depth_trial && GetPrivateProfileIntA("Debug","WorldCutoutTrial",0,ini)' not in CORE
    assert "native depth unchanged" in CORE
    assert "if(!world_depth_trial)world_depth_format(self);" in SRC
    assert depth.index("if(!world_depth_trial ||") < depth.index("copy[i]=v[i];")
    assert "return original_draw_primitive(self,type,fvf,verts,count,flags);" in depth.split("copy[i]=v[i];",1)[0]
