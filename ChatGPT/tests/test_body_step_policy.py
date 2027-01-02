from pathlib import Path
import shutil
import subprocess
import pytest

ROOT = Path(__file__).resolve().parents[2]

@pytest.mark.skipif(not shutil.which("gcc"), reason="host C compiler unavailable")
def test_body_step_policy(tmp_path):
    exe = tmp_path / "body_step"
    subprocess.run(["gcc", "-std=c99", "-Wall", "-Wextra", "-Werror",
        str(ROOT / "ChatGPT/tests/test_body_step_policy.c"), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)

def test_body_step_scope():
    source = (ROOT / "fps_object_timing_trace.h").read_text()
    dispatch = source.split("static void fps_obj_dispatch(", 1)[1].split("#define FPS_OBJ_WRAPPER", 1)[0]
    logic = (ROOT / "fps_logic_loop_trace.h").read_text()
    update = logic.split("static int fps_fixed_update(void)", 1)[1].split("static void fps_logic_update_impl", 1)[0]
    assert dispatch.index("fps_obj_observe(site,obj,edx);", dispatch.index("tick=fps_obj_clock()")) < dispatch.index("fps_body_step_verified(") < dispatch.index("*(volatile uint32_t*)(p+0x80u)=2u;")
    assert "(site!=0u && site!=2u)" in dispatch
    assert "fps_body_step_mode==2u" in dispatch
    assert "p+0x7cu)=" not in dispatch and "p+0x84u)=" not in dispatch
    assert update.index("fps_body_step_candidate=fps_body_step_mode?") < update.index("fps_logic_update_original();") < update.index("fps_body_step_candidate=0;")
    assert "fps_anim_step_trial=0; /* mutually exclusive with test K */" in update
