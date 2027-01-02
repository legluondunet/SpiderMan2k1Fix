#include "../../fps_body_step_policy.h"
#include <assert.h>
int main(void){
    assert(fps_body_step_eligible(2,1,0,2,1,0));
    assert(fps_body_step_eligible(1,3,2,2,255,0));
    assert(!fps_body_step_eligible(0,1,0,2,1,0));
    assert(!fps_body_step_eligible(2,2,0,2,1,0));
    assert(!fps_body_step_eligible(2,1,1,2,1,0));
    assert(!fps_body_step_eligible(2,1,3,2,1,0));
    assert(!fps_body_step_eligible(2,1,4,2,1,0));
    assert(!fps_body_step_eligible(2,1,2,0,1,0));
    assert(!fps_body_step_eligible(2,1,2,2,0,0));
    assert(!fps_body_step_eligible(2,1,2,2,1,1));
    assert(fps_body_step_verified(1,101,101,100,101,200,201,1,0));
    assert(fps_body_step_verified(3,103,103,100,103,200,203,3,0));
    assert(fps_body_step_verified(3,1,1,UINT32_MAX-1u,1,UINT32_MAX-1u,1,3,0));
    assert(!fps_body_step_verified(3,103,104,100,103,200,203,3,0));
    assert(!fps_body_step_verified(3,103,103,100,102,200,203,3,0));
    assert(!fps_body_step_verified(3,103,103,101,103,200,203,3,0));
    assert(!fps_body_step_verified(3,103,103,100,103,200,202,3,0));
    assert(!fps_body_step_verified(3,103,103,100,103,200,203,2,0));
    assert(!fps_body_step_verified(3,103,103,100,103,200,203,3,1));
    return 0;
}
