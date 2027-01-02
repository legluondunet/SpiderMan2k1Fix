#ifndef SPIDER_FPS_ANIM_TRANSITION_POLICY_H
#define SPIDER_FPS_ANIM_TRANSITION_POLICY_H
#include <stdint.h>

/* Evaluate the sampled pair, not a one-shot edge. Both presentations of
 * a simulation interval must select the same policy. Selector values have
 * no gameplay meaning here; this applies to every authenticated body. */
static inline int fps_anim_transition_native_pair(
    unsigned enabled, unsigned valid, unsigned adjacent,
    uint32_t sampled_frame, uint32_t render_frame,
    uint16_t previous_clip, uint16_t current_clip)
{
    return enabled && valid && adjacent && sampled_frame == render_frame &&
           previous_clip != current_clip;
}
#endif
