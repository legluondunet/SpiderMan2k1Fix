"""Host-compiled tests of the isolated text selector; no game binary needed."""
from pathlib import Path
import shutil
import subprocess

import pytest

ROOT = Path(__file__).resolve().parents[2]


def test_controller_text_selector(tmp_path):
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        pytest.skip("host C compiler unavailable")
    source = tmp_path / "selector.c"
    source.write_text(r'''
#include <assert.h>
#include "text_selector.h"

static uint32_t clock_ms;
static SpiderTextCommand tick(SpiderTextSelector *s,unsigned key) {
    return spider_text_update(s,1,1,key,0,clock_ms++);
}
static SpiderTextCommand press(SpiderTextSelector *s,unsigned key) {
    assert(tick(s,0).action==SPIDER_TEXT_NONE);
    return tick(s,key);
}
int main(void) {
    SpiderTextSelector s={0};
    SpiderTextCommand c;
    unsigned i,j,col;
    assert(tick(&s,SPIDER_TEXT_SELECT).action==SPIDER_TEXT_NONE);
    c=press(&s,SPIDER_TEXT_SELECT);
    assert(c.action==SPIDER_TEXT_INSERT && c.character=='A');
    clock_ms+=5000;
    assert(tick(&s,SPIDER_TEXT_SELECT).action==SPIDER_TEXT_NONE);
    assert(tick(&s,SPIDER_TEXT_DELETE).action==SPIDER_TEXT_NONE);
    assert(press(&s,SPIDER_TEXT_RIGHT).action==SPIDER_TEXT_NONE && s.cell==1);
    assert(press(&s,SPIDER_TEXT_SELECT).character=='B');
    for(i=0;i<29;i++) for(j=1;j<=8;j*=2) {
        col=6;
        assert(spider_text_move(i,j,&col)<29);
    }
    for(i=0;i<13;i++) {
        col=i;
        assert(spider_text_move(i,SPIDER_TEXT_DOWN,&col)==13+i);
        assert(spider_text_move(13+i,SPIDER_TEXT_DOWN,&col)==26);
        assert(spider_text_move(26,SPIDER_TEXT_UP,&col)==13+i);
    }
    col=0;
    assert(spider_text_move(0,SPIDER_TEXT_LEFT,&col)==12);
    assert(spider_text_move(12,SPIDER_TEXT_RIGHT,&col)==0);
    for(i=0;i<26;i++) {
        s.cell=i;
        c=press(&s,SPIDER_TEXT_SELECT);
        assert(c.action==SPIDER_TEXT_INSERT && c.character=='A'+(int)i);
    }
    assert(press(&s,SPIDER_TEXT_DOWN).action==SPIDER_TEXT_NONE && s.cell==26);
    assert(press(&s,SPIDER_TEXT_SELECT).character==' ');
    assert(press(&s,SPIDER_TEXT_DOWN).action==SPIDER_TEXT_NONE && s.cell==27);
    assert(press(&s,SPIDER_TEXT_SELECT).action==SPIDER_TEXT_ERASE);
    assert(press(&s,SPIDER_TEXT_DOWN).action==SPIDER_TEXT_NONE && s.cell==28);
    assert(press(&s,SPIDER_TEXT_SELECT).action==SPIDER_TEXT_ACCEPT);
    assert(press(&s,SPIDER_TEXT_DELETE).action==SPIDER_TEXT_ERASE);
    assert(press(&s,SPIDER_TEXT_CANCEL).action==SPIDER_TEXT_ABORT);
    /* Immediate direction, then time-based repeat; never catch up in bursts. */
    s.cell=0;clock_ms=1000;
    assert(tick(&s,0).action==SPIDER_TEXT_NONE);
    assert(tick(&s,SPIDER_TEXT_RIGHT).action==SPIDER_TEXT_NONE && s.cell==1);
    clock_ms=1350;
    assert(tick(&s,SPIDER_TEXT_RIGHT).action==SPIDER_TEXT_NONE && s.cell==1);
    assert(tick(&s,SPIDER_TEXT_RIGHT).action==SPIDER_TEXT_NONE && s.cell==2);
    clock_ms=1436;
    assert(tick(&s,SPIDER_TEXT_RIGHT).action==SPIDER_TEXT_NONE && s.cell==3);
    clock_ms=10000;
    assert(tick(&s,SPIDER_TEXT_RIGHT).action==SPIDER_TEXT_NONE && s.cell==4);
    assert(tick(&s,SPIDER_TEXT_SELECT).action==SPIDER_TEXT_NONE);
    assert(tick(&s,SPIDER_TEXT_RIGHT).action==SPIDER_TEXT_NONE && s.cell==4);
    /* Time wrap, collision, keyboard and session/focus reset. */
    clock_ms=UINT32_MAX-100u;
    assert(tick(&s,0).action==SPIDER_TEXT_NONE);
    assert(tick(&s,SPIDER_TEXT_LEFT).action==SPIDER_TEXT_NONE && s.cell==3);
    clock_ms=250;
    assert(tick(&s,SPIDER_TEXT_LEFT).action==SPIDER_TEXT_NONE && s.cell==2);
    assert(tick(&s,SPIDER_TEXT_LEFT|SPIDER_TEXT_SELECT).action==SPIDER_TEXT_NONE);
    clock_ms+=500;
    assert(tick(&s,SPIDER_TEXT_LEFT).action==SPIDER_TEXT_NONE && s.cell==2);
    assert(tick(&s,0).action==SPIDER_TEXT_NONE);
    assert(tick(&s,SPIDER_TEXT_RIGHT).action==SPIDER_TEXT_NONE && s.cell==3);
    assert(spider_text_update(&s,1,1,SPIDER_TEXT_RIGHT,1,clock_ms++).action==SPIDER_TEXT_NONE);
    clock_ms+=1000;
    assert(tick(&s,SPIDER_TEXT_RIGHT).action==SPIDER_TEXT_NONE && s.cell==3);
    assert(spider_text_update(&s,0,1,0,0,clock_ms++).action==SPIDER_TEXT_NONE);
    assert(s.session==0 && s.cell==0 && !s.armed && !s.repeating);
    assert(spider_text_update(&s,1,2,SPIDER_TEXT_SELECT,0,clock_ms++).action==SPIDER_TEXT_NONE);
    assert(spider_text_update(&s,1,2,0,0,clock_ms++).action==SPIDER_TEXT_NONE);
    assert(spider_text_update(&s,1,3,SPIDER_TEXT_SELECT,0,clock_ms++).action==SPIDER_TEXT_NONE);
    assert(spider_text_update(&s,1,3,0,0,clock_ms++).action==SPIDER_TEXT_NONE);
    assert(spider_text_update(&s,1,3,SPIDER_TEXT_SELECT,0,clock_ms++).character=='A');
    return 0;
}
''')
    binary = tmp_path / "selector"
    subprocess.run([cc, "-std=c99", "-Wall", "-Wextra", "-Werror",
                    "-I", str(ROOT), str(source), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
