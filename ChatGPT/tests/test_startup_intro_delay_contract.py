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

QUICK=(ROOT/"quick_exit_f12.c").read_text(encoding="utf-8")

def test_f10_intent_only_from_worker_and_not_blocking():
    worker=QUICK.split("static DWORD WINAPI f12_input_thread(",1)[1].split(
        "void SpiderQuickExitF12_Init(",1)[0]
    assert worker.count("spider_f10_queue_opening_movies(now);")==2
    assert "InterlockedCompareExchange(&intro_quit_pending,1,0)" not in worker
    queue=QUICK.split("static void spider_f10_queue_opening_movies(",1)[1].split(
        "static void spider_f10_deliver_opening_movies(",1)[0]
    assert queue.index("!=SPIDER_INTRO_F10_IDLE")<queue.index("InterlockedExchange(&intro_f10_delay_started_ms")
    assert queue.index("InterlockedExchange(&intro_f10_delay_started_ms")<queue.index("SPIDER_INTRO_F10_QUEUED")
    assert "Sleep(" not in queue

def test_f10_delivered_once_by_native_tick_and_closed_on_native_cleanup():
    delivery=QUICK.split("static void spider_f10_deliver_opening_movies(",1)[1].split(
        "static BYTE __cdecl spider_f12_native_intro_tick(",1)[0]
    assert "Sleep(" not in delivery
    assert delivery.index("spider_intro_f10_delay_due(")<delivery.index("SPIDER_INTRO_F10_DELIVERED")
    assert delivery.index("SPIDER_INTRO_F10_DELIVERED")<delivery.index("InterlockedExchange(&intro_quit_pending,1)")
    assert "post_intro_cleanup_seen" in delivery and "real_main_menu_seen" in delivery
    tick=QUICK.split("static BYTE __cdecl spider_f12_native_intro_tick(",1)[1].split(
        "static void __cdecl spider_after_intro_cleanup(",1)[0]
    assert tick.index("spider_f10_deliver_opening_movies();")<tick.index("InterlockedCompareExchange(&intro_quit_pending,0,0)")
    cleanup=QUICK.split("static void __cdecl spider_after_intro_cleanup(",1)[1]
    assert cleanup.index("InterlockedExchange(&intro_f10_delay_state,SPIDER_INTRO_F10_CLOSED)")<cleanup.index("SPIDER_AFTER_INTRO_CLEANUP(mode);")
    assert QUICK.count("spider_f10_deliver_opening_movies();")==1
