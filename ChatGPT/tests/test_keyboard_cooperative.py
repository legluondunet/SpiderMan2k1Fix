from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]

def test_exact_keyboard_only_patch():
    s = (ROOT / "keyboard_cooperative.h").read_text()
    core = (ROOT / "spiderman2k1fix.c").read_text()
    sig = re.search(r"static const BYTE signature\[\]=\{(.*?)\};", s, re.S)
    code = bytes(int(x,16) for x in re.findall(r"0x[0-9a-f]+",sig.group(1)))
    assert code[16:22] == bytes.fromhex("83 e0 0f 83 c0 06")
    assert 0x1015d3 + 18 == 0x1015e5
    assert "imm=base+0x1015e5u" in s
    assert "memcmp(base+0x101590u,owner,sizeof(owner))" in s
    assert "memcmp(base+0x1015d3u,signature,sizeof(signature))" in s
    assert "memcmp(base+0x10a572u,caller,sizeof(caller))" in s
    assert "base+0x2b7a5cu" in s
    assert "VirtualProtect(imm,1,PAGE_EXECUTE_READWRITE,&old)" in s
    assert "*imm=0;" in s and "*imm=0x0f;" in s
    assert "FlushInstructionCache(GetCurrentProcess(),imm,1)" in s
    assert "VirtualProtect(imm,1,old,&ignored)" in s
    startup=core.split("static DWORD initialize_body(LPVOID unused) {",1)[1]
    assert startup.index("if (!supported_exe())") < startup.index("SpiderKeyboardCooperative_Install(log_line);")
    for arg in (0,1,2,0xffffffff):
        mask = 0xffffffff if arg else 0
        assert (mask & 0x0f)+6 == (0x15 if arg else 6)
        assert (mask & 0)+6 == 6
    for api in ("SetWindowsHookEx(", "SetWindowLongPtr(", "SendInput(", "RegisterHotKey(", "WriteProcessMemory("):
        assert api not in s
