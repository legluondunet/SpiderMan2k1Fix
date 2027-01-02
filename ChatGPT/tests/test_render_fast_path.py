"""Static native-queue hot path: read-only, SHA-gated, fallback preserved."""
from pathlib import Path
import shutil
import subprocess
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


def test_s9_only_skips_quad_checks_and_keeps_common_submission():
    assert "render_s9=render_fast_queue_ready && len==1u && s9[0]=='1';" in CORE
    draw=CORE.split("static HRESULT WINAPI hooked_draw_primitive(",1)[1].split(
        "static HRESULT WINAPI hooked_draw_indexed_primitive(",1)[0]
    before,shared=draw.split("world_mapping:",1)
    assert before.index("shadow_hd_probe_draw(")<before.index("render_s9_triangle(")
    fast=before.split("if(fast_triangle){",1)[1].split("goto world_mapping;",1)[0]
    assert "v=verts;" in fast and "return " not in fast
    assert draw.count("maybe_correct_horplus(")==1
    assert shared.index("maybe_correct_horplus(")<shared.index("native_queue_read_u32(")
    assert shared.index("native_queue_read_u32(")<shared.index("shadow_hd_registry_draw(")
    assert shared.index("shadow_hd_registry_draw(")<shared.index("world_cutout_draw(")
    assert shared.index("world_cutout_draw(")<shared.index("original_draw_primitive(")
    assert shared.index("world_depth_context=saved;")<shared.index("return hr;")
    comic=CORE.split("static const void *maybe_correct_native_comic(",1)[1].split(
        "SpiderQuickExitF12_ObserveComicRender(",1)[0]
    assert comic.index("SpiderComicNative_MatchesGeometry(")<comic.index("GetTexture(")
    assert comic.index("GetSurfaceDesc(")<comic.index("SpiderComicNative_IsCandidate(")


def test_s9_triangle_and_comic_filters(tmp_path):
    """Run the actual per-draw gate against changing mappings and queue boundaries."""
    cc=shutil.which("cc") or shutil.which("gcc")
    if not cc:
        import pytest
        pytest.skip("host compiler absent")
    gate=CORE[CORE.index("static inline int render_s9_triangle("):
              CORE.index("static HRESULT WINAPI hooked_draw_primitive(")]
    source=tmp_path/"routing.c"
    source.write_text(r'''
#include <assert.h>
#include <math.h>
#include "menubg_provenance_43.h"
#include "comic_native.h"
typedef uint32_t DWORD;
typedef unsigned D3DPRIMITIVETYPE;
enum { D3DPT_TRIANGLEFAN=6 };
static volatile int menu_upscale_active,gameplay_4x3_active;
static int render_s9;
static int geom_rva(void *p,DWORD *r){*r=(DWORD)(uintptr_t)p;return p!=NULL;}
''' + gate + r'''
int main(void){
  const uintptr_t start=SPIDER_MENUBG43_RECORD_BASE+16u;
  const uintptr_t end=start+SPIDER_MENUBG43_RECORD_CAP*SPIDER_MENUBG43_RECORD_STRIDE;
  void *device=&render_s9;
  void *caller=(void*)0x102c72u;
  const void *src=(const void*)start;
#define TRI(p) render_s9_triangle(device,6,0x144,(const void*)(p),3,caller)
  assert(!TRI(start));
  render_s9=1;
  assert(TRI(start) && TRI(end-SPIDER_MENUBG43_RECORD_STRIDE));
  assert(!TRI(0) && !TRI(start-1) && !TRI(start+1) && !TRI(end));
  assert(!render_s9_triangle(NULL,6,0x144,src,3,caller));
  assert(!render_s9_triangle(device,5,0x144,src,3,caller));
  assert(!render_s9_triangle(device,6,0x142,src,3,caller));
  for(unsigned n=0;n<=128;n++)
    assert(render_s9_triangle(device,6,0x144,src,n,caller)==(n==3u));
  caller=NULL;assert(!TRI(start));
  caller=(void*)0x102c73u;assert(!TRI(start));
  caller=(void*)0x103389u;assert(TRI(start));
  menu_upscale_active=1;assert(!TRI(start));
  menu_upscale_active=0;gameplay_4x3_active=1;assert(!TRI(start));
  gameplay_4x3_active=0;assert(TRI(start));
  SpiderMenuVertex v[4]={{0}};
  v[1].x=v[2].x=1920;v[2].y=v[3].y=1200;
  v[1].u=v[2].u=1;v[2].v=v[3].v=240.f/256.f;
#define GEO() SpiderComicNative_MatchesGeometry(v,4,6,0x144,0x102c72,1920,1200)
#define MATCH(w,h) SpiderComicNative_IsCandidate(v,4,6,0x144,0x102c72,w,h,1920,1200)
  assert(GEO() && MATCH(512,256) && !MATCH(256,256) && !MATCH(512,512));
  v[1].x=v[2].x=1910;assert(!GEO() && !MATCH(512,256));
  v[1].x=v[2].x=1920;v[2].v=1.f;assert(!GEO());
  v[2].v=NAN;assert(!GEO());
  return 0;
}
''',encoding="utf-8")
    exe=tmp_path/"routing"
    subprocess.run([cc,"-std=c11","-O2","-Wall","-Wextra","-Werror",
                    "-I",str(ROOT),str(source),str(ROOT/"comic_native.c"),
                    "-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
