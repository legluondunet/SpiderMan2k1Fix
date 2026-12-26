"""Source contracts for startup readiness and first-movie-only F10."""
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
CORE=(ROOT/"spiderman2k1fix.c").read_text(encoding="utf-8")
DELAY=(ROOT/"startup_intro_delay.h").read_text(encoding="utf-8")
QUICK=(ROOT/"quick_exit_f12.c").read_text(encoding="utf-8")
SDL=(ROOT/"sdl3_gamepad_probe.c").read_text(encoding="utf-8")
FOCUS=(ROOT/"input_focus_trace.c").read_text(encoding="utf-8")
WINE=(ROOT/"wine_focus_autostart.c").read_text(encoding="utf-8")

def test_one_native_call_site_and_original_result():
    wrapper=DELAY.split("static BYTE __cdecl spider_first_intro_call(",1)[1].split(
        "static void SpiderFirstIntroGate_Init(",1)[0]
    assert "movie==0u && InterlockedCompareExchange(&spider_first_intro_prepared,1,0)==0" in wrapper
    assert wrapper.index("ready=spider_first_intro_prepare();")<wrapper.index("spider_first_intro_phase(1);")
    assert wrapper.index("spider_first_intro_phase(1);")<wrapper.index("result=native(movie,arg1,arg2,gain_bits);")<wrapper.index("spider_first_intro_phase(0);")<wrapper.index("return result;")
    assert wrapper.count("return native(movie,arg1,arg2,gain_bits);")==1
    assert "Sleep(" not in wrapper and "spider_intro_delay_wait" not in DELAY
    assert "0x455cf1u" in DELAY and "0x470750u" in DELAY
    assert DELAY.count("memcpy(site,replacement,sizeof(replacement))")==1
    for later in ("0x455cfe","0x455d0c","0x455d1a","0x47081d","0x47085f"):
        assert later not in DELAY.lower()

def test_initializer_only_installs_after_sha_gate():
    main=CORE.split("static DWORD initialize_body(LPVOID unused) {",1)[1]
    assert main.index("if (!supported_exe())")<main.index("SpiderInputFocus_Install(log_line);")<main.index("SpiderFirstIntroGate_Init(log_line,")<main.index("InterlockedExchange(&core_start_success,1);")
    assert CORE.count("SpiderFirstIntroGate_Init(log_line,")==1
    init=DELAY.split("static void SpiderFirstIntroGate_Init(",1)[1]
    for addr in ("0x455cdfu","0x470750u","0x4707b5u"):
        assert f"fps_timing_sig({addr}" in init
    assert "Sleep(" not in init and "GetEnvironmentVariable" not in init
    prepare=CORE.split("static int spider_prepare_first_movie(void) {",1)[1].split("static DWORD initialize_body",1)[0]
    assert "core_start_success" in prepare and "ddraw_vtable_ready" in prepare
    for call in ("SpiderSDL3Probe_PrepareStartup(game_hwnd)", "SpiderQuickExitF12_PrepareStartup(game_hwnd)", "SpiderInputFocus_PrepareStartup()"):
        assert call in prepare
    assert "Sleep(" not in prepare and "OnFlip(" not in prepare

def test_startup_sdl_is_same_thread_inventory_only():
    prep=SDL.split("int SpiderSDL3Probe_PrepareStartup(",1)[1].split("/* A setup modal",1)[0]
    assert "GetWindowThreadProcessId(hwnd,NULL)!=thread" in prep
    assert "sdl_load()" in prep and "rescan();" in prep
    assert "sdl_pump(" not in prep and "sdl_update(" not in prep
    assert "startup_scan_pending_refresh=1" in prep
    flip=SDL.split("void SpiderSDL3Probe_OnFlip(",1)[1]
    assert "GetForegroundWindow()!=game_hwnd" in flip
    assert "startup_scan_pending_refresh || !scanned" in flip

def test_helper_only_waits_for_pending_startup_handshake():
    assert "SpiderInputFocus_BeginStartup(); /* Start optional Wine observer" in CORE
    assert "SpiderWineFocusAutostart_WaitStartup(focus_log)" in FOCUS
    wait=WINE.split("int SpiderWineFocusAutostart_WaitStartup(",1)[1].split("/* Recovery",1)[0]
    assert "while(helper_waiting_for_state)" in wait
    assert "SpiderWineFocusAutostart_PollReady(logger)" in wait
    assert "if(helper_waiting_for_state)Sleep(10);" in wait
    assert "(DWORD)(tick-helper_spawn_tick)>4000u" in WINE

def test_f10_intent_only_from_worker_and_not_blocking():
    worker=QUICK.split("static DWORD WINAPI f12_input_thread(",1)[1].split("void SpiderQuickExitF12_Init(",1)[0]
    assert worker.count("spider_f10_queue_opening_movies(now,first_movie);")==2
    assert "intro_first_movie_active" in worker and "*SPIDER_GAME_BINK_ACTIVE!=0u" in worker
    assert "InterlockedCompareExchange(&intro_quit_pending,1,0)" not in worker
    assert worker.index("GetAsyncKeyState(VK_F10)")<worker.index("InterlockedExchangePointer(&intro_f10_polled_window")
    ready=QUICK.split("int SpiderQuickExitF12_PrepareStartup(",1)[1].split("static void spider_f10_queue_opening_movies(",1)[0]
    assert "if(!SpiderQuickExitF12_Enabled())return 1;" in ready
    assert "intro_f10_polled_window" in ready and ">=2000u" in ready
    queue=QUICK.split("static void spider_f10_queue_opening_movies(",1)[1].split("static void spider_f10_deliver_opening_movies(",1)[0]
    assert "spider_intro_f10_target(first_movie)" in queue
    assert queue.index("state!=SPIDER_INTRO_F10_IDLE")<queue.index("InterlockedExchange(&intro_f10_delay_started_ms")
    assert queue.index("InterlockedExchange(&intro_f10_delay_target_ms,(LONG)target)")<queue.index("InterlockedCompareExchange(&intro_f10_delay_state,SPIDER_INTRO_F10_QUEUED")
    assert "state==SPIDER_INTRO_F10_QUEUED && !first_movie" in queue
    assert "Sleep(" not in queue

def test_f10_delivered_once_by_native_tick_and_closed_on_native_cleanup():
    delivery=QUICK.split("static void spider_f10_deliver_opening_movies(",1)[1].split("static BYTE __cdecl spider_f12_native_intro_tick(",1)[0]
    assert "Sleep(" not in delivery
    assert delivery.index("spider_intro_f10_delay_due(state,started,now,target)")<delivery.index("SPIDER_INTRO_F10_DELIVERED")
    assert delivery.index("SPIDER_INTRO_F10_DELIVERED")<delivery.index("InterlockedExchange(&intro_quit_pending,1)")
    assert "post_intro_cleanup_seen" in delivery and "real_main_menu_seen" in delivery
    tick=QUICK.split("static BYTE __cdecl spider_f12_native_intro_tick(",1)[1].split("static void __cdecl spider_after_intro_cleanup(",1)[0]
    assert tick.index("spider_f10_deliver_opening_movies();")<tick.index("InterlockedCompareExchange(&intro_quit_pending,0,0)")
    cleanup=QUICK.split("static void __cdecl spider_after_intro_cleanup(",1)[1]
    assert cleanup.index("InterlockedExchange(&intro_f10_delay_state,SPIDER_INTRO_F10_CLOSED)")<cleanup.index("SPIDER_AFTER_INTRO_CLEANUP(mode);")
    assert QUICK.count("spider_f10_deliver_opening_movies();")==1
