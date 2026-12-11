#ifndef SPIDER_SAVESTATE_VENOM_PLAN_H
#define SPIDER_SAVESTATE_VENOM_PLAN_H
#include "savestate_venom_fade.h"

/* A composition of the tested scalar subsets. This is NOT a native
 * transaction. Keep V19's conservative acceptance independent.
 * A nonzero blocker mask is mandatory even for a successful plan. */
enum {
    SPIDER_PLAN_TIMED=1u,SPIDER_PLAN_PATH=2u,SPIDER_PLAN_HELPER=3u,
    SPIDER_PLAN_FADE=4u
};
enum {
    SPIDER_BLOCK_WORLD=1u,SPIDER_BLOCK_POSE=2u,
    SPIDER_BLOCK_NATIVE_QUEUE=4u,SPIDER_BLOCK_SCRIPT_BOUNDARY=8u,
    SPIDER_BLOCK_HELPER_NATIVE=16u,SPIDER_BLOCK_TEXTURE_LIFETIME=32u,
    SPIDER_BLOCK_GLOBAL_WAVE=64u,SPIDER_BLOCK_FADE_NATIVE=128u
};
typedef struct SpiderVenomComposite {
    uint32_t kind,blockers;
    SpiderVenomPhase phase;
    SpiderStateAnimation animation;
    SpiderStateVenomPreview queue;
    SpiderVenomPathPreview path;
    SpiderVenomFade fade;
    SpiderVenomHelperState helper;
} SpiderVenomComposite;
typedef struct SpiderVenomCompositeReport {
    uint32_t saved_kind,current_kind,saved_status,current_status;
    uint32_t blockers,saved_points,current_points,texture_slots,detached;
} SpiderVenomCompositeReport;
typedef enum SpiderVenomCompositeResult {
    SPIDER_COMPOSITE_OK=0,SPIDER_COMPOSITE_ACTOR,SPIDER_COMPOSITE_RESOURCE,
    SPIDER_COMPOSITE_PHASE,SPIDER_COMPOSITE_ANIMATION,SPIDER_COMPOSITE_QUEUE,
    SPIDER_COMPOSITE_HELPER,SPIDER_COMPOSITE_TEXTURE,SPIDER_COMPOSITE_FADE
} SpiderVenomCompositeResult;

/* V36: retail jump table 0x4EB464[13] -> 0x4EA459.
 * Completion tests bit 0 of actor +0x44, NOT animation completion.
 * On completion clear bit, unlink/free record, enable script,
 * and conditionally set HUD pulse 0x60F768 to 300. Otherwise
 * a nonzero +0x142 restarts the current animation via 0x460C10.
 * Model only the single-command handler decision; no native calls,
 * global writes, or change to V24 acceptance. */
/* V37: native Trig_GetLinksPointer 0x4E3880, including its ten-entry
 * jump table at 0x4E3914. No layout is guessed for unhandled types.
 * Incoming edges are structural candidates only: pulse, activate,
 * signal and other operations can use the same link list. */
#define SPIDER_SIGNAL_SOURCE_MAX 8u
typedef struct SpiderSignalReport {
    uint32_t node,node_type,valid,eligible,decoded,malformed,unknown;
    uint32_t incoming,sources[SPIDER_SIGNAL_SOURCE_MAX];
} SpiderSignalReport;
static uint32_t spider_signal_link_offset(uint32_t type){
    switch(type){
    case 1u:return 6u;
    case 2u:case 3u:case 6u:case 8u:case 9u:case 10u:
    case 12u:case 13u:case 1000u:case 1001u:return 2u;
    case 5u:case 20u:case 1002u:return 4u;
    default:return 0u;
    }
}
/* Input must be the normalized, validated resource extent. Check each
 * node's own boundary as well: never walk into the next node on a
 * malformed link count. Only numeric node indices leave this function. */
