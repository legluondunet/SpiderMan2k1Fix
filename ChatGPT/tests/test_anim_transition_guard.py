from pathlib import Path
import shutil
import subprocess
import pytest

ROOT = Path(__file__).resolve().parents[2]

@pytest.mark.skipif(not shutil.which("gcc"), reason="host C compiler unavailable")
def test_animation_transition_pair_policy(tmp_path):
    exe = tmp_path / "transition"
    subprocess.run(["gcc", "-std=c99", "-Wall", "-Wextra", "-Werror",
        str(ROOT / "ChatGPT/tests/test_anim_transition_guard.c"), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)

def test_transition_keeps_root_and_bones_together():
    source = (ROOT / "fps_logic_loop_trace.h").read_text()
    body = source.split("static void __cdecl fps_interp_body_hook(", 1)[1].split("static void fps_interp_report_one(", 1)[0]
    bones = source.split("static void *__cdecl fps_bone_hook(", 1)[1].split("static void fps_bone_reset(", 1)[0]
    assert 'memcpy(&p->anim_clip,data+0x12a,2)' in source
    assert 'GetEnvironmentVariableA("SPIDERMAN2K1FIX_ANIM_TRANSITION_GUARD"' in source
    assert body.index("fps_interp_sample(h,s,") < body.index("transition=fps_anim_transition_native_pair(")
    assert body.index("if(transition){") < body.index("}else if(fps_interp_pair_ready") < body.index("fps_interp_apply_body(actor,&draw)")
    assert body.index("fps_bone_scope.transition=transition;") < body.index("fps_interp_body_original(actor,flags);", body.index("fps_bone_scope.transition=transition;"))
    guard = bones.split("if(fps_bone_scope.transition){", 1)[1].split("if(!fps_bone_sample(", 1)[0]
    assert "fps_bone_seed(h,&id,fps_interp_frame,pose);" in guard
    assert "return native;" in guard
    assert "fps_bone_midpoint" not in guard
