"""Source contract for the single first-movie gate; no game assets in CI."""
from pathlib import Path

ROOT=Path(__file__).resolve().parents[2]
CORE=(ROOT/"spiderman2k1fix.c").read_text(encoding="utf-8")
DELAY=(ROOT/"startup_intro_delay.h").read_text(encoding="utf-8")

def test_one_native_call_site_and_original_result():
    wrapper=DELAY.split("static BYTE __cdecl spider_first_intro_call(",1)[1].split(
        "static void SpiderFirstIntroDelay_Init(",1)[0]
    assert "movie==0u && InterlockedCompareExchange(&spider_first_intro_waited,1,0)==0" in wrapper
    assert wrapper.count("spider_intro_delay_wait(")==1
    assert wrapper.count("return native(movie,arg1,arg2,gain_bits);")==1
    assert wrapper.index("spider_intro_delay_wait(")<wrapper.index("return native(")
    assert "0x455cf1u" in DELAY and "0x470750u" in DELAY
    assert DELAY.count("memcpy(site,replacement,sizeof(replacement))")==1
    for later in ("0x455cfe","0x455d0c","0x455d1a","0x47081d","0x47085f"):
        assert later not in DELAY.lower()

def test_initializer_only_installs_after_sha_gate():
    main=CORE.split("static DWORD initialize_body(LPVOID unused) {",1)[1]
    assert main.index("if (!supported_exe())")<main.index("SpiderFirstIntroDelay_Init(log_line);")
    assert CORE.count("SpiderFirstIntroDelay_Init(log_line);")==1
    init=DELAY.split("static void SpiderFirstIntroDelay_Init(",1)[1]
    assert "fps_timing_sig(0x455cdfu" in init
    assert "fps_timing_sig(0x470750u" in init
    assert "fps_timing_sig(0x4707b5u" in init
    assert "spider_intro_delay_wait(" not in init
    assert "GetEnvironmentVariable" not in init
    assert "debug_log_enabled" not in init
    assert "SpiderSDL3Probe_OnFlip" not in DELAY
