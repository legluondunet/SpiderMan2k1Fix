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
    assert 'IDirect3DDevice7_Set' not in SRC and 'WriteProcessMemory' not in SRC
    assert '0x1c07871du' in SRC and '0xf21ab2e5u' in SRC
    assert 'shadow_trace_signature(0x004c955bu' in SRC
