from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
SRC=(ROOT/"ny_sign_draw_trace.inc").read_text()
CORE=(ROOT/"spiderman2k1fix.c").read_text()
INI=(ROOT/"ini_validation.h").read_text()

def test_passive_sign_draw_audit():
    assert '"NewYorkShadowTrace"' in INI
    assert 'GetPrivateProfileIntA("Debug","NewYorkShadowTrace",0,ini)==1' in CORE
    assert CORE.count('if(ny_sign_draw_enabled)ny_sign_draw_observe(')==2
    assert 'ny_sign_rows>=4096u' in SRC and 'ny_sign_frame_rows>=256u' in SRC
    assert 'flip%30!=0' in SRC
    assert 'IDirectDrawSurface7_Release(tex);' in SRC
    assert 'ny_sign_find_surface(ny_sign_keys[i])!=ny_sign_surfaces[i]' in SRC
    assert 'D3DRENDERSTATE_ZBIAS' in SRC and 'D3DRENDERSTATE_ZFUNC' in SRC
    assert 'IDirect3DDevice7_Set' not in SRC.split('static int ny_sign_depth_trial;',1)[0] and 'WriteProcessMemory' not in SRC
    assert '0x1c07871du' in SRC and '0xf21ab2e5u' in SRC
    assert 'shadow_trace_signature(0x004c955bu' in SRC

def test_scoped_depth_trial():
    assert '"NewYorkShadowDepthTrial"' in INI
    assert 'if(ny_sign_draw_enabled && GetPrivateProfileIntA("Debug","NewYorkShadowDepthTrial",0,ini)==1)' in CORE
    assert 'source!=drawn' in SRC and 'rva!=0x00102c72u' in SRC
    assert 'SpiderMenubg43_RecordIndex' in SRC and 'record_count!=count' in SRC
    assert 'ny_sign_find_surface(ny_sign_keys[i])!=material' in SRC
    assert 'DDPF_ALPHAPIXELS' in SRC and 'dwRGBAlphaBitMask' in SRC
    assert 'NY_SET(2u,D3DRENDERSTATE_ALPHAREF,128u)' in SRC
    assert 'NY_SET(8u,D3DRENDERSTATE_ZWRITEENABLE,TRUE)' in SRC
    assert 'NY_RESTORE(8u,D3DRENDERSTATE_ZWRITEENABLE,zw)' in SRC
    assert 'NY_RESTORE(4u,D3DRENDERSTATE_ALPHATESTENABLE,at)' in SRC
    assert 'NY_RESTORE(2u,D3DRENDERSTATE_ALPHAREF,ar)' in SRC
    assert 'NY_RESTORE(1u,D3DRENDERSTATE_ALPHAFUNC,af)' in SRC
    assert 'if(ok){' in SRC and '*result=original_draw_primitive(self,type,fvf,drawn,count,flags);' in SRC
    assert 'NY_SET(1u,D3DRENDERSTATE_ALPHAFUNC,D3DCMP_GREATEREQUAL)' in SRC
    assert 'NY_SET(4u,D3DRENDERSTATE_ALPHATESTENABLE,TRUE)' in SRC
    assert 'ny_sign_depth_trial=0;' in SRC

def test_black_silhouettes_remain_native():
    gate=SRC.split('if(v[0].diffuse==0xff000000u){',1)[1]
    branch=gate.split('if(v[0].diffuse!=0xff74b490u',1)[0]
    assert 'return 0; /* caller performs original draw' in branch
    assert 'SetRenderState' not in branch
    assert 'NY-SIGN-DEPTH: SHADOW-NATIVE' in branch
    assert 'letter-only cutout; black silhouettes native' in CORE

def test_interpolation_is_scoped_and_opt_in():
    assert '"NewYorkShadowInterpolationTrial"' in INI
    assert 'ny_sign_depth_trial && GetPrivateProfileIntA("Debug","NewYorkShadowInterpolationTrial",0,ini)==1' in CORE
    assert 'if(!ny_sign_interp_trial || sizeof(*v)!=28u' in SRC
    assert 'fabsf(v[j].z-(0.0229274f/v[j].rhw-0.0008307f))>0.000002f' in SRC
    assert 'r.z=a->z*ta+b->z*tb;' in SRC
    assert 'r.rhw=sum*0.5f;' in SRC
    assert 'SpiderMenuVertex out[1536]' in SRC
    assert 'D3DPT_TRIANGLELIST,fvf,out,n,flags' in SRC
    assert SRC.count('ny_sign_interp_draw(self,fvf,v,count,flags,material,i,result)')==2

def test_perspective_midpoint_math():
    # z=a/rhw+b, midpoint has linear screen-space reciprocal W.
    a,b=0.0229274,-0.0008307
    w0,w1=0.1,0.5
    z0,z1=a/w0+b,a/w1+b
    reconstructed=(z0*w0+z1*w1)/(w0+w1)
    assert abs(reconstructed-(a/((w0+w1)*0.5)+b))<1e-12
    assert reconstructed<(z0+z1)*0.5