static void spider_signal_sources(const uint8_t *resource,const SpiderVenomResourceView *view,
    uint32_t target,SpiderSignalReport *r){
    uint32_t i,j,start,end,kind,skip,count,linked,match;
    memset(r,0,sizeof(*r));r->node=target;
    for(i=0;i<SPIDER_SIGNAL_SOURCE_MAX;++i)r->sources[i]=0xffffu;
    if(target>=SPIDER_PHASE_NODES)return;
    for(i=0;i<SPIDER_PHASE_NODES;++i){
        start=view->offsets[i];
        if(start<SPIDER_PHASE_TABLE_END || (start&1u) ||
           start>SPIDER_STATE_VENOM_TRG_BYTES-2u ||
           (i && start<=view->offsets[i-1u]))return;
    }
    r->valid=1;r->node_type=spider_animation_word(resource+view->offsets[target]);
    r->eligible=r->node_type==1u || r->node_type==7u;
    for(i=0;i<SPIDER_PHASE_NODES;++i){
        start=view->offsets[i];
        end=i+1u<SPIDER_PHASE_NODES?view->offsets[i+1u]:SPIDER_STATE_VENOM_TRG_BYTES;
        kind=spider_animation_word(resource+start);
        skip=spider_signal_link_offset(kind);
        if(!skip){++r->unknown;continue;}
        if(end-start<skip+2u){++r->malformed;continue;}
        count=spider_animation_word(resource+start+skip);
        if(count>(end-start-skip-2u)/2u){++r->malformed;continue;}
        match=0;
        for(j=0;j<count;++j){
            linked=spider_animation_word(resource+start+skip+2u+2u*j);
            if(linked>=SPIDER_PHASE_NODES)break;
            if(linked==target)match=1;
        }
        if(j!=count){++r->malformed;continue;}
        ++r->decoded;
        if(match){
            if(r->incoming<SPIDER_SIGNAL_SOURCE_MAX)r->sources[r->incoming]=i;
            ++r->incoming;
        }
    }
}

/* V46: validate a detached, exact-length copy of the relocated TRG.
 * Unlike the save-state view this does not authenticate allocator
 * ownership. No live pointer dereference; publish only on success. */
static int spider_signal_relocated_view(const uint8_t *resource,uint32_t bytes,
    uint32_t base,SpiderVenomResourceView *out){
    SpiderVenomResourceView v={0};
    uint32_t i,p,offset;
    if(bytes!=SPIDER_STATE_VENOM_TRG_BYTES || !base ||
       base>0xffffffffu-bytes || (base&1u) ||
       spider_state_le32(resource)!=0x4752545fu ||
       spider_state_le32(resource+4u)!=0x10002u ||
       spider_state_le32(resource+8u)!=SPIDER_PHASE_NODES)return 0;
    for(i=0;i<SPIDER_PHASE_NODES;++i){
        p=spider_state_le32(resource+12u+4u*i);
        if(p<base)return 0;
        offset=p-base;
        if(offset<SPIDER_PHASE_TABLE_END || (offset&1u) ||
           offset>bytes-2u || (i && offset<=v.offsets[i-1u]))return 0;
        v.offsets[i]=offset;
    }
    if(spider_animation_word(resource+v.offsets[SPIDER_PHASE_NODES-1u])!=255u)return 0;
    *out=v;
    return 1;
}

typedef struct SpiderVenomOp15Observation {
    SpiderVenomPhase phase;
    SpiderStateAnimation animation;
    uint32_t flags218,event_flags44,animation_done_raw;
    uint32_t pulse,pulse_enabled;
    SpiderSignalReport signal;
} SpiderVenomOp15Observation;
typedef struct SpiderOp15Step {
    uint32_t complete,restart_animation,next_flags44,next_enabled,next_pulse,next_count;
} SpiderOp15Step;
static int spider_op15_step(const SpiderVenomOp15Observation *o,SpiderOp15Step *out){
    SpiderOp15Step v={0};
    if(o->phase.count!=1u || o->phase.opcode_mask!=(1u<<15) ||
       o->phase.enabled>1u || o->event_flags44>0xffffu ||
       o->animation_done_raw>255u || o->pulse_enabled>255u)return 0;
    v.next_flags44=o->event_flags44;v.next_enabled=o->phase.enabled;
    v.next_pulse=o->pulse;v.next_count=1;
    if(o->event_flags44&1u){
        v.complete=1;v.next_flags44&=~1u;v.next_enabled=1;v.next_count=0;
        if(o->pulse_enabled)v.next_pulse=300u;
    }else if(o->animation_done_raw)v.restart_animation=1;
    *out=v;return 1;
}

