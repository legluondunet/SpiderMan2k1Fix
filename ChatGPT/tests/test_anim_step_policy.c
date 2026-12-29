#include "../../fps_anim_step_policy.h"
#include <assert.h>

int main(void){
    FPSAnimStepClock c={0};
    assert(!fps_anim_step_candidate(&c,100,0,0,0,1,0));
    assert(!fps_anim_step_candidate(&c,101,1,1,1,0,0));
    assert(fps_anim_step_candidate(&c,103,1,1,1,1,0)==3);
    assert(!fps_anim_step_candidate(&c,104,1,1,1,0,0));
    assert(fps_anim_step_candidate(&c,104,1,1,1,1,0)==1);
    assert(!fps_anim_step_candidate(&c,105,1,1,1,0,0));
    assert(!fps_anim_step_candidate(&c,106,1,1,1,1,0));
    /* One slow or nonconsecutive presentation, one catch-up, or a gap
       invalidates the entire pair, even if elapsed=1 or 3. */
    assert(!fps_anim_step_candidate(&c,107,1,0,1,0,0));
    assert(!fps_anim_step_candidate(&c,109,1,1,1,1,0));
    assert(!fps_anim_step_candidate(&c,110,1,1,1,0,0));
    assert(!fps_anim_step_candidate(&c,112,1,1,1,1,1));
    assert(!fps_anim_step_candidate(&c,113,1,1,0,0,0));
    assert(!fps_anim_step_candidate(&c,113,1,1,2,1,0));
    assert(!fps_anim_step_candidate(&c,114,1,1,1,0,0));
    assert(!fps_anim_step_candidate(&c,115,0,1,1,1,0));
    /* Native uint32 clock wrap. */
    assert(!fps_anim_step_candidate(&c,UINT32_MAX-1u,0,0,0,1,0));
    assert(!fps_anim_step_candidate(&c,UINT32_MAX,1,1,1,0,0));
    assert(fps_anim_step_candidate(&c,1u,1,1,1,1,0)==3);
    assert(fps_anim_step_override(1,1,1));
    assert(fps_anim_step_override(3,3,255));
    assert(!fps_anim_step_override(1,3,1));
    assert(!fps_anim_step_override(3,0,1));
    assert(!fps_anim_step_override(3,3,0));
    assert(!fps_anim_step_override(2,2,1));
    return 0;
}
