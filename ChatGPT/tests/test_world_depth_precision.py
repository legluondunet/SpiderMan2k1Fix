from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
SRC=(ROOT/"world_depth_precision.inc").read_text()
CORE=(ROOT/"spiderman2k1fix.c").read_text()
INI=(ROOT/"ini_validation.h").read_text()

def test_precision_trial_scope_and_fallback():
    assert '"WorldDepthPrecisionTrial"' in INI
    assert 'world_depth_trial && GetPrivateProfileIntA("Debug","WorldDepthPrecisionTrial",0,ini)==1' in CORE
    assert 'world_depth_device_class=*clsid;world_depth_device_class_known=1;' in CORE
    assert 'IDirect3D7_EnumZBufferFormats(d3d,&world_depth_device_class' in SRC
    assert 'InterlockedCompareExchange(&menu_upscale_active,0,0)!=0' in SRC
    assert 'world_depth_mask_bits(desc->ddpfPixelFormat.dwZBitMask)!=16u' in SRC
    assert '(bits==24u || bits==32u) && bits>choice->bits' in SRC
    assert 'request=*desc;request.ddpfPixelFormat=choice.best;' in SRC
    assert 'world_depth_mask_bits(actual.dwZBitMask)>=24u' in SRC
    assert 'IDirectDrawSurface7_Release(candidate)' in SRC
    assert SRC.count('return original_surface_create(self,desc,out,outer);')>=4
    assert 'WORLD-DEPTH-PRECISION: CREATED' in SRC
    assert 'hr=world_depth_create_surface(self,&native,out,outer);' in CORE

def test_perspective_quantization_at_distance():
    n,f,d=10.,12048.,5000.
    z=lambda d: f*(d-n)/((f-n)*d)
    delta=z(d+1)-z(d)
    assert delta*65535<1
    assert delta*16777215>1
