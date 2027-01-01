"""Static native-queue hot path: read-only, SHA-gated, fallback preserved."""
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
CORE=(ROOT/"spiderman2k1fix.c").read_text()
SHADOW=(ROOT/"shadow_material_trial.inc").read_text()
CUTOUT=(ROOT/"world_cutout_trial.inc").read_text()
INI=(ROOT/"ini_validation.h").read_text()


def test_authenticated_init_and_debug_ab():
    assert CORE.index("if (!supported_exe())") < CORE.index("if(fast)render_fast_init(base);")
    assert '"RenderFastPath"' in INI
    assert 'int fast=1;' in CORE
    assert 'if(debug_log_enabled && spider_path_ini_a(render_ini,sizeof(render_ini)))' in CORE
    assert 'GetPrivateProfileIntA("Debug","RenderFastPath",1,render_ini)==1' in CORE
    block=CORE.split("static void render_fast_init(BYTE *base) {",1)[1].split("static inline int native_queue_read_u32",1)[0]
    for guard in ("SPIDER_MENUBG43_RECORD_BASE","SPIDER_MENUBG43_RECORD_CAP*SPIDER_MENUBG43_RECORD_STRIDE",
                  "end-(uintptr_t)base>render_fast_image_size","mi.State!=MEM_COMMIT",
                  "mi.Type!=MEM_IMAGE","mi.AllocationBase!=(void*)base","mi.Protect&PAGE_GUARD",
                  "PAGE_READWRITE","PAGE_WRITECOPY","region_end<=cursor"):
        assert guard in block
    assert block.index("while(cursor<end)") < block.index("render_fast_queue_ready=1;")
    assert "VirtualProtect(" not in block


def test_live_bounded_queue_reads_and_original_fallback():
    block=CORE.split("static inline int native_queue_read_u32(",1)[1].split("static int geom_rva(",1)[0]
    assert "(back!=4u && back!=12u)" in block
    assert "!SpiderMenubg43_RecordIndex(source,&idx)" in block
    assert "if(!render_fast_queue_ready)" in block
    assert "return spark_depth_read(source-back,out,sizeof(*out));" in block
    assert "memcpy(out,(const void*)(source-back),sizeof(*out));" in block
    assert "native_queue_read_u32((uintptr_t)verts,4u,&record_count) && record_count==count" in CORE
    assert "native_queue_read_u32((uintptr_t)source,12u,&material)" in CUTOUT
    draw=SHADOW.split("static int shadow_hd_registry_draw(",1)[1]
    assert "native_queue_read_u32((uintptr_t)source,12u,&material)" in draw
    assert "native_queue_read_u32((uintptr_t)source,4u,&record_count)" in draw
    assert "shadow_hd_registry_surface(flip)" in draw
    assert "IDirect3DDevice7_GetTexture(device,0,&tex)" in draw


def test_rva_cache_preserves_bounds_and_original_fallback():
    block=CORE.split("static int geom_rva(void *ret,DWORD *rva) {",1)[1].split("/* The title and the companion",1)[0]
    assert "addr<base || addr-base>=render_fast_image_size" in block
    assert block.index("if(base && render_fast_image_size)") < block.index("GetModuleHandleA(NULL)")
    assert "nt->Signature!=IMAGE_NT_SIGNATURE || addr<base || addr-base>=nt->OptionalHeader.SizeOfImage" in block


def test_s3_early_exit_only_for_other_live_materials():
    draw=SHADOW.split("static int shadow_hd_registry_draw(",1)[1]
    early,normal=draw.split("if(!shadow_hd_registry_ready",1)
    for check in ("shadow_atlas_s3 && shadow_hd_enabled && render_fast_queue_ready",
                  "shadow_hd_registry_thread==GetCurrentThreadId()",
                  "shadow_hd_registry_flip==__atomic_load_n(&flip_count,__ATOMIC_SEQ_CST)",
                  "shadow_hd_registry.surface &&",
                  "native_queue_read_u32((uintptr_t)source,12u,&material)",
                  "material!=shadow_hd_registry.surface"):
        assert check in early
    assert "return 0;" in early and "return 1;" not in early
    for check in ("SpiderMenubg43_RecordIndex", "native_queue_read_u32((uintptr_t)source,12u,&material)",
                  "native_queue_read_u32((uintptr_t)source,4u,&record_count)",
                  "named=shadow_hd_registry_surface(flip)", "SpiderShadowDraw_Eligible",
                  "IDirect3DDevice7_GetTexture(device,0,&tex)", "(uintptr_t)tex==(uintptr_t)named"):
        assert check in normal
