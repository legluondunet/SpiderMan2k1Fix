from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
SRC=(ROOT/"world_cutout_trial.inc").read_text()
CORE=(ROOT/"spiderman2k1fix.c").read_text()
INI=(ROOT/"ini_validation.h").read_text()
def test_upload_and_draw_guards():
    assert '"WorldCutoutTrial"' in INI
    assert 'world_depth_trial && GetPrivateProfileIntA("Debug","WorldCutoutTrial",0,ini)==1' in CORE
    for guard in ['rva!=0x0010fea7u','flags!=DDBLT_WAIT','DDSCAPS_SYSTEMMEMORY','DDLOCK_READONLY|DDLOCK_WAIT','mask!=0xf000u','(total-zero-full)*20u<=total','world_cutout_invalidate(dest);','source!=drawn','world_depth_context.source!=v','world_depth_context.rva!=0x00102c72u','!(v[0].diffuse&0xffffffu)','entry->surface!=material || !entry->eligible','(uintptr_t)tex!=material','WC_SET(2u,D3DRENDERSTATE_ALPHAREF,128u)','WC_SET(8u,D3DRENDERSTATE_ZWRITEENABLE,TRUE)','WC_RESTORE(8u,D3DRENDERSTATE_ZWRITEENABLE,zw)','WC_RESTORE(4u,D3DRENDERSTATE_ALPHATESTENABLE,at)','WC_RESTORE(2u,D3DRENDERSTATE_ALPHAREF,ar)','WC_RESTORE(1u,D3DRENDERSTATE_ALPHAFUNC,af)']:
        assert guard in SRC
    assert 'world_cutout_invalidate(*out);' in CORE
    assert 'if(SUCCEEDED(hr) && !(flags&DDLOCK_READONLY))world_cutout_invalidate(self);' in CORE
    assert 'ny_sign_keys' not in SRC and 'L1A1' not in SRC
def test_classification_examples():
    def cutout(zero,full,total):
        return total and zero+full<=total and zero>=(total+99)//100 and full>=(total+99)//100 and (total-zero-full)*20<=total
    assert cutout(7000,2600,10000)
    assert not cutout(0,10000,10000)
    assert not cutout(5000,0,10000)
    assert not cutout(3000,3000,10000)
