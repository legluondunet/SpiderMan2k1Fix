#ifndef SPIDER_FPS_BODY_STEP_POLICY_H
#define SPIDER_FPS_BODY_STEP_POLICY_H
#include <stdint.h>
/* Shared actor-step experiment: only the two verified call paths that
 * immediately invoke common animation advance and the actor's virtual
 * update. No inactive/nonanimated objects or native initialization. */
static inline int fps_body_step_eligible(unsigned mode,unsigned candidate,
    unsigned site,unsigned flags,unsigned direction,unsigned init)
{
    return (mode==1u || mode==2u) && (candidate==1u || candidate==3u) &&
           (site==0u || site==2u) && (flags&2u) && !init &&
           (direction==1u || direction==255u);
}
/* Native object timer must have observed precisely the scheduler's
 * elapsed interval, without a tick race, clamp, initialization or
 * unexpected counter write. uint32 subtraction tolerates native wrap. */
static inline int fps_body_step_verified(unsigned candidate,uint32_t tick_before,
    uint32_t tick_after,uint32_t stamp_before,uint32_t stamp_after,
    uint32_t acc_before,uint32_t acc_after,uint32_t delta,unsigned gated)
{
    return !gated && (candidate==1u || candidate==3u) &&
           tick_before==tick_after && stamp_after==tick_after &&
           stamp_after-stamp_before==candidate && delta==candidate &&
           acc_after-acc_before==delta;
}
#endif