static int spider_venom_op15_observe(const SpiderStateMeta *m,const uint8_t *image,
    uint32_t n,SpiderVenomOp15Observation *out){
    SpiderStateActor actor;
    SpiderVenomResourceView resource;
    SpiderStateAnimationReport anim;
    SpiderVenomOp15Observation o={0};
    if(!spider_state_find_actor(m,image,n,m->roots[2],0x53c6b8u,313u,0x468u,&actor) ||
       !spider_venom_resource_view(m,image,n,&resource) ||
       spider_venom_phase_read(m,image,n,&actor,&resource,&o.phase)!=SPIDER_PHASE_OK ||
       o.phase.count!=1u || o.phase.opcode_mask!=(1u<<15) ||
       spider_animation_venom_preview(m,image,n,&anim)!=SPIDER_ANIM_OK)return 0;
    o.animation=anim.saved;
    o.flags218=spider_state_le32(image+actor.off+0x218u);
    o.event_flags44=spider_animation_word(image+actor.off+0x44u);
    o.animation_done_raw=image[actor.off+0x142u];
    o.pulse=m->op15_pulse;o.pulse_enabled=m->op15_pulse_enabled;
    spider_signal_sources(image+resource.allocation.off,&resource,
        spider_animation_word(image+actor.off+0xdeu),&o.signal);
    *out=o;return 1;
}

/* Capture one helper's known fields, roundtrip geometry, and rebuild
 * oscillator records relative to destination clock. No native pointers
 * enter output. Slot 4 denotes a logical resource, never an address. */
static int spider_composite_helper(const SpiderVenomHelperState *s,uint32_t from,uint32_t to,
    SpiderVenomHelperState *out){
    SpiderVenomHelperState v={0};
    SpiderSegmentPreview report;
    uint8_t wire[SPIDER_GEOMETRY_MAX_BYTES],check[SPIDER_GEOMETRY_MAX_BYTES];
    uint32_t bytes=spider_geometry_encode(s,wire,sizeof(wire));
    if(!bytes || !spider_geometry_decode(wire,bytes,&v) ||
       spider_geometry_encode(&v,check,sizeof(check))!=bytes || memcmp(wire,check,bytes) ||
       !spider_segments_build(s,from,to,v.segments,&report) ||
       report.shared_slot4!=s->count || report.owned_textures || report.missing_textures)return 0;
    memcpy(v.wave_vector,s->wave_vector,sizeof(v.wave_vector));
    v.wave_enabled=s->wave_enabled;
    *out=v;return 1;
}
static SpiderVenomCompositeResult spider_composite_one(
    const SpiderStateMeta *m,const uint8_t *image,uint32_t n,
    const SpiderStateActor *actor,const SpiderVenomResourceView *resource,
    uint32_t from,uint32_t to,int slot_equal,SpiderVenomComposite *out){
    SpiderVenomComposite p={0};
    SpiderStateAnimationReport anim;
    SpiderStateVenomLogical q;
    SpiderStateVenomLogicalReport qr;
    SpiderVenomPathState path;
    SpiderVenomPathReport pr;
    SpiderVenomHelperState helper;
    SpiderVenomHelperReport hr;
    SpiderVenomFadeReport fr;
    uint32_t fade_bits=spider_state_le32(image+actor->off+0x218u)&0x180u;
    p.blockers=SPIDER_BLOCK_WORLD|SPIDER_BLOCK_POSE|SPIDER_BLOCK_NATIVE_QUEUE|SPIDER_BLOCK_SCRIPT_BOUNDARY;
    if(spider_venom_phase_read(m,image,n,actor,resource,&p.phase)!=SPIDER_PHASE_OK)
        return SPIDER_COMPOSITE_PHASE;
    if(spider_animation_venom_preview(m,image,n,&anim)!=SPIDER_ANIM_OK)
        return SPIDER_COMPOSITE_ANIMATION;
    p.animation=anim.saved;
    if(p.phase.helper){
        if(fade_bits || spider_venom_helper_encode(m,image,n,from,&helper,&hr)!=SPIDER_HELPER_OK)
            return SPIDER_COMPOSITE_HELPER;
        if(!slot_equal || !m->web_texture_slot4 ||
           !spider_composite_helper(&helper,from,to,&p.helper))return SPIDER_COMPOSITE_TEXTURE;
        /* helper encoder validates the single opcode12 record. */
        p.queue.count=1;p.queue.words[0][0]=12;p.queue.words[0][1]=5;
        p.queue.words[0][2]=helper.node[0];p.queue.words[0][3]=helper.node[1];
        p.kind=SPIDER_PLAN_HELPER;
        p.blockers|=SPIDER_BLOCK_HELPER_NATIVE|SPIDER_BLOCK_TEXTURE_LIFETIME|SPIDER_BLOCK_GLOBAL_WAVE;
    }else if(!p.phase.path &&
             spider_state_venom_encode(m,image,n,&q,&qr)==SPIDER_LOGICAL_OK){
        if(!spider_state_venom_build_preview(&q,m->trg[2],&p.queue) ||
           !spider_state_venom_check_preview(&q,&p.queue))return SPIDER_COMPOSITE_QUEUE;
        if(qr.wait_count){
            if(qr.wait_count!=1u || spider_fade_preview(m,image,n,&fr)!=SPIDER_FADE_OK ||
               fr.waiting!=q.wait_flag)return SPIDER_COMPOSITE_FADE;
            p.fade.waiting=fr.waiting;p.fade.other_wait=fr.other_wait;
            p.fade.hold=fr.hold;p.fade.brightness=fr.brightness;p.fade.shade=fr.shade;
            p.kind=SPIDER_PLAN_FADE;p.blockers|=SPIDER_BLOCK_FADE_NATIVE;
        }else{
            if(fade_bits)return SPIDER_COMPOSITE_FADE;
            p.kind=SPIDER_PLAN_TIMED;
        }
    }else{
        if(fade_bits)return SPIDER_COMPOSITE_FADE;
        if(spider_venom_path_encode(m,image,n,&path,&pr)!=SPIDER_PATH_OK ||
           !spider_venom_path_build(&path,m->trg[2],&p.path) ||
           !spider_venom_path_check(&path,&p.path))return SPIDER_COMPOSITE_QUEUE;
        p.kind=SPIDER_PLAN_PATH;
    }
    *out=p;return SPIDER_COMPOSITE_OK;
}
/* Compare both input images before producing an independent saved
 * plan. Same actor allocation and normalized resource are required.
 * Blockers cover both creation of saved state and removal of current
 * state. Output is unchanged on refusal. No native calls or edits. */
