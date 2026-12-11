#ifndef SPIDER_SAVESTATE_ANIMATION_H
#define SPIDER_SAVESTATE_ANIMATION_H
#include "savestate_venom_helper.h"

/* Detached scalar model of retail CSuper::UpdateFrame at 0x460DA0.
 * Start/loop setup at 0x460C10 and 0x460D00 loads cached length from
 * the animation table indexed by actor +0x1F and animation +0x12A.
 * The external resource table and pose are NOT captured by this model.
 * Never use a matching scalar preview as permission for live restore. */
typedef struct SpiderStateAnimation {
    uint32_t resource,animation,frame,fraction,length,end,mode,direction,finished,speed,delta;
} SpiderStateAnimation;
typedef enum SpiderStateAnimationResult {
    SPIDER_ANIM_OK=0,SPIDER_ANIM_ACTOR,SPIDER_ANIM_SHAPE,SPIDER_ANIM_STEP
} SpiderStateAnimationResult;
typedef struct SpiderStateAnimationReport {
    SpiderStateAnimation saved,next;
} SpiderStateAnimationReport;

static uint32_t spider_animation_word(const uint8_t *p){
    return (uint32_t)p[0]|((uint32_t)p[1]<<8);
}
/* Deliberately bounded subset: excludes negative frames/speed and
 * malformed or ambiguous modes. 16.16 rate <=16 frames per nominal
 * update and delta<=6 guarantee non-overflowing native multiplication.
 * For loop mode native wraps once, not modulo; refuse any remaining
 * out-of-range frame rather than silently correcting native behavior. */
static int spider_animation_shape(const SpiderStateAnimation *a){
    return a->resource<=255u && a->animation<=0xffffu &&
        a->length>0u && a->length<=0x7fffu && a->frame<a->length &&
        a->fraction<=0xffffu && a->mode<=1u && a->finished<=1u &&
        (a->direction==0u || a->direction==1u || a->direction==255u) &&
        (a->mode==1u || a->end<a->length) &&
        a->speed<=0x100000u && a->delta<=6u;
}
static int spider_animation_step(const SpiderStateAnimation *in,SpiderStateAnimation *out){
    SpiderStateAnimation a=*in;
    int64_t fixed,frame,increment;
    if(!spider_animation_shape(in))return 0;
    /* Native substitutes delta=2 when the current object delta is 0.
     * With our nonnegative rate bound, IMUL /2 is exactly this. */
    if(!a.delta)a.delta=2u;
    increment=(int64_t)a.speed*a.delta/2;
    fixed=(int64_t)a.frame*65536+a.fraction;
    if(a.direction==1u)fixed+=increment;
    else if(a.direction==255u)fixed-=increment;
    /* Native stores low word then arithmetic-shifts signed high word.
     * Express floor division portably, including negative values. */
    frame=fixed>=0?fixed/65536:-((-fixed+65535)/65536);
    a.fraction=(uint32_t)(fixed-frame*65536);
    if(a.mode==1u){
        if(frame>=(int64_t)a.length)frame-=a.length;
        else if(frame<0)frame+=a.length;
    }else if((a.direction==1u && frame>=(int64_t)a.end) ||
             (a.direction==255u && frame<=(int64_t)a.end)){
        frame=a.end;a.finished=1u;
    }
    if(frame<0 || frame>=(int64_t)a.length)return 0;
    a.frame=(uint32_t)frame;
    *out=a;return 1;
}
static SpiderStateAnimationResult spider_animation_venom_preview(
    const SpiderStateMeta *m,const uint8_t *image,uint32_t n,
    SpiderStateAnimationReport *r){
    SpiderStateActor actor;
    const uint8_t *p;
    SpiderStateAnimation *a;
    memset(r,0,sizeof(*r));
    if(!spider_state_find_actor(m,image,n,m->roots[2],0x53c6b8u,313u,0x468u,&actor))
        return SPIDER_ANIM_ACTOR;
    p=image+actor.off;a=&r->saved;
    a->resource=p[0x1fu];a->animation=spider_animation_word(p+0x12au);
    a->frame=spider_animation_word(p+0x128u);
    a->mode=p[0x140u];a->direction=p[0x141u];a->finished=p[0x142u];
    a->end=spider_animation_word(p+0x144u);a->fraction=spider_animation_word(p+0x146u);
    a->length=spider_animation_word(p+0x148u);a->speed=spider_state_le32(p+0x14cu);
    a->delta=spider_state_le32(p+0x80u);
    if(!spider_animation_shape(a))return SPIDER_ANIM_SHAPE;
    if(!spider_animation_step(a,&r->next))return SPIDER_ANIM_STEP;
    return SPIDER_ANIM_OK;
}
#endif
