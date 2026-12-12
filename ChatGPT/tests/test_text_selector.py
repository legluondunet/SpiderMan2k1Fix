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

static SpiderTextCommand tick(SpiderTextSelector *s,unsigned key) {
    return spider_text_update(s,1,1,key,0);
}
static SpiderTextCommand press(SpiderTextSelector *s,unsigned key) {
    assert(tick(s,0).action==SPIDER_TEXT_NONE);
    return tick(s,key);
}
int main(void) {
    SpiderTextSelector s={0};
    SpiderTextCommand c;
    unsigned i,j;
    /* No activation while a button is held on entry. */
    assert(tick(&s,SPIDER_TEXT_SELECT).action==SPIDER_TEXT_NONE);
    c=press(&s,SPIDER_TEXT_SELECT);
    assert(c.action==SPIDER_TEXT_INSERT && c.character=='A');
    assert(tick(&s,SPIDER_TEXT_SELECT).action==SPIDER_TEXT_NONE);
    assert(tick(&s,SPIDER_TEXT_DELETE).action==SPIDER_TEXT_NONE);
    assert(press(&s,SPIDER_TEXT_RIGHT).action==SPIDER_TEXT_NONE && s.cell==1);
    assert(press(&s,SPIDER_TEXT_SELECT).character=='B');
    /* Every cell has a valid directional neighbor (or stays at boundary). */
    for(i=0;i<39;i++) for(j=1;j<=8;j*=2)
        assert(spider_text_move(i,j)<39);
    for(i=0;i<6;i++) {
        assert(spider_text_move(30+i,SPIDER_TEXT_DOWN)==36+i/2);
        assert(spider_text_move(36+i/2,SPIDER_TEXT_UP)==30+2*(i/2));
    }
    /* Every glyph maps once, without the selector managing native text. */
    for(i=0;i<36;i++) {
        s.cell=i;
        c=press(&s,SPIDER_TEXT_SELECT);
        assert(c.action==SPIDER_TEXT_INSERT);
        assert(c.character=="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"[i]);
    }
    assert(press(&s,SPIDER_TEXT_DOWN).action==SPIDER_TEXT_NONE && s.cell==38);
    assert(press(&s,SPIDER_TEXT_SELECT).action==SPIDER_TEXT_ACCEPT);
    assert(press(&s,SPIDER_TEXT_LEFT).action==SPIDER_TEXT_NONE && s.cell==37);
    assert(press(&s,SPIDER_TEXT_SELECT).action==SPIDER_TEXT_ERASE);
    assert(press(&s,SPIDER_TEXT_LEFT).action==SPIDER_TEXT_NONE && s.cell==36);
    c=press(&s,SPIDER_TEXT_SELECT);
    assert(c.action==SPIDER_TEXT_INSERT && c.character==' ');
    assert(press(&s,SPIDER_TEXT_DELETE).action==SPIDER_TEXT_ERASE);
    assert(press(&s,SPIDER_TEXT_CANCEL).action==SPIDER_TEXT_ABORT);
    /* Conflicts, physical keyboard and owner/focus changes fail closed. */
    assert(tick(&s,0).action==SPIDER_TEXT_NONE);
    assert(tick(&s,SPIDER_TEXT_SELECT|SPIDER_TEXT_CANCEL).action==SPIDER_TEXT_NONE);
    assert(tick(&s,SPIDER_TEXT_SELECT).action==SPIDER_TEXT_NONE);
    assert(tick(&s,0).action==SPIDER_TEXT_NONE);
    assert(spider_text_update(&s,1,1,SPIDER_TEXT_SELECT,1).action==SPIDER_TEXT_NONE);
    assert(tick(&s,SPIDER_TEXT_SELECT).action==SPIDER_TEXT_NONE);
    assert(spider_text_update(&s,0,1,0,0).action==SPIDER_TEXT_NONE);
    assert(s.session==0 && s.cell==0 && !s.armed);
    assert(spider_text_update(&s,1,2,SPIDER_TEXT_SELECT,0).action==SPIDER_TEXT_NONE);
    assert(spider_text_update(&s,1,2,0,0).action==SPIDER_TEXT_NONE);
    assert(spider_text_update(&s,1,3,SPIDER_TEXT_SELECT,0).action==SPIDER_TEXT_NONE);
    assert(spider_text_update(&s,1,3,0,0).action==SPIDER_TEXT_NONE);
    assert(spider_text_update(&s,1,3,SPIDER_TEXT_SELECT,0).character=='A');
    return 0;
}
''')
    binary = tmp_path / "selector"
    subprocess.run([cc, "-std=c99", "-Wall", "-Wextra", "-Werror",
                    "-I", str(ROOT), str(source), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
