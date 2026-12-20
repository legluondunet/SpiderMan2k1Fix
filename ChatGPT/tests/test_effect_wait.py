"""Common class-402 dual-clock repair, using synthetic data only."""
import errno
import platform
import shutil
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def dispatch_tick(frames, ticks, deltas, fixed=False):
    """Native ordering: initialize on update 0, debit elapsed, then
    dispatch next command on the first update with a cleared frame latch."""
    elapsed = 0
    for i, dt in enumerate(deltas):
        if i and frames == 0:
            return elapsed
        if i and not (fixed and frames > 0 and ticks > 0):
            frames -= 1
        if ticks:
            if dt >= ticks or frames == 0:
                frames = ticks = 0
            else:
                ticks -= dt
        elapsed += dt
    raise AssertionError("wait did not finish")


def test_reference_cadence():
    def rounded(t, step):
        return ((t + step - 1) // step) * step

    for f in range(1, 32768):
        for extra in (0, 40):
            a = 2 * f + extra
            native_20 = min(3 * (f + 1), rounded(a, 3))
            target = min(a, 3 * (f + 1))
            fixed_30 = rounded(target, 2)
            assert abs(native_20 - fixed_30) <= 2
            assert target <= a
    assert dispatch_tick(50, 140, [3] * 200) == 141
    assert dispatch_tick(50, 140, [2] * 200) == 102
    assert dispatch_tick(50, 140, [2] * 200, True) == 140
    assert dispatch_tick(1, 42, [3] * 10) == 6
    assert dispatch_tick(1, 6, [2] * 10, True) == 6
    for f in (1, 2, 7, 37, 38, 50, 140, 300):
        for extra in (0, 40):
            target = min(2 * f + extra, 3 * (f + 1))
            for pattern in ([0, 0, 0, 2], [1], [1, 2, 3], [3, 1, 2], [6]):
                result = dispatch_tick(f, target, pattern * (target + 10), True)
                assert target <= result < target + max(pattern)
    # Zero-delta updates cannot exhaust a stationary frame latch.
    assert dispatch_tick(1, 2, [0] * 500 + [2, 2], True) == 2



def test_cap_policy(tmp_path):
    """Compile and exhaustively exercise the production cap predicate."""
    source = tmp_path / "policy.c"
    binary = tmp_path / "policy"
    source.write_text(r'''#include "effect_wait_policy.h"
int main(void){
    unsigned n;
    for(n=0;n<=300;n++){
        int expected=n==0 || (n>=21 && n<=240);
        if(spider_effect_wait_requested(n)!=expected)return 1;
    }
    if(spider_effect_wait_requested(~0u))return 2;
    return 0;
}
''')
    subprocess.run(["cc", "-std=c99", "-Wall", "-Wextra", "-Werror",
                    "-I", str(ROOT), str(source), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)


def test_higher_caps_and_native_twenty():
    # Simulate the native 60Hz tick clock, including repeated zero-delta
    # updates at refresh rates higher than 60. The dispatch time remains
    # bounded by one native update of quantization, independent of FPS.
    for fps in range(21, 241):
        pattern = [((i+1)*60)//fps - (i*60)//fps for i in range(fps)]
        for frames, auxiliary in ((1, 2), (1, 42), (10, 60), (50, 140),
                                 (140, 320), (300, 640)):
            target = min(auxiliary, 3*(frames+1))
            result = dispatch_tick(frames, target, pattern * ((target + 59)//60 + 2), True)
            assert target <= result < target + max(pattern), (fps, frames, result)
    assert dispatch_tick(50, 140, [1] * 200) == 51  # native 60 FPS
    assert dispatch_tick(50, 140, [1] * 200, True) == 140
    assert dispatch_tick(50, 140, [0, 1] * 200, True) == 140
    assert dispatch_tick(50, 140, [0, 0, 0, 1] * 200, True) == 140
    assert dispatch_tick(50, 140, [3] * 200) == 141  # native 20 FPS


def test_actual_x86_stubs(tmp_path):
    """Execute the actual compiled naked routines, not just pseudocode.
    No 32-bit libc or Windows libraries are required."""
    if platform.machine().lower() not in ("x86_64", "amd64", "i386", "i686"):
        raise unittest.SkipTest("requires native IA-32 execution")
    if not shutil.which("cc") or not shutil.which("ld"):
        raise unittest.SkipTest("requires GCC and GNU ld")
    source = tmp_path / "test.c"
    obj = tmp_path / "test.o"
    binary = tmp_path / "test"
    source.write_text(r'''
#include "effect_wait_x86.h"
typedef unsigned int u32;
static u32 actor[0x300/4];
#define F actor[0x230/4]
#define A actor[0x2b0/4]
#define M actor[0x2b4/4]
#define TYPE actor[0x38/4]
static u32 decrement(void){
    u32 out=F;
    __asm__ volatile("call *%2" : "+a"(out) : "S"(actor),
        "r"(spider_effect_wait_decrement) : "cc","memory");
    return out;
}
static u32 extended(u32 f,u32 a){
    u32 ecx=0x12345678;
    __asm__ volatile("call *%4" : "+a"(a),"+c"(ecx) :
        "S"(actor),"D"(f),"r"(spider_effect_wait_extended) : "cc","memory");
    if(ecx!=0x12345678)return 0xffffffffu;
    return a;
}
static int check(void){
    u32 f;
    TYPE=402;F=50;A=140;M=0;
    for(f=0;f<500;f++)if(decrement()!=50 || F!=50)return 1;
    M=1;if(decrement()!=49 || F!=49 || A!=140 || M!=1)return 2;
    M=0;A=0;if(decrement()!=48 || F!=48)return 3;
    A=140;TYPE=203;if(decrement()!=47 || F!=47)return 4;
    TYPE=402;F=0xffffffffu;if(decrement()!=0xfffffffeu || F!=0xfffffffeu)return 5;
    F=20;A=0xffffffffu;if(decrement()!=19 || F!=19)return 6;
    for(f=1;f<=32767;f++){
        u32 a=2*f+40, cap=3*(f+1), expected=a<cap?a:cap;
        if(extended(f,a)!=expected || A!=expected || F!=19)return 7;
    }
    if(extended(0,40)!=40 || A!=40)return 8;
    if(extended(0xffffffffu,38)!=38 || A!=38)return 9;
    if(extended(32768,65576)!=65576 || A!=65576)return 10;
    M=1;if(extended(1,42)!=42 || A!=42 || M!=1)return 11;
    return 0;
}
void __attribute__((noreturn)) _start(void){
    int code=check();
    __asm__ volatile("int $0x80" :: "a"(1),"b"(code) : "memory");
    __builtin_unreachable();
}
''')
    subprocess.run(["cc", "-m32", "-O2", "-fno-pie", "-fno-pic",
                    "-fno-stack-protector", "-ffreestanding", "-Wall",
                    "-Wextra", "-Werror", "-I", str(ROOT), "-c",
                    str(source), "-o", str(obj)], check=True)
    subprocess.run(["ld", "-m", "elf_i386", "-o", str(binary), str(obj)],
                   check=True)
    try:
        subprocess.run([str(binary)], check=True)
    except OSError as exc:
        if exc.errno == errno.ENOEXEC:
            raise unittest.SkipTest("kernel does not support IA-32 execution") from exc
        raise


def test_runtime_scoped_and_functional_without_logging():
    source = (ROOT / "fps_effect_wait.h").read_text()
    stubs = (ROOT / "effect_wait_x86.h").read_text()
    timing = (ROOT / "fps_timing_trace.h").read_text()
    assert "fps_timing_sig(0x406208u,wait_init,sizeof(wait_init))" in source
    assert "fps_timing_sig(0x4691e5u,frame_wait,sizeof(frame_wait))" in source
    assert "fps_timing_sig(0x404d6eu,elapsed_wait,sizeof(elapsed_wait))" in source
    assert "fps_timing_sig(0x469531u,effect_update,sizeof(effect_update))" in source
    assert "cmpw $402, 0x38(%esi)" in stubs
    assert "cmpl $0, 0x2b4(%esi)" in stubs
    assert "cmpl $0, 0x2b0(%esi)" in stubs
    main = (ROOT / "spiderman2k1fix.c").read_text()
    assert "fps_effect_wait_install" not in timing
    assert "fps_timing_native_supported()" in source
    assert "if(!spider_effect_wait_requested(fps_limit))" in source
    assert "return fps_effect_wait_install(logger);" in source
    assert main.count("SpiderEffectWait_Init((unsigned)fps,log_line);") == 1
    assert main.index("if (fps<0 || fps>240)") < main.index("SpiderEffectWait_Init((unsigned)fps,log_line);") < main.index("SpiderFrameLimiter_Init(&g_frame_limiter,(unsigned)fps);")
    assert main.index("number>=0 && number<=240") < main.index("SpiderFPSTiming_Init(") < main.index("SpiderEffectWait_Init((unsigned)fps,log_line);")
    assert "int script_trial=spider_effect_wait_requested(fps_cap);" in timing
    assert "fps_timing_script_trial=script_trial;" in timing
    assert "fps_bank_glass" not in timing
    assert "VirtualProtect" not in stubs
    assert "ReadProcessMemory" not in stubs
    assert "shatter" not in source.lower()
    assert "resource" not in source.lower()
    assert "memcpy((void*)init_site,wait_init+24,sizeof(init_patch));" in source
    assert "memcpy((void*)dec_site,frame_wait+10,sizeof(dec_patch));" in source
