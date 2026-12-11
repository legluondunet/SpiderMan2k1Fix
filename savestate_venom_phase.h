#ifndef SPIDER_SAVESTATE_VENOM_PHASE_H
#define SPIDER_SAVESTATE_VENOM_PHASE_H
#include "savestate_animation.h"

/* Detached cross-phase plan, not a native restore. The TRG loader
 * (0x4DECBE..0x4DECD6) relocates every node table entry in place.
 * Validate the relocated table and compare its normalized offsets,
 * rather than treating absolute node pointers as serialized data.
 * The remainder of the resource must agree byte for byte. */
#define SPIDER_PHASE_NODES 344u
#define SPIDER_PHASE_TABLE_END (12u+4u*SPIDER_PHASE_NODES)
typedef struct SpiderVenomResourceView {
    SpiderStateActor allocation;
    uint32_t offsets[SPIDER_PHASE_NODES];
} SpiderVenomResourceView;
static int spider_venom_resource_view(const SpiderStateMeta *m,const uint8_t *image,
    uint32_t n,SpiderVenomResourceView *v){
    uint32_t base=m->trg[0],off,i,ptr,relative,previous=0;
    memset(v,0,sizeof(*v));
    if(m->trg[2]!=SPIDER_PHASE_NODES || base>0xffffffffu-SPIDER_STATE_VENOM_TRG_BYTES ||
       m->trg[1]!=base+12u ||
       !spider_state_block_at(m,image,n,base,SPIDER_STATE_VENOM_TRG_BYTES,
                              &v->allocation.block,&v->allocation.off))return 0;
    off=v->allocation.off;
    if(spider_state_le32(image+off)!=0x4752545fu ||
       spider_state_le32(image+off+4u)!=0x10002u ||
       spider_state_le32(image+off+8u)!=SPIDER_PHASE_NODES)return 0;
    for(i=0;i<SPIDER_PHASE_NODES;++i){
        ptr=spider_state_le32(image+off+12u+4u*i);
        if(ptr<base)return 0;
        relative=ptr-base;
        if(relative<SPIDER_PHASE_TABLE_END || (relative&1u) ||
           relative>SPIDER_STATE_VENOM_TRG_BYTES-2u || (i && relative<=previous))return 0;
        v->offsets[i]=relative;previous=relative;
    }
    return spider_animation_word(image+off+previous)==255u;
}
static int spider_venom_resource_equal(const uint8_t *a,const SpiderVenomResourceView *av,
    const uint8_t *b,const SpiderVenomResourceView *bv){
    return !memcmp(av->offsets,bv->offsets,sizeof(av->offsets)) &&
        !memcmp(a+av->allocation.off,b+bv->allocation.off,12u) &&
        !memcmp(a+av->allocation.off+SPIDER_PHASE_TABLE_END,
                b+bv->allocation.off+SPIDER_PHASE_TABLE_END,
                SPIDER_STATE_VENOM_TRG_BYTES-SPIDER_PHASE_TABLE_END);
}

typedef struct SpiderVenomPhase {
    uint32_t cursor,elapsed,enabled,flag34c,flag34d,state,substate,target,restart;
    uint32_t next_delay,next_opcode,has_next;
    uint32_t count,opcode_mask,helper,path;
} SpiderVenomPhase;
typedef enum SpiderVenomPhaseKind {
    SPIDER_PHASE_NONE=0,SPIDER_PHASE_TIMED,SPIDER_PHASE_PATH
} SpiderVenomPhaseKind;
typedef struct SpiderVenomPhaseBundle {
    SpiderVenomPhase phase;
    SpiderStateAnimation animation;
    SpiderVenomPhaseKind kind;
    SpiderStateVenomLogical timed;
    SpiderVenomPathState path;
} SpiderVenomPhaseBundle;
typedef struct SpiderVenomPhasePlan {
    SpiderVenomPhase phase;
    SpiderStateAnimation animation;
    SpiderVenomPhaseKind kind;
    SpiderStateVenomPreview timed;
    SpiderVenomPathPreview path;
} SpiderVenomPhasePlan;
typedef enum SpiderVenomPhaseResult {
    SPIDER_PHASE_OK=0,SPIDER_PHASE_ACTOR,SPIDER_PHASE_RESOURCE,
    SPIDER_PHASE_CURSOR,SPIDER_PHASE_CHAIN,SPIDER_PHASE_DEPENDENCY,
    SPIDER_PHASE_ANIMATION,SPIDER_PHASE_REBUILD
} SpiderVenomPhaseResult;
typedef struct SpiderVenomPhaseReport {
    uint32_t differences,old_cursor,new_cursor,old_count,new_count;
    uint32_t old_mask,new_mask,old_kind,new_kind,old_status,new_status;
    unsigned detached;
} SpiderVenomPhaseReport;

