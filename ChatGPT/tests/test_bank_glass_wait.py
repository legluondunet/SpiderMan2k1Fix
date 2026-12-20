"""Bank Approach retail dual-clock wait, synthetic tests; no game data."""
import ctypes
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def dispatch_tick(frame_wait, tick_wait, deltas):
    """Model the actual class-402 ordering: initialize on update 0;
    native elapsed helper runs after the script, clears BOTH on expiry;
    dispatch is on the NEXT update. No simulation of player movement."""
    now = 0
    for i, dt in enumerate(deltas):
        if i and frame_wait == 0:
            return now
        if i:
            frame_wait -= 1
        if tick_wait:
            if dt >= tick_wait or frame_wait == 0:
                frame_wait = tick_wait = 0
            else:
                tick_wait -= dt
        now += dt
    raise AssertionError("wait did not finish")


def test_native_and_repaired_cadence():
    assert dispatch_tick(50, 140, [3] * 200) == 141
    assert dispatch_tick(50, 140, [2] * 200) == 102
    assert dispatch_tick(140, 140, [2] * 200) == 140
    assert dispatch_tick(140, 140, [3] * 200) == 141
    # At different nonzero native deltas the fix remains elapsed-bound,
    # rather than imposing a calibrated number of flips at one frame rate.
    for pattern in ([1], [1, 2, 3], [3, 1, 2], [6], [1, 6, 2, 1]):
        tick = dispatch_tick(140, 140, pattern * 300)
        assert 140 <= tick < 140 + max(pattern)


def test_portable_model(tmp_path):
    source = tmp_path / "model.c"
    dll = tmp_path / "model.so"
    source.write_text(
        '#include "bank_glass_wait_model.h"\n'
        'int plan(unsigned f,unsigned t,unsigned m,unsigned *o)'
        '{return spider_bank_glass_wait_plan(f,t,m,o);}\n'
        'int node(unsigned c,unsigned *n,unsigned *o)'
        '{return spider_bank_glass_node(c,n,o);}\n'
    )
    subprocess.run(["cc", "-std=c99", "-Wall", "-Wextra", "-Werror",
                    "-shared", "-fPIC", "-I", str(ROOT), str(source),
                    "-o", str(dll)], check=True)
    m = ctypes.CDLL(str(dll))
    result = ctypes.c_uint32(0)
    ptr = ctypes.byref(result)
    assert m.plan(50, 140, 0, ptr) == 1
    assert result.value == 140
    for f, t, movement in [(49, 140, 0), (50, 139, 0),
                           (50, 140, 1), (50, 100, 0), (140, 140, 0),
                           (0, 140, 0), (50, 0, 0)]:
        result.value = 42
        assert m.plan(f, t, movement, ptr) == 0 and result.value == 42
    node, offset = ctypes.c_uint32(), ctypes.c_uint32()
    assert m.node(181, ctypes.byref(node), ctypes.byref(offset)) == 1
    assert (node.value, offset.value) == (74, 0xe18)
    assert m.node(172, ctypes.byref(node), ctypes.byref(offset)) == 1
    assert (node.value, offset.value) == (71, 0xc54)
    assert m.node(470, ctypes.byref(node), ctypes.byref(offset)) == 0


def test_runtime_scoped_and_functional_without_logging():
    source = (ROOT / "fps_bank_glass_wait.h").read_text()
    timing = (ROOT / "fps_timing_trace.h").read_text()
    assert "hash!=0xcc85ae90u" in source
    assert "fps_bank_glass_u16(body+0x38u)!=402u" in source
    assert "fps_bank_glass_u16(body+0xdeu)!=c->node" in source
    assert source.count("fps_bank_glass_original(p,d,commands);") == 1
    assert "fps_bank_glass_u32(body+0x24cu)!=after.end-8u" in source
    assert "memcmp(&before,&after,sizeof(before))" in source
    assert "if(!fps_timing_script_trial)" in source
    assert "*(volatile uint32_t*)field=replacement;" in source
    assert "field=actor+0x230u;" in source
    assert "fps_timing_sig(0x406208u,bank_wait,sizeof(bank_wait))" in source
    assert "fps_timing_sig(0x404d6eu,elapsed_wait,sizeof(elapsed_wait))" in source
    assert "WriteProcessMemory(" not in source
    assert timing.index("fps_bank_glass_onflip(flip,") < timing.index(
        "/* Functional-only path:")
