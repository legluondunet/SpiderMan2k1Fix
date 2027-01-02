from pathlib import Path
import shutil
import subprocess
import pytest

ROOT=Path(__file__).resolve().parents[2]

@pytest.mark.skipif(not shutil.which("gcc"),reason="host C compiler unavailable")
def test_shadow_actor_inventory_synthetic(tmp_path):
    exe=tmp_path/"inventory"
    subprocess.run(["gcc","-std=c99","-Wall","-Wextra","-Werror",
        str(ROOT/"ChatGPT/tests/test_shadow_actor_inventory.c"),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)

def test_actor_inventory_is_opt_in_passive():
    runtime=(ROOT/"shadow_actor_inventory.inc").read_text()
    hd=(ROOT/"shadow_hd_trial.inc").read_text()
    assert "SPIDERMAN2K1FIX_SHADOW_ACTOR_TRACE" in runtime
    assert "if(!debug_log_enabled)return;" in runtime
    assert "SPIDERMAN2K1FIX_SHADOW_PROJECTION_TRACE" in runtime
    assert "shadow_actor_inventory_count>=120u" in runtime
    assert "next_flip%60!=0" in runtime
    assert "shadow_hd_registry_flip!=next_flip-1" in runtime
    assert runtime.count("shadow_trace_signature(")==4
    for forbidden in ("VirtualProtect(", "WriteProcessMemory(", "SetTexture(", "DrawPrimitive(", "CreateSurface("):
        assert forbidden not in runtime
    assert hd.index("shadow_actor_inventory_frame(next_flip);") < hd.index("shadow_hd_frame_candidates=shadow_hd_frame_draws=shadow_hd_frame_fallback=0;")

@pytest.mark.skipif(not shutil.which("gcc"),reason="host C compiler unavailable")
def test_shadow_actor_mesh_dispatch_synthetic(tmp_path):
    exe=tmp_path/"mesh"
    subprocess.run(["gcc","-std=gnu11","-Wall","-Wextra","-Werror",
        str(ROOT/"ChatGPT/tests/test_shadow_actor_mesh.c"),"-lm","-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)

@pytest.mark.skipif(not shutil.which("gcc"),reason="host C compiler unavailable")
def test_shadow_actor_projection_synthetic(tmp_path):
    exe=tmp_path/"projection"
    subprocess.run(["gcc","-std=gnu11","-Wall","-Wextra","-Werror",
        str(ROOT/"ChatGPT/tests/test_shadow_actor_projection.c"),"-lm","-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)

def test_whole_body_signature_windows_fit_native_reader():
    import re
    mesh=(ROOT/"shadow_actor_mesh.inc").read_text()
    direct=mesh.split("static int shadow_mesh_install_direct(void)",1)[1]
    ctx=re.search(r"BYTE ctx\[\]=\{([^}]+)\}",direct)
    assert ctx
    original=bytes(int(v,16) for v in ctx[1].split(","))
    assert len(original)==39
    assert len(original[:19])<=32 and len(original[19:])<=32
    assert "shadow_trace_signature(0x474718u,ctx,19u)" in direct
    assert "shadow_trace_signature(0x47472bu,ctx+19u,sizeof(ctx)-19u)" in direct
    assert original[12]==original[31]==0xe8


def test_blackcat_native_shadow_replaces_original_without_body_hook():
    """No second receiver or modification of body-clock preflight (538/539)."""
    blackcat=(ROOT/"shadow_actor_blackcat.inc").read_text()
    mesh=(ROOT/"shadow_actor_mesh.inc").read_text()
    visual=(ROOT/"shadow_actor_visual.inc").read_text()
    inventory=(ROOT/"shadow_actor_inventory.h").read_text()
    assert "shadow_blackcat_install" not in mesh
    assert "shadow_blackcat_update" not in blackcat
    for forbidden in ("VirtualProtect(", "WriteProcessMemory(", "0x461136", "0x4605a0", "0x4e6840", "CALL"):
        assert forbidden not in blackcat
    for addr in ("0x4139cau","0x413a3au","0x414f36u","0x414f73u","0x413ad5u"):
        assert f"shadow_trace_signature({addr}," in blackcat
    assert "read(owner+0x33cu,out,4)" in inventory
    assert "spider_shadow_resolve_receivers(shadow_mesh_read,owner,body,shadow_blackcat_native_verified,receivers)" in mesh
    assert "spider_shadow_resolve_receivers(shadow_mesh_read,a->owner,body,shadow_blackcat_native_verified,live)" in visual


def test_unsplit_route_rejects_non_body_before_receiver_access():
    mesh=(ROOT/"shadow_actor_mesh.inc").read_text()
    gate=mesh.index("cls!=0x53bc5cu")
    assert gate<mesh.index("shadow_trace_read(owner,body,body_size)")
    assert gate<mesh.index("spider_shadow_resolve_receivers(shadow_mesh_read,owner,body")

def test_visual_mode_independent_of_log():
    runtime=(ROOT/"shadow_actor_inventory.inc").read_text()
    assert runtime.index('GetEnvironmentVariableA("SPIDERMAN2K1FIX_SHADOW_SILHOUETTES"') < runtime.index("if(!visual){")
    assert runtime.index("if(!visual){") < runtime.index("if(!debug_log_enabled)return;")
    assert "if(!debug_log_enabled || shadow_actor_inventory_mode!=1" in runtime
    visual=(ROOT/"shadow_actor_visual.inc").read_text()
    assert "if(!debug_log_enabled || shadow_visual_flip!=next_flip-1)return;" in visual
    mesh=(ROOT/"shadow_actor_mesh.inc").read_text()
    assert "shadow_trace_read(material,header,material_size)" in mesh
    assert "face_stream=header[1];prepared_nv=header[4];" in mesh

@pytest.mark.skipif(not shutil.which("gcc"),reason="host C compiler unavailable")
def test_shadow_actor_upload_rect(tmp_path):
    exe=tmp_path/"upload"
    subprocess.run(["gcc","-std=gnu11","-Wall","-Wextra","-Werror",
        str(ROOT/"ChatGPT/tests/test_shadow_actor_upload.c"),"-lm","-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)

def test_shadow_actor_partial_lock_fallback():
    visual=(ROOT/"shadow_actor_visual.inc").read_text()
    assert "IDirectDrawSurface7_Lock(slot->texture,region" in visual
    assert "IDirectDrawSurface7_Unlock(slot->texture,region)" in visual
    assert "plan=SA_UPLOAD_FULL;dirty=(SAUploadRect){0,0,SA_MASK_SIZE,SA_MASK_SIZE}" in visual
    assert "slot->alpha_rgb==shadow_hd_rgb8" in visual
    assert "SPIDERMAN2K1FIX_SHADOW_UPLOAD" in visual

@pytest.mark.skipif(not shutil.which("gcc"),reason="host C compiler unavailable")
@pytest.mark.parametrize("name", ["overdraw","atlas","batch","reuse","log"])
def test_shadow_s1_synthetic(tmp_path,name):
    exe=tmp_path/name
    subprocess.run(["gcc","-std=gnu11","-O2","-Wall","-Wextra","-Werror",
        str(ROOT/f"ChatGPT/tests/test_shadow_actor_{name}.c"),"-lm","-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
