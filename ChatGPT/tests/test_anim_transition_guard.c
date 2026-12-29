#include <assert.h>
#include "../../fps_anim_transition_policy.h"

int main(void)
{
    /* A new pair with different selectors holds both native endpoints
     * together, including repeated calls in the same simulation interval. */
    for (unsigned presentation = 0; presentation < 3; ++presentation)
        assert(fps_anim_transition_native_pair(1,1,1,42,42,9,10));
    /* Next adjacent same-clip pair resumes immediately. */
    assert(!fps_anim_transition_native_pair(1,1,1,43,43,10,10));
    /* Generic selectors; do not assume player-specific IDs or ordering. */
    assert(fps_anim_transition_native_pair(1,1,1,44,44,65535,0));
    assert(fps_anim_transition_native_pair(1,1,1,0,0,0,65535));
    /* Off, seed, gap, stale, or invalid history cannot activate the guard. */
    assert(!fps_anim_transition_native_pair(0,1,1,42,42,9,10));
    assert(!fps_anim_transition_native_pair(1,0,1,42,42,9,10));
    assert(!fps_anim_transition_native_pair(1,1,0,42,42,9,10));
    assert(!fps_anim_transition_native_pair(1,1,1,42,43,9,10));
    return 0;
}
