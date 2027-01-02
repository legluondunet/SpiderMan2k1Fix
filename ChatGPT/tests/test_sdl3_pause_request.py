"""One controller press must reach one gameplay poll, even across extra Flips."""
from pathlib import Path
import shutil
import subprocess

import pytest

ROOT = Path(__file__).resolve().parents[2]


def test_pause_request_across_render_phases(tmp_path):
    if not shutil.which("gcc"):
        pytest.skip("host compiler absent")
    source = tmp_path / "pause.c"
    source.write_text(r'''
#include <assert.h>
#include "sdl3_universal_policy.h"

static void run(unsigned fps, unsigned sim, unsigned phase, unsigned held,
                unsigned vendor, unsigned product) {
    SpiderSDL3ControllerProfile profile;
    SpiderSDL3ControllerSample pad={0};
    SpiderSDL3UniversalState state={0};
    SpiderSDL3PauseRequest p={0};
    unsigned edges=0,opens=0;
    uint32_t mask;
    unsigned edge;
    assert(spider_sdl3_profile_default(&profile,vendor,product));
    assert(!spider_sdl3_universal_step(&state,&profile,&pad,7,0,&mask,&edge));
    for(unsigned f=0;f<2*fps;f++){
        uint32_t ms=f*1000u/fps;
        pad.buttons=f<held ? 1u<<4 : 0u; /* SDL Back / Share */
        assert(spider_sdl3_universal_step(&state,&profile,&pad,7,0,&mask,&edge)==1);
        assert(!mask);
        if(edge){ ++edges; spider_sdl3_pause_queue(&p,7,ms); }
        phase+=sim;
        if(phase<fps)continue;
        phase-=fps;
        /* The first open poll receives even a tap released before the poll. */
        int accepted=spider_sdl3_pause_take(&p,7,ms,1,0);
        assert(accepted==(opens==0));
        opens+=accepted;
        assert(!spider_sdl3_pause_take(&p,7,ms,1,0));
    }
    assert(edges==1 && opens==1 && !p.owner);
    pad.buttons=1u<<4;
    assert(spider_sdl3_universal_step(&state,&profile,&pad,7,0,&mask,&edge)==1 && edge);
}
int main(void){
    const unsigned rates[]={20,30,60,120};
    for(unsigned i=0;i<4;i++){
        unsigned fps=rates[i],sim=fps>30?30:fps;
        for(unsigned phase=0;phase<fps;phase++){
            run(fps,sim,phase,1,0x045e,0x028e);
            run(fps,sim,phase,fps,0x054c,0x09cc);
        }
    }
    SpiderSDL3PauseRequest p={0};
    spider_sdl3_pause_queue(&p,1,100);
    spider_sdl3_pause_queue(&p,1,120);
    assert(p.queued_ms==100); /* rapid double tap coalesces, no extension */
    assert(!spider_sdl3_pause_take(&p,1,121,1,1)); /* keyboard won */
    assert(!spider_sdl3_pause_take(&p,1,122,1,0));
    spider_sdl3_pause_queue(&p,1,200);
    assert(!spider_sdl3_pause_take(&p,2,205,1,0)); /* owner switch */
    assert(!spider_sdl3_pause_take(&p,1,206,1,0));
    spider_sdl3_pause_queue(&p,1,300);
    assert(!spider_sdl3_pause_take(&p,1,301,0,0)); /* close/other context */
    assert(!spider_sdl3_pause_take(&p,1,302,1,0));
    spider_sdl3_pause_queue(&p,1,400);
    assert(!spider_sdl3_pause_valid(&p,1,402,0)); /* focus/menu transition */
    assert(!spider_sdl3_pause_take(&p,1,403,1,0));
    spider_sdl3_pause_queue(&p,1,500);
    assert(!spider_sdl3_pause_take(&p,1,651,1,0));
    spider_sdl3_pause_queue(&p,1,UINT32_MAX-10);
    assert(spider_sdl3_pause_take(&p,1,5,1,0));
    return 0;
}
''')
    exe = tmp_path / "pause"
    subprocess.run(["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                    "-I", str(ROOT), str(source), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)


def test_pause_poll_scope_and_no_second_keyboard_event():
    game = (ROOT / "sdl3_universal_gameplay.c").read_text()
    reader = (ROOT / "quick_exit_f12.c").read_text()
    mask = reader.split("static BYTE __cdecl spider_probe_3d_native_input(", 1)[1].split(
        "/* The original 3D update", 1)[0]
    assert "SpiderSDL3Universal_SetPauseReader(masks);" in reader
    assert "SpiderSDL3Universal_SetPauseReader(0);" in reader
    assert "0x00440F39u && mask==0x40040u && arg1==1u && arg2==1u" in mask
    assert mask.index("original=SPIDER_NATIVE_3D_INPUT(") < mask.index(
        "SpiderSDL3Universal_TakePauseRequest(escape_pause_scope,original)") < mask.index(
        "escape_pause_scope=previous;")
    assert "SpiderDI8Retry_AcknowledgeEscapePauseClose();" in mask
    assert "if(pad_open)return (BYTE)pad_open;" in mask
    assert "if(pause_edge && pause_reader_ready)" in game
    assert 'else if(pause_edge)pulse(0x01u,"3D Pause");' in game
    assert 'pulse(0x01u,"menu Back/Pause resume")' in game
    assert "if(fresh_activity_claim && !native_pause)menu_arm=1;" in game
    assert "if(spider_sdl3_universal_neutral(&sample))" in game