static SpiderVenomCompositeResult spider_composite_pair(
    const SpiderStateMeta *sm,const uint8_t *saved,uint32_t from,
    const SpiderStateMeta *cm,const uint8_t *current,uint32_t to,uint32_t n,
    SpiderVenomComposite *out,SpiderVenomComposite *current_out,SpiderVenomCompositeReport *r){
    SpiderStateActor a,b;
    SpiderVenomResourceView av,bv;
    SpiderVenomComposite source,dest;
    SpiderVenomCompositeResult x,y;
    int slot_equal=sm->web_texture_slot4 && sm->web_texture_slot4==cm->web_texture_slot4;
    memset(r,0,sizeof(*r));
    if(memcmp(sm->bounds,cm->bounds,sizeof(sm->bounds)) ||
       !spider_state_find_actor(sm,saved,n,sm->roots[2],0x53c6b8u,313u,0x468u,&a) ||
       !spider_state_find_actor(cm,current,n,cm->roots[2],0x53c6b8u,313u,0x468u,&b) ||
       !spider_state_actor_same(&a,&b))return SPIDER_COMPOSITE_ACTOR;
    if(!spider_venom_resource_view(sm,saved,n,&av) ||
       !spider_venom_resource_view(cm,current,n,&bv) ||
       !spider_venom_resource_equal(saved,&av,current,&bv))return SPIDER_COMPOSITE_RESOURCE;
    x=spider_composite_one(sm,saved,n,&a,&av,from,to,slot_equal,&source);
    y=spider_composite_one(cm,current,n,&b,&bv,to,to,slot_equal,&dest);
    r->saved_status=x;r->current_status=y;
    if(x!=SPIDER_COMPOSITE_OK)return x;
    if(y!=SPIDER_COMPOSITE_OK)return y;
    r->saved_kind=source.kind;r->current_kind=dest.kind;
    r->blockers=source.blockers|dest.blockers;
    r->saved_points=source.helper.count;r->current_points=dest.helper.count;
    r->texture_slots=source.helper.count;r->detached=1;
    *out=source;if(current_out)*current_out=dest;
    return SPIDER_COMPOSITE_OK;
}
static SpiderVenomCompositeResult spider_composite_trial(
    const SpiderStateMeta *sm,const uint8_t *saved,uint32_t from,
    const SpiderStateMeta *cm,const uint8_t *current,uint32_t to,uint32_t n,
    SpiderVenomComposite *out,SpiderVenomCompositeReport *r){
    return spider_composite_pair(sm,saved,from,cm,current,to,n,out,0,r);
}
#endif
