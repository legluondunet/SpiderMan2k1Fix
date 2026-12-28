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


def test_blackcat_gate_preserves_body_clock_signatures():
    """Both hooks may be installed in either order (regression in build 538)."""
    import re
    blackcat=(ROOT/"shadow_actor_blackcat.inc").read_text()
    objects=(ROOT/"fps_object_timing_trace.h").read_text()
    ctx=re.search(r"BYTE original\[\]=\{([^}]+)\}",blackcat)
    assert ctx
    native=bytes(int(v,16) for v in ctx[1].split(","))
    preflight=int(re.search(r"shadow_trace_signature\((0x[0-9a-f]+)u,original",blackcat)[1],16)
    offset=int(re.search(r"shadow_gate_offset=(\d+)",blackcat)[1])
    patch=int(re.search(r"\*site=\(void\*\)\(uintptr_t\)(0x[0-9a-f]+)u",blackcat)[1],16)
    assert patch==preflight+offset
    assert native[:offset]==bytes.fromhex("f6 46 46 08")
    assert "BYTE patch[sizeof(original)-shadow_gate_offset]" in blackcat
    assert "memcpy(site,original+shadow_gate_offset,sizeof(patch))" in blackcat
    end=patch+len(native)-offset
    assert native[offset]==0x75 and end==0x461140
    calls=re.search(r"fps_obj_site\[FPS_OBJ_SITES\]=\{([^}]+)\}",objects)[1]
    sites=[int(n.strip().rstrip("u"),16) for n in calls.split(",")]
    windows=re.search(r"fps_obj_context\[FPS_OBJ_SITES\]\[32\]=\{(.*?)\};",objects,re.S)[1]
    for call,raw in zip(sites,re.findall(r"\{([^}]+)\}",windows),strict=True):
        window=bytes(int(n,16) for n in raw.split(","))
        assert len(window)==32
        assert end<=call-16 or patch>=call-16+len(window)
        # Reverse order: the Black Cat preflight does not include any
        # of the five native CALLs altered by the body-clock installer.
        assert call+5<=preflight or call>=preflight+len(native)


def test_unsplit_route_rejects_non_body_before_receiver_access():
    mesh=(ROOT/"shadow_actor_mesh.inc").read_text()
    gate=mesh.index("cls!=0x53bc5cu")
    assert gate<mesh.index("shadow_trace_read(owner,body,body_size)")
    assert gate<mesh.index("spider_shadow_u32(body+0xcc)")
