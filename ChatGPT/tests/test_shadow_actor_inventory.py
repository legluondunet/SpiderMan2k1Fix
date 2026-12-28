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
