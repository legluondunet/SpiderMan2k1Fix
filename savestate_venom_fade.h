#ifndef SPIDER_SAVESTATE_VENOM_FADE_H
#define SPIDER_SAVESTATE_VENOM_FADE_H
#include "savestate_venom_segments.h"

/* Detached scalar model of CVenom's bit-0x100 branch at
 * 0x4EC554..0x4EC6AB. The command14 handler 0x4EA573 waits
 * on this bit, not on audio playback. Other actor updates,
 * rendering flags, sound, and queue unlink are NOT replayed. */
typedef struct SpiderVenomFade {
    uint32_t waiting,other_wait,hold,brightness,shade;
} SpiderVenomFade;
typedef struct SpiderVenomFadeReport {
    uint32_t waits,delta,waiting,other_wait,hold,brightness,shade;
    uint32_t next_waiting,next_hold,next_brightness,next_shade,steps,ticks;
} SpiderVenomFadeReport;
typedef enum SpiderVenomFadeResult {
    SPIDER_FADE_OK=0,SPIDER_FADE_ACTOR,SPIDER_FADE_CHAIN,
    SPIDER_FADE_NOT_APPLICABLE,SPIDER_FADE_SHAPE,SPIDER_FADE_MODEL
} SpiderVenomFadeResult;
static int spider_fade_shape(const SpiderVenomFade *s){
    return s->waiting<=1u && !s->other_wait && s->hold<=2048u &&
        s->brightness<=255u && s->shade<=255u;
}
/* At 0x4EC58C hold += delta; below 50, shade rises by 2*delta,
 * saturating at 255. Otherwise brightness falls by 4*delta.
 * Only once brightness <= 0 does shade fall by 2*delta.
 * The native completion comparison is STRICTLY negative (JNS
 * at 0x4EC651), not <= 0. Delta is bounded to 1..6.
 * Counter model only: no promise of the next native frame. */
static int spider_fade_step(const SpiderVenomFade *in,uint32_t delta,SpiderVenomFade *out){
    SpiderVenomFade s=*in;
    if(!spider_fade_shape(in) || !delta || delta>6u)return 0;
    if(!s.waiting){*out=s;return 1;}
    s.hold+=delta;
    if(s.hold<50u){
        s.shade+=2u*delta;
        if(s.shade>255u)s.shade=255u;
    }else{
        if(s.brightness>4u*delta)s.brightness-=4u*delta;
        else{
            s.brightness=0;
            if(s.shade<2u*delta){
                s.shade=0;s.hold=0;s.waiting=0;
            }else s.shade-=2u*delta;
        }
    }
    *out=s;return 1;
}
/* Fixed-delta projection, not a duration guaranteed by the game.
 * Any unsupported state is rejected; no writes to the input. */
static int spider_fade_project(const SpiderVenomFade *s,uint32_t delta,SpiderVenomFadeReport *r){
    SpiderVenomFade a=*s,b;
    uint32_t i;
    if(!spider_fade_step(&a,delta,&b))return 0;
    r->waiting=s->waiting;r->other_wait=s->other_wait;
    r->hold=s->hold;r->brightness=s->brightness;r->shade=s->shade;r->delta=delta;
    r->next_waiting=b.waiting;r->next_hold=b.hold;
    r->next_brightness=b.brightness;r->next_shade=b.shade;
    for(i=0;a.waiting && i<256u;++i){
        if(!spider_fade_step(&a,delta,&b))return 0;
        a=b;
    }
    if(a.waiting)return 0;
    r->steps=i;r->ticks=i*delta;
    return 1;
}
static SpiderVenomFadeResult spider_fade_preview(const SpiderStateMeta *m,const uint8_t *image,
    uint32_t n,SpiderVenomFadeReport *r){
    SpiderStateActor actor;
    SpiderStateVenomCommands chain;
    SpiderVenomFade s;
    uint32_t flags,delta,i;
    const uint8_t *p;
    memset(r,0,sizeof(*r));
    if(!spider_state_find_actor(m,image,n,m->roots[2],0x53c6b8u,313u,0x468u,&actor))
        return SPIDER_FADE_ACTOR;
    p=image+actor.off;
    if(!spider_state_venom_commands(m,image,n,spider_state_le32(p+0x35cu),&chain))
        return SPIDER_FADE_CHAIN;
    for(i=0;i<chain.count;++i)if(chain.opcode[i]==14u)++r->waits;
    if(!r->waits)return SPIDER_FADE_NOT_APPLICABLE;
    flags=spider_state_le32(p+0x218u);
    s.waiting=(flags&0x100u)!=0;s.other_wait=(flags&0x80u)!=0;
    s.hold=spider_state_le32(p+0x45cu);
    s.brightness=spider_state_le32(p+0x454u);
    s.shade=spider_state_le32(p+0x3acu);
    delta=spider_state_le32(p+0x80u);
    r->waiting=s.waiting;r->other_wait=s.other_wait;
    r->hold=s.hold;r->brightness=s.brightness;r->shade=s.shade;r->delta=delta;
    if(!spider_fade_shape(&s) || s.hold>512u || !delta || delta>6u)return SPIDER_FADE_SHAPE;
    if(!spider_fade_project(&s,delta,r))return SPIDER_FADE_MODEL;
    return SPIDER_FADE_OK;
}
#endif
