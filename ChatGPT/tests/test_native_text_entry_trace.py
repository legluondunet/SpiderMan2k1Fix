"""Source contracts for the guarded experimental CHEATS and SAVE NAME editor."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]


def test_native_editor_trace_scopes_only_verified_calls():
    h = (ROOT / "native_text_entry_trace.h").read_text()
    core = (ROOT / "spiderman2k1fix.c").read_text()
    targets = [0x48DC10] * 4 + [0x505720, 0x50A650, 0x50C180, 0x50C180, 0x458700, 0x471C50, 0x471C50]
    sites = [0x49E5B3, 0x49E609, 0x4A02B5, 0x4A04E0, 0x48DFE5, 0x48E032, 0x48E111, 0x48E301, 0x48DE90, 0x49E5DD, 0x49E5F0]
    block = h.split("static const BYTE expected[][5]={", 1)[1].split("};", 1)[0]
    signatures = re.findall(r"\{([^{}]+)\}", block)
    assert len(signatures) == 11
    for site, target, signature in zip(sites, targets, signatures):
        raw = bytes(int(value, 16) for value in signature.split(","))
        assert raw[0] == 0xE8 and len(raw) == 5
        assert site + 5 + int.from_bytes(raw[1:], "little", signed=True) == target
        assert hex(site) + "u" in h
    assert h.index("memcmp((const void*)sites[i],expected[i],5u)") < h.index("memcpy((void*)sites[i],patches[i],5u)")
    assert "if(protected_count!=n)" in h
    assert "result=original(buffer,first,second,label);" in h
    assert "return result;" in h
    assert "original();" in h
    assert "native_text_thread==GetCurrentThreadId()" in h
    assert "if(debug_log_enabled)native_text_trace_install(log_line);" in core
    assert core.index("if (!supported_exe())") < core.index("native_text_trace_install(log_line)")
    for forbidden in ("SendInput(", "buffer[", "strlen(buffer", "WriteProcessMemory("):
        assert forbidden not in h


def test_shared_controller_route_requires_verified_owner_and_visible_grid():
    h = (ROOT / "native_text_entry_trace.h").read_text()
    core = (ROOT / "spiderman2k1fix.c").read_text()
    route = (ROOT / "sdl3_universal_gameplay.c").read_text()
    active = h.split("int SpiderTextEntry_Active(void) {", 1)[1].split("}", 1)[0]
    assert "native_text_depth==1u" in active
    assert "native_text_site==0x49e5b3u || native_text_site==0x49e609u" in active
    assert "native_text_site==0x4a02b5u || native_text_site==0x4a04e0u" in active
    assert set(re.findall(r"native_text_site==0x([0-9a-f]+)u", active)) == {"49e5b3", "49e609", "4a02b5", "4a04e0"}
    assert "native_text_pad_ready &&" in h and "native_text_grid_ready &&" in h
    assert "native_text_read(0x6b792cu,latch,sizeof(latch))" in h
    assert "if(latch[i]==0xffu){physical=1;break;}" in h
    assert "spider_text_editor_map_valid(&native_text_map)" in h
    assert "if(!original && result)native_text_delivered" in h
    assert "native_text_drawn=1;" in h
    assert "native_text_grid_ready=native_text_drawn;" in h
    assert "native_text_begin_frame();" in core
    assert "native_text_draw(borderless_back,&content)" not in core
    assert "FillRect(" not in h and "CreateFontA(" not in h
    assert "color(rgb[0],rgb[1],rgb[2]);" in h
    assert "y!=167" in h
    assert 'draw(x,y,label,arg4,arg5)' in h
    assert "y-95+(int)(i/13u)*30" in h
    assert "physical,GetTickCount()" in h
    exclusive = route.split("if(SpiderTextEntry_Active()) {", 1)[1].split("/* Check the native shell", 1)[0]
    assert "if(!release_all())" in exclusive
    assert "menu_arm=menu_previous=0;" in exclusive
    assert "SpiderTextEntry_StagePad(hwnd,id,held);" in exclusive
    assert "return;" in exclusive and "pulse(" not in exclusive
    assert "SpiderTextEntry_ResetPad();" in route.split("static void restore_original(const char *reason) {", 1)[1]


def test_navigation_sound_uses_native_menu_effect_only_on_actual_directional_move():
    h = (ROOT / "native_text_entry_trace.h").read_text()
    sound = h.split("static void native_text_move_sound(void) {", 1)[1].split("}", 1)[0]
    assert "if(!native_text_move_sound_verified)return;" in sound
    assert "0x471c50u)(0x29u,0x3fffu,0u);" in sound
    assert "++native_text_move_sounds;" in sound
    prepare = h.split("static void native_text_prepare_iteration(void) {", 1)[1].split("/* Use the game's own FINISH", 1)[0]
    assert prepare.index("if(!native_text_eligible()") < prepare.index("previous_cell=native_text_selector.cell;")
    assert prepare.index("previous_cell=native_text_selector.cell;") < prepare.index("command=spider_text_update")
    assert prepare.index("command=spider_text_update") < prepare.index("native_text_move_sound();")
    assert "previous_session==native_text_sessions" in prepare
    assert "previous_cell<=SPIDER_TEXT_CELL_OK" in prepare
    assert "native_text_selector.cell!=previous_cell" in prepare
    assert "command.action==SPIDER_TEXT_NONE" in prepare
    assert "!physical && native_text_held && native_text_held<=SPIDER_TEXT_RIGHT" in prepare
    assert "!(native_text_held&(native_text_held-1u))" in prepare
    assert h.count("native_text_move_sound();") == 1
    assert "0x49403du,menu_sound,sizeof(menu_sound)" in h
    assert "0x471c50u,sound_entry,sizeof(sound_entry)" in h
    assert "move-sound-calls=%u" in h


def test_cheat_result_sound_boost_is_scoped_to_both_native_result_branches():
    h = (ROOT / "native_text_entry_trace.h").read_text()
    wrapper = h.split("static int __cdecl native_text_cheat_result_sound(", 1)[1].split("static void native_text_prepare_iteration", 1)[0]
    assert "native_text_cheat_sound_verified && (effect==0x1du || effect==0x1bu) && volume==0x2000u && pan==0u" in wrapper
    assert "volume=0x2fffu;" in wrapper
    assert "volume=0x3fffu;" not in wrapper
    assert wrapper.count("return original(effect,volume,pan);") == 1
    assert "0x49e5cfu,success_branch,sizeof(success_branch)" in h
    sites = h.split("static const uintptr_t sites[]={", 1)[1].split("};", 1)[0]
    assert "0x49e5ddu" in sites and "0x49e5f0u" in sites and "0x49e5d4u" not in sites
    assert "0x49e5eeu,rejection_branch,sizeof(rejection_branch)" in h
    assert "valid cheat sound 0x1D volume 0x2000 -> 0x2FFF" in wrapper
    assert "invalid cheat sound 0x1B volume 0x2000 -> 0x2FFF" in wrapper
