#ifndef SPIDER_FPS_ANIM_STEP_POLICY_H
#define SPIDER_FPS_ANIM_STEP_POLICY_H
#include <stdint.h>
/* Track the two render opportunities between actual logic calls.
 * Only an unbroken, regular 60Hz pair authorizes an animation delta trial.
 * No object pointers are stored and no clock or simulation state is changed. */
typedef struct FPSAnimStepClock {
    uint32_t last_update_tick;
    unsigned valid, slots, clean;
} FPSAnimStepClock;

static inline unsigned fps_anim_step_candidate(FPSAnimStepClock *c,
    uint32_t tick, int stable, int regular, unsigned effective, int run,
    unsigned missed)
{
    uint32_t elapsed;
    unsigned candidate=0;
    if(!stable || !c->valid){
        c->valid=run!=0;
        c->last_update_tick=tick;
        c->slots=0; c->clean=1;
        return 0;
    }
    if(c->slots<3u)++c->slots;
    if(!regular || effective!=1u || missed)c->clean=0;
    if(!run)return 0;
    elapsed=tick-c->last_update_tick;
    if(c->clean && c->slots==2u && (elapsed==1u || elapsed==3u))
        candidate=(unsigned)elapsed;
    c->last_update_tick=tick;
    c->slots=0; c->clean=1;
    return candidate;
}
static inline int fps_anim_step_override(unsigned candidate, uint32_t dt,
    unsigned direction)
{
    /* Exclude zero/fallback, actor-specific delays, inactive animations. */
    return (candidate==1u || candidate==3u) && dt==candidate &&
           (direction==1u || direction==255u);
}
#endif
