#ifndef SPIDER_FPS_ROTATION_TIME_POLICY_H
#define SPIDER_FPS_ROTATION_TIME_POLICY_H
/* A time-normalization policy for an integer proportional yaw step.
 * Reference: one native step per three 60Hz ticks (20Hz).  Search the
 * small legal coefficient range for a native, nonzero step closest to
 * the time-weighted reference, carrying angular quantization error in
 * thirds of an angle unit.  Native turn completion and flags are never
 * replaced by this policy. */
typedef struct FPSRotationTimePolicy {
    int carry_thirds;
    int direction;
} FPSRotationTimePolicy;

static int fps_rotation_abs(int x){return x<0?-x:x;}

/* Arithmetic floor rather than C division truncation for negative products.
 * Bounded caller inputs make the product safe. */
static int fps_rotation_step(int error,unsigned coefficient){
    int product=error*(int)coefficient;
    return product>=0?product/256:-((-product+255)/256);
}

static unsigned fps_rotation_time_coefficient(FPSRotationTimePolicy *p,
        int error,unsigned coefficient,unsigned elapsed_ticks){
    int step,dir,desired,best_distance,best_bias,best_step;
    unsigned c,best;
    if(!p || error>2048 || error< -2048 || !error ||
       !coefficient || coefficient>32u || !elapsed_ticks || elapsed_ticks>3u){
        if(p){p->carry_thirds=0;p->direction=0;}
        return coefficient;
    }
    dir=error<0?-1:1;
    if(p->direction!=dir){p->direction=dir;p->carry_thirds=0;}
    step=fps_rotation_abs(fps_rotation_step(error,coefficient));
    if(!step){
        /* Preserve the original routine's snap-to-target behavior. */
        p->carry_thirds=0;
        return coefficient;
    }
    if(elapsed_ticks==3u)return coefficient;
    desired=step*(int)elapsed_ticks+p->carry_thirds;
    best=coefficient;best_step=step;
    best_distance=fps_rotation_abs(desired-3*step);
    best_bias=(int)(coefficient*(3u-elapsed_ticks));
    for(c=1;c<coefficient;++c){
        int candidate=fps_rotation_abs(fps_rotation_step(error,c));
        int distance,bias;
        /* Zero would trigger a premature native snap. Never introduce it. */
        if(!candidate)continue;
        distance=fps_rotation_abs(desired-3*candidate);
        bias=fps_rotation_abs((int)(3u*c)-(int)(coefficient*elapsed_ticks));
        if(distance<best_distance || (distance==best_distance && bias<best_bias)){
            best=c;best_step=candidate;best_distance=distance;best_bias=bias;
        }
    }
    /* A near-target minimum movement can be larger than fractional progress.
     * Bound residual so it cannot inhibit later movement. */
    p->carry_thirds=desired-3*best_step;
    if(p->carry_thirds>12)p->carry_thirds=12;
    if(p->carry_thirds< -12)p->carry_thirds=-12;
    return best;
}
#endif
