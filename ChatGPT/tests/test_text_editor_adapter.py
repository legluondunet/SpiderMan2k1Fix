"""Isolated native text editor command delivery; no executable needed."""
from pathlib import Path
import shutil
import subprocess

import pytest

ROOT = Path(__file__).resolve().parents[2]


def test_editor_adapter(tmp_path):
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        pytest.skip("host C compiler unavailable")
    source = tmp_path / "adapter.c"
    source.write_text(r'''
#include <assert.h>
#include "text_editor_adapter.h"

int main(void) {
    SpiderTextEditorAdapter a={0};
    SpiderTextEditorMap map={0};
    SpiderTextCommand cmd={SPIDER_TEXT_INSERT,'M'};
    unsigned i;
    for(i=0;i<38;i++)map.scans[i]=i+1;
    /* Use a non-US letter permutation to prove no QWERTY dependency. */
    map.scans[12]=70;
    assert(spider_text_editor_map_valid(&map));
    spider_text_editor_prepare(&a,1,1,1,0,&map,cmd);
    assert(!spider_text_editor_key_result(&a,1,1,1,13,1,0));
    assert(!spider_text_editor_key_result(&a,1,1,1,70,0,0));
    assert(!spider_text_editor_action_result(&a,1,1,1,SPIDER_TEXT_CONFIRM_MASK,1,1,0));
    assert(spider_text_editor_key_result(&a,1,1,1,70,1,0)==1);
    assert(!spider_text_editor_key_result(&a,1,1,1,70,1,0));
    spider_text_editor_prepare(&a,1,1,1,0,&map,cmd);
    assert(!spider_text_editor_key_result(&a,1,1,1,70,1,0));
    /* Keyboard wins, and pending commands cannot cross iterations. */
    spider_text_editor_prepare(&a,1,1,2,1,&map,cmd);
    assert(!spider_text_editor_key_result(&a,1,1,2,70,1,0));
    spider_text_editor_prepare(&a,1,1,3,0,&map,cmd);
    assert(spider_text_editor_key_result(&a,1,1,3,2,1,255)==255);
    assert(!spider_text_editor_key_result(&a,1,1,3,70,1,0));
    spider_text_editor_prepare(&a,1,1,4,0,&map,cmd);
    assert(!spider_text_editor_key_result(&a,1,1,5,70,1,0));
    /* SPACE and BACK use the native key labels. */
    cmd.character=' ';
    spider_text_editor_prepare(&a,1,1,6,0,&map,cmd);
    assert(spider_text_editor_key_result(&a,1,1,6,37,1,0)==1);
    cmd.action=SPIDER_TEXT_ERASE;
    spider_text_editor_prepare(&a,1,1,7,0,&map,cmd);
    assert(spider_text_editor_key_result(&a,1,1,7,38,1,0)==1);
    cmd.action=SPIDER_TEXT_ACCEPT;
    spider_text_editor_prepare(&a,1,1,8,0,&map,cmd);
    assert(!spider_text_editor_key_result(&a,1,1,8,28,1,0));
    assert(!spider_text_editor_action_result(&a,1,1,8,SPIDER_TEXT_CANCEL_MASK,1,1,0));
    assert(!spider_text_editor_action_result(&a,1,1,8,SPIDER_TEXT_CONFIRM_MASK,0,1,0));
    assert(spider_text_editor_action_result(&a,1,1,8,SPIDER_TEXT_CONFIRM_MASK,1,1,0)==1);
    assert(!spider_text_editor_action_result(&a,1,1,8,SPIDER_TEXT_CONFIRM_MASK,1,1,0));
    cmd.action=SPIDER_TEXT_ABORT;
    spider_text_editor_prepare(&a,1,1,9,0,&map,cmd);
    assert(spider_text_editor_action_result(&a,1,1,9,SPIDER_TEXT_CANCEL_MASK,1,1,0)==1);
    spider_text_editor_prepare(&a,1,1,10,0,&map,cmd);
    assert(!spider_text_editor_action_result(&a,0,1,10,SPIDER_TEXT_CANCEL_MASK,1,1,0));
    spider_text_editor_prepare(&a,1,1,11,0,&map,cmd);
    assert(!spider_text_editor_action_result(&a,1,2,11,SPIDER_TEXT_CANCEL_MASK,1,1,0));
    map.scans[12]=map.scans[11];
    assert(!spider_text_editor_map_valid(&map));
    spider_text_editor_prepare(&a,1,2,12,0,&map,cmd);
    assert(!spider_text_editor_action_result(&a,1,2,12,SPIDER_TEXT_CANCEL_MASK,1,1,0));
    return 0;
}
''')
    binary = tmp_path / "adapter"
    subprocess.run([cc, "-std=c99", "-Wall", "-Wextra", "-Werror",
                    "-I", str(ROOT), str(source), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
