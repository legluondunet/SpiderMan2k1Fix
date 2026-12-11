#ifndef SPIDER_SAVESTATE_VENOM_SCRIPT_H
#define SPIDER_SAVESTATE_VENOM_SCRIPT_H
#include "savestate_actors.h"
/* Retail l5a1_t resource supplied by maintainer: 13,434 bytes.
 * This is a conservative PRIVATE trial for a matching script phase,
 * not a generalized serializer. Unknown opcodes are never rewritten. */
#define SPIDER_STATE_VENOM_TRG_BYTES 13434u
#define SPIDER_STATE_VENOM_COMMAND_MAX 64u
typedef struct SpiderStateVenomCommands {
    SpiderStateActor nodes[SPIDER_STATE_VENOM_COMMAND_MAX];
    uint32_t words[SPIDER_STATE_VENOM_COMMAND_MAX];
    uint32_t opcode[SPIDER_STATE_VENOM_COMMAND_MAX];
    unsigned count;
} SpiderStateVenomCommands;
typedef enum SpiderStateVenomResult {
    SPIDER_VENOM_OK=0,SPIDER_VENOM_ACTOR,SPIDER_VENOM_RESOURCE,
    SPIDER_VENOM_PHASE,SPIDER_VENOM_CHAIN,SPIDER_VENOM_TOPOLOGY,
    SPIDER_VENOM_PAYLOAD,SPIDER_VENOM_CAPACITY
} SpiderStateVenomResult;

/* Exact lengths from constructors in 0x4E9C71..0x4EA427.
 * Unsupported/default dispatch entries have no accepted layout. */
static unsigned spider_state_venom_command_words(uint32_t op){
    switch(op){
    case 2u: case 6u: case 8u: case 12u:return 5u;
    case 5u:return 7u;
    case 10u: case 11u:return 6u;
    case 13u: case 14u: case 15u:return 3u;
    default:return 0u;
    }
}
static int spider_state_venom_timed_args(uint32_t op,uint32_t arg,uint32_t remaining,uint32_t nodes){
    return remaining<=0x7fffffffu &&
        ((op==6u && arg<=0x7fffu) || (op==8u && arg<nodes));
}

/* 0x4EA444-0x4EA452 dispatches command IDs 2..15; default entries
 * 3,4,7,9 point to the assertion path. 0x4E99A5 reads length at +4,
 * then follows the last DWORD. 0x4E99DD releases with aligned delete.
 * Resolve only real allocated blocks in the copied arena. */
static int spider_state_venom_commands(const SpiderStateMeta *m,const uint8_t *data,
                                        uint32_t n,uint32_t head,SpiderStateVenomCommands *out){
    uint32_t p=head,off,words,op,bytes;
    SpiderStateBlock b;
    unsigned i,k;
    memset(out,0,sizeof(*out));
    while(p){
        i=out->count;
        if(i>=SPIDER_STATE_VENOM_COMMAND_MAX ||
           !spider_state_block_at(m,data,n,p,12u,&b,&off))return 0;
        for(k=0;k<i;++k)
            if(out->nodes[k].block.off==b.off)return 0;
        op=spider_state_le32(data+off);
        words=spider_state_le32(data+off+4u);
        if(words<3u || words>64u || words!=spider_state_venom_command_words(op))return 0;
        bytes=words*4u;
        if(!spider_state_block_at(m,data,n,p,bytes,&b,&off))return 0;
        out->nodes[i].block=b;out->nodes[i].off=off;
        out->opcode[i]=op;out->words[i]=words;
        ++out->count;
        p=spider_state_le32(data+off+bytes-4u);
    }
    return 1;
}

/* Source retail 0x4E9B23 increments +0x350 by CBody delta (+0x80);
 * 0x4E9BE5 reads the 16-bit delay at the script cursor (+0x358),
 * compares elapsed, resets it and advances that cursor. 0x4E9CAA
 * constructs command 8, five DWORDs: opcode,length,node,remaining,next.
 * 0x4EA67A subtracts delta from remaining, sets actor +0x360 from
 * the node, or removes the command when expired. Opcode 6 at
 * 0x4EA5E5 similarly decrements a duration and selects an animation.
 * 0x4EC88A consumes
 * +0x360 via Trig_GetPosition. Only elapsed and remaining durations
 * are edited; script pointer, current phase, flags and nodes must
 * already agree. All other command bytes must agree, not be copied.
 * On refusal, restore plan count and leave every existing edit intact. */
