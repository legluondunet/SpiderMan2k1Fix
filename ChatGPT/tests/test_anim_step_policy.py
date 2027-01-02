from pathlib import Path
import shutil
import subprocess
import pytest

ROOT = Path(__file__).resolve().parents[2]

@pytest.mark.skipif(not shutil.which("gcc"), reason="host C compiler unavailable")
def test_regular_animation_step_policy(tmp_path):
    exe = tmp_path / "anim_step"
    subprocess.run(["gcc", "-std=c99", "-Wall", "-Wextra", "-Werror",
        str(ROOT / "ChatGPT/tests/test_anim_step_policy.c"), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)

def test_scope_and_restore():
    source = (ROOT / "fps_logic_loop_trace.h").read_text()
    observer = source.split("static void fps_anim_observe(", 1)[1].split("#define FPS_ANIM_WRAPPER", 1)[0]
    update = source.split("static int fps_fixed_update(void)", 1)[1].split("static void fps_logic_update_impl", 1)[0]
    assert "eligible=fps_anim_step_trial && !phase" in observer
    assert "override=eligible && fps_anim_step_trial==2u" in observer
    write = observer.index("if(override)*(volatile uint32_t *)(p+0x80)=2u")
    native = observer.index("fps_anim_original(obj,edx);", write)
    restore = observer.index("*(volatile uint32_t *)(p+0x80)=dt", native)
    assert write < native < restore < observer.index("if(!watch)return;", restore)
    assert update.index("fps_anim_step_candidate(") < update.index("fps_logic_update_original();") < update.index("fps_anim_step_ticks=0;")
