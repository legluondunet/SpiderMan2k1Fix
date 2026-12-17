from pathlib import Path
import re
ROOT=Path(__file__).resolve().parents[2]
SRC=(ROOT/"ny_sign_geometry_trial.h").read_text()
CORE=(ROOT/"spiderman2k1fix.c").read_text()
INI=(ROOT/"ini_validation.h").read_text()

def test_geometry_trial_guarded_and_opt_in():
    assert '"NewYorkShadowLiftTrial"' in INI
    assert 'ny_sign_draw_enabled && GetPrivateProfileIntA("Debug","NewYorkShadowLiftTrial",0,ini)==1' in CORE
    assert '0x4cadddu' in SRC and '0xe8,0x7e,0xec,0xff,0xff' in SRC
    assert 'ny_lift_hash(block,sizeof(block))!=0x42221fe9u' in SRC
    assert 'memcmp(o,object51,sizeof(o))' in SRC
    assert 'offsets[0]!=0xd5dcu || offsets[1]!=0xd9d4u' in SRC
    assert 'ny_lift_writable(model+28u,sizeof(vertices))' in SRC
    assert 'if(z!=-88)' in SRC and 'z=-96;' in SRC
    assert 'memcpy((void*)(model+28u),vertices,sizeof(vertices));' in SRC
    assert SRC.count('((NYProcessPSXFn)(uintptr_t)0x4c9a60u)(region);')==1
    assert SRC.index('ny_lift_before_process(region);')<SRC.index('((NYProcessPSXFn)(uintptr_t)0x4c9a60u)(region);')
    ids=re.search(r'shadow_vertices\[\]=\{([^}]+)\}',SRC).group(1)
    assert [int(x) for x in ids.split(',')]==[4,5,6,7,12,13,14,15,20,21,22,23,28,29,30,31,32,33,34,35,40,41,42,43,48,49,50,51]
    assert 'SetRenderState' not in SRC