static SpiderStateVenomResult spider_state_extend_venom_plan(
    const SpiderStateMeta *saved_m,const uint8_t *saved,
    const SpiderStateMeta *live_m,const uint8_t *current,uint32_t n,
    SpiderStateActorPlan *plan,unsigned *commands,unsigned *timers){
    SpiderStateActor a,b,resource_a,resource_b;
    SpiderStateVenomCommands old,now;
    uint32_t script_a,script_b,ra,rb,offa,offb,bytes;
    unsigned i,initial=plan->count,planned_timers=0;
    SpiderStateVenomResult rc=SPIDER_VENOM_OK;
    *commands=*timers=0;
    if(initial>SPIDER_STATE_ACTOR_EDITS ||
       memcmp(saved_m->bounds,live_m->bounds,sizeof(saved_m->bounds)) ||
       !spider_state_find_actor(saved_m,saved,n,saved_m->roots[2],0x53c6b8u,313u,0x468u,&a) ||
       !spider_state_find_actor(live_m,current,n,live_m->roots[2],0x53c6b8u,313u,0x468u,&b) ||
       !spider_state_actor_same(&a,&b))return SPIDER_VENOM_ACTOR;
    /* TRG loader allocates file bytes via 0x4581A0 at 0x4DEC25.
     * Compare resource allocation and its entire known file extent,
     * not just a reused address. No old resource pointer is installed. */
    ra=saved_m->trg[0];rb=live_m->trg[0];
    if(memcmp(saved_m->trg,live_m->trg,sizeof(saved_m->trg)) ||
       saved_m->trg[2]!=344u ||
       !spider_state_block_at(saved_m,saved,n,ra,SPIDER_STATE_VENOM_TRG_BYTES,
                              &resource_a.block,&resource_a.off) ||
       !spider_state_block_at(live_m,current,n,rb,SPIDER_STATE_VENOM_TRG_BYTES,
                              &resource_b.block,&resource_b.off) ||
       !spider_state_actor_same(&resource_a,&resource_b) ||
       spider_state_le32(saved+resource_a.off)!=0x4752545fu ||
       memcmp(saved+resource_a.off,current+resource_b.off,SPIDER_STATE_VENOM_TRG_BYTES))
        return SPIDER_VENOM_RESOURCE;
    script_a=spider_state_le32(saved+a.off+0x358u);
    script_b=spider_state_le32(current+b.off+0x358u);
    if(script_a!=script_b || (script_a&1u) || script_a<ra ||
       script_a-ra>SPIDER_STATE_VENOM_TRG_BYTES-2u ||
       saved[a.off+0x354u]!=current[b.off+0x354u] ||
       saved[a.off+0x34cu]!=current[b.off+0x34cu] ||
       saved[a.off+0x34du]!=current[b.off+0x34du] ||
       memcmp(saved+a.off+0x31cu,current+b.off+0x31cu,8u) ||
       memcmp(saved+a.off+0x360u,current+b.off+0x360u,8u))
        return SPIDER_VENOM_PHASE;
    if(!spider_state_venom_commands(saved_m,saved,n,spider_state_le32(saved+a.off+0x35cu),&old) ||
       !spider_state_venom_commands(live_m,current,n,spider_state_le32(current+b.off+0x35cu),&now))
        return SPIDER_VENOM_CHAIN;
    if(old.count!=now.count)return SPIDER_VENOM_TOPOLOGY;
    *commands=old.count;
    for(i=0;i<old.count;++i){
        if(!spider_state_actor_same(&old.nodes[i],&now.nodes[i]) ||
           old.opcode[i]!=now.opcode[i] || old.words[i]!=now.words[i]){
            rc=SPIDER_VENOM_TOPOLOGY;goto refuse;
        }
        offa=old.nodes[i].off;offb=now.nodes[i].off;bytes=old.words[i]*4u;
        if(old.opcode[i]==6u || old.opcode[i]==8u){
            /* 6: animation number; 8: native node index.
             * Neither argument is a pointer. Reject negative durations. */
            if(memcmp(saved+offa,current+offb,12u) ||
               memcmp(saved+offa+16u,current+offb+16u,4u) ||
               !spider_state_venom_timed_args(old.opcode[i],spider_state_le32(saved+offa+8u),
                                              spider_state_le32(saved+offa+12u),saved_m->trg[2]) ||
               !spider_state_venom_timed_args(now.opcode[i],spider_state_le32(current+offb+8u),
                                              spider_state_le32(current+offb+12u),live_m->trg[2])){
                rc=SPIDER_VENOM_PAYLOAD;goto refuse;
            }
            if(!spider_state_actor_edit(plan,offb+12u,4u,current+offb+12u,saved+offa+12u)){
                rc=SPIDER_VENOM_CAPACITY;goto refuse;
            }
            ++planned_timers;
        }else if(memcmp(saved+offa,current+offb,bytes)){
            rc=SPIDER_VENOM_PAYLOAD;goto refuse;
        }
    }
    if(!spider_state_actor_edit(plan,b.off+0x350u,4u,current+b.off+0x350u,saved+a.off+0x350u)){
        rc=SPIDER_VENOM_CAPACITY;goto refuse;
    }
    *timers=planned_timers;
    return SPIDER_VENOM_OK;
refuse:
    plan->count=initial;
    return rc;
}
#endif
