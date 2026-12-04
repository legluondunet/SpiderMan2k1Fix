"""Run the portable arena validator against synthetic buffers when a host C compiler is available."""
import os
import shutil
import subprocess
from pathlib import Path
import pytest

ROOT=Path(__file__).resolve().parents[2]

def test_native_arena_validator(tmp_path):
    cc=shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if cc is None:
        pytest.skip("No host C compiler")
    exe=tmp_path/("arena-test.exe" if os.name=="nt" else "arena-test")
    subprocess.run([cc,"-std=c99","-Wall","-Wextra","-Werror","-I",str(ROOT),
                    str(ROOT/"ChatGPT/tests/savestate_arena_test.c"),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