/* Read the cursor as a resource-relative offset, not a pointer.
 * Interpreter 0x4E9BE5 reads signed delay and, when ready, opcode.
 * Bounds are not proof that the offset is a legal instruction
 * boundary. Never dispatch or replay the opcode in this preview. */
static SpiderVenomPhaseResult spider_venom_phase_read(
    const SpiderStateMeta *m,const uint8_t *image,uint32_t n,
    const SpiderStateActor *actor,const SpiderVenomResourceView *resource,
    SpiderVenomPhase *s){
    const uint8_t *p=image+actor->off;
    SpiderStateVenomCommands chain;
    uint32_t ptr=spider_state_le32(p+0x358u),i;
    memset(s,0,sizeof(*s));
    s->enabled=p[0x354u];s->elapsed=spider_state_le32(p+0x350u);
    s->flag34c=p[0x34cu];s->flag34d=p[0x34du];
    s->state=spider_state_le32(p+0x31cu);s->substate=spider_state_le32(p+0x320u);
    s->target=spider_state_le32(p+0x360u);s->restart=spider_state_le32(p+0x364u);
    s->helper=spider_state_le32(p+0x398u)!=0u;
    s->path=spider_state_le32(p+0x390u)!=0u;
    if(s->enabled>1u || ptr<m->trg[0])return SPIDER_PHASE_CURSOR;
    s->cursor=ptr-m->trg[0];
    if(s->cursor<resource->offsets[0] || (s->cursor&1u) ||
       s->cursor>SPIDER_STATE_VENOM_TRG_BYTES-2u)return SPIDER_PHASE_CURSOR;
    if(s->enabled){
        if(s->cursor>SPIDER_STATE_VENOM_TRG_BYTES-4u)return SPIDER_PHASE_CURSOR;
        p=image+resource->allocation.off+s->cursor;
        s->next_delay=spider_animation_word(p);
        s->next_opcode=spider_animation_word(p+2u);s->has_next=1u;
    }
    if(!spider_state_venom_commands(m,image,n,spider_state_le32(image+actor->off+0x35cu),&chain))
        return SPIDER_PHASE_CHAIN;
    s->count=chain.count;
    for(i=0;i<chain.count;++i)s->opcode_mask|=1u<<chain.opcode[i];
    return SPIDER_PHASE_OK;
}
static uint32_t spider_venom_phase_differences(const SpiderVenomPhase *a,const SpiderVenomPhase *b){
    uint32_t m=0;
    if(a->cursor!=b->cursor)m|=1u;
    if(a->enabled!=b->enabled)m|=2u;
    if(a->flag34c!=b->flag34c || a->flag34d!=b->flag34d)m|=4u;
    if(a->state!=b->state || a->substate!=b->substate)m|=8u;
    if(a->target!=b->target || a->restart!=b->restart)m|=16u;
    if(a->count!=b->count || a->opcode_mask!=b->opcode_mask)m|=32u;
    if(a->helper!=b->helper || a->path!=b->path)m|=64u;
    if(a->elapsed!=b->elapsed)m|=128u;
    return m;
}
/* Combine the earlier typed subsets. Helper-backed phase is still
 * incomplete, so do not mark it as reconstructible. Both source
 * and destination must be understood to describe a replacement. */
