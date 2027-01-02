from pathlib import Path
import shutil
import subprocess
import pytest

ROOT = Path(__file__).resolve().parents[2]

@pytest.mark.skipif(not shutil.which("gcc"), reason="host C compiler unavailable")
def test_presented_fps_rates(tmp_path):
    exe = tmp_path / "fps"
    subprocess.run(["gcc", "-std=c99", "-Wall", "-Wextra", "-Werror",
        str(ROOT / "ChatGPT/tests/test_fps_counter.c"), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)

def test_counter_is_optional_and_on_completed_presentations():
    game = (ROOT / "spiderman2k1fix.c").read_text()
    overlay = (ROOT / "fps_counter_display.inc").read_text()
    assert 'GetPrivateProfileIntA("Display","ShowFPS",0,escape_ini)==1' in game
    assert "fps_visible && SUCCEEDED(hr)" in game
    assert "IDirectDrawSurface7_GetDC(spider_fps_surface" in overlay
    assert "IDirectDrawSurface7_GetDC(back" not in overlay
    assert "original_blt(back,&dst,spider_fps_surface" in overlay
    assert '"ShowFPS"' in (ROOT / "ini_validation.h").read_text()