static SpiderVenomPhaseResult spider_venom_phase_bundle(
    const SpiderStateMeta *m,const uint8_t *image,uint32_t n,
    const SpiderVenomPhase *phase,SpiderVenomPhaseBundle *b){
    SpiderStateAnimationReport anim;
    SpiderStateVenomLogicalReport timed;
    SpiderVenomPathReport path;
    memset(b,0,sizeof(*b));b->phase=*phase;
    if(phase->helper)return SPIDER_PHASE_DEPENDENCY;
    /* Opcode 14 queue shape is known, but its external completion
     * owner is not. Keep cross-phase acceptance conservative. */
    if(phase->opcode_mask&(1u<<14))return SPIDER_PHASE_DEPENDENCY;
    if(!phase->path &&
       spider_state_venom_encode(m,image,n,&b->timed,&timed)==SPIDER_LOGICAL_OK)
        b->kind=SPIDER_PHASE_TIMED;
    else if(spider_venom_path_encode(m,image,n,&b->path,&path)==SPIDER_PATH_OK)
        b->kind=SPIDER_PHASE_PATH;
    else return SPIDER_PHASE_DEPENDENCY;
    if(spider_animation_venom_preview(m,image,n,&anim)!=SPIDER_ANIM_OK)
        return SPIDER_PHASE_ANIMATION;
    b->animation=anim.saved;
    return SPIDER_PHASE_OK;
}
/* Construct a fresh detached replacement from the saved bundle.
 * No game address enters the plan; queue links are logical indices.
 * Preserve the saved animation accumulator, not the predicted next
 * frame. The resource cursor remains an offset. This describes the
 * supported subset, not allocator/list/pose or global rollback. */
static int spider_venom_phase_build(const SpiderVenomPhaseBundle *b,SpiderVenomPhasePlan *out){
    SpiderVenomPhasePlan p={0};
    SpiderStateAnimation step;
    if(!spider_animation_step(&b->animation,&step))return 0;
    p.phase=b->phase;p.animation=b->animation;p.kind=b->kind;
    if(b->kind==SPIDER_PHASE_TIMED){
        if(!spider_state_venom_build_preview(&b->timed,SPIDER_PHASE_NODES,&p.timed) ||
           !spider_state_venom_check_preview(&b->timed,&p.timed))return 0;
    }else if(b->kind==SPIDER_PHASE_PATH){
        if(!spider_venom_path_build(&b->path,SPIDER_PHASE_NODES,&p.path) ||
           !spider_venom_path_check(&b->path,&p.path))return 0;
    }else return 0;
    *out=p;return 1;
}
static SpiderVenomPhaseResult spider_venom_phase_trial(
    const SpiderStateMeta *sm,const uint8_t *saved,
    const SpiderStateMeta *cm,const uint8_t *current,uint32_t n,
    SpiderVenomPhaseReport *r){
    SpiderStateActor a,b;
    SpiderVenomResourceView av,bv;
    SpiderVenomPhase old,now;
    SpiderVenomPhaseBundle source,dest;
    SpiderVenomPhasePlan plan;
    SpiderVenomPhaseResult x,y;
    memset(r,0,sizeof(*r));
    if(!spider_state_find_actor(sm,saved,n,sm->roots[2],0x53c6b8u,313u,0x468u,&a) ||
       !spider_state_find_actor(cm,current,n,cm->roots[2],0x53c6b8u,313u,0x468u,&b) ||
       !spider_state_actor_same(&a,&b) ||
       memcmp(sm->bounds,cm->bounds,sizeof(sm->bounds)))return SPIDER_PHASE_ACTOR;
    if(!spider_venom_resource_view(sm,saved,n,&av) ||
       !spider_venom_resource_view(cm,current,n,&bv) ||
       !spider_venom_resource_equal(saved,&av,current,&bv))return SPIDER_PHASE_RESOURCE;
    x=spider_venom_phase_read(sm,saved,n,&a,&av,&old);
    y=spider_venom_phase_read(cm,current,n,&b,&bv,&now);
    r->old_status=x;r->new_status=y;
    if(x!=SPIDER_PHASE_OK)return x;
    if(y!=SPIDER_PHASE_OK)return y;
    r->differences=spider_venom_phase_differences(&old,&now);
    r->old_cursor=old.cursor;r->new_cursor=now.cursor;
    r->old_count=old.count;r->new_count=now.count;
    r->old_mask=old.opcode_mask;r->new_mask=now.opcode_mask;
    x=spider_venom_phase_bundle(sm,saved,n,&old,&source);
    y=spider_venom_phase_bundle(cm,current,n,&now,&dest);
    r->old_status=x;r->new_status=y;
    r->old_kind=source.kind;r->new_kind=dest.kind;
    if(x!=SPIDER_PHASE_OK)return x;
    if(y!=SPIDER_PHASE_OK)return y;
    if(!spider_venom_phase_build(&source,&plan) ||
       memcmp(&plan.phase,&old,sizeof(old)) ||
       memcmp(&plan.animation,&source.animation,sizeof(plan.animation)))
        return SPIDER_PHASE_REBUILD;
    r->detached=1u;return SPIDER_PHASE_OK;
}
#endif
