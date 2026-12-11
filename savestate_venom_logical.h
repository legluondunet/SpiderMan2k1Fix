#ifndef SPIDER_SAVESTATE_VENOM_LOGICAL_H
#define SPIDER_SAVESTATE_VENOM_LOGICAL_H
#include "savestate_venom_script.h"
/* Private typed queue representation, NOT a game-memory image.
 * No native pointers, allocator IDs, or links are serialized. Only
 * opcode 6 (timed animation), 8 (timed target node), and 14 (wait
 * for actor flag 0x100 at +0x218 to clear) are supported as queue
 * records. Opcode 14 external completion is NOT reconstructed.
 * Opcode 12 in particular depends on an actor-owned path buffer.
 */
typedef struct SpiderStateVenomTimed {
    uint32_t opcode,argument,remaining;
} SpiderStateVenomTimed;
typedef struct SpiderStateVenomLogical {
    unsigned count;
    uint32_t wait_flag;
    SpiderStateVenomTimed commands[SPIDER_STATE_VENOM_COMMAND_MAX];
} SpiderStateVenomLogical;
typedef struct SpiderStateVenomPreview {
    unsigned count;
    uint32_t words[SPIDER_STATE_VENOM_COMMAND_MAX][5];
    uint32_t wait_flag;
} SpiderStateVenomPreview;
typedef enum SpiderStateVenomLogicalResult {
    SPIDER_LOGICAL_OK=0,SPIDER_LOGICAL_ACTOR,SPIDER_LOGICAL_CHAIN,
    SPIDER_LOGICAL_UNSUPPORTED,SPIDER_LOGICAL_ARGUMENT,SPIDER_LOGICAL_REBUILD
} SpiderStateVenomLogicalResult;
typedef struct SpiderStateVenomLogicalReport {
    unsigned count;
    uint32_t opcode_mask;
    unsigned rebuilt;
    uint32_t first_opcode,last_opcode,wait_count,wait_flag;
} SpiderStateVenomLogicalReport;

/* Inspect the validated captured list, preserving order but dropping
 * all native addresses. A refused serialization leaves no partial
 * queue that might later be mistaken for a complete one. */
static SpiderStateVenomLogicalResult spider_state_venom_encode(
    const SpiderStateMeta *m,const uint8_t *image,uint32_t n,
    SpiderStateVenomLogical *out,SpiderStateVenomLogicalReport *report){
    SpiderStateActor actor;
    SpiderStateVenomCommands chain;
    SpiderStateVenomLogical local={0};
    unsigned i;
    memset(out,0,sizeof(*out));
    memset(report,0,sizeof(*report));
    if(!spider_state_find_actor(m,image,n,m->roots[2],0x53c6b8u,313u,0x468u,&actor))
        return SPIDER_LOGICAL_ACTOR;
    if(!spider_state_venom_commands(m,image,n,spider_state_le32(image+actor.off+0x35cu),&chain))
        return SPIDER_LOGICAL_CHAIN;
    report->count=chain.count;
    if(chain.count){report->first_opcode=chain.opcode[0];report->last_opcode=chain.opcode[chain.count-1u];}
    for(i=0;i<chain.count;++i)report->opcode_mask|=1u<<chain.opcode[i];
    for(i=0;i<chain.count;++i){
        uint32_t op=chain.opcode[i],off=chain.nodes[i].off;
        SpiderStateVenomTimed *x=&local.commands[i];
        if(op!=6u && op!=8u && op!=14u)return SPIDER_LOGICAL_UNSUPPORTED;
        x->opcode=op;
        /* 0x4E9E1C allocates 12 bytes; constructor sets bit 0x100
         * at actor +0x218 and triggers external work. Handler
         * 0x4EA573 waits while the bit is set, then unlinks.
         * The last DWORD is a link, never an argument. */
        if(op==14u){
            ++report->wait_count;
            local.wait_flag=report->wait_flag=(spider_state_le32(image+actor.off+0x218u)&0x100u)!=0u;
            continue;
        }
        x->argument=spider_state_le32(image+off+8u);
        x->remaining=spider_state_le32(image+off+12u);
        if(!spider_state_venom_timed_args(op,x->argument,x->remaining,m->trg[2]))
            return SPIDER_LOGICAL_ARGUMENT;
    }
    local.count=chain.count;
    *out=local;
    return SPIDER_LOGICAL_OK;
}
/* Detached reconstruction into a bounded array. Link is a ONE-BASED
 * slot index, NOT a pointer and not a native allocation. All five
 * DWORDs are built from validated scalar values. Never call game code
 * with the result. The eventual native adapter must allocate objects
 * afresh and translate slot links to the new allocation addresses. */
static int spider_state_venom_build_preview(const SpiderStateVenomLogical *q,
                                              uint32_t nodes,SpiderStateVenomPreview *out){
    unsigned i;
    memset(out,0,sizeof(*out));
    if(q->count>SPIDER_STATE_VENOM_COMMAND_MAX || q->wait_flag>1u)return 0;
    for(i=0;i<q->count;++i){
        const SpiderStateVenomTimed *x=&q->commands[i];
        if(x->opcode==14u){if(x->argument || x->remaining)return 0;}
        else if(!spider_state_venom_timed_args(x->opcode,x->argument,x->remaining,nodes))return 0;
    }
    for(i=0;i<q->count;++i){
        const SpiderStateVenomTimed *x=&q->commands[i];
        out->words[i][0]=x->opcode;
        if(x->opcode==14u){
            out->words[i][1]=3u;out->words[i][2]=i+1u<q->count?i+2u:0u;
            continue;
        }
        out->words[i][1]=5u;
        out->words[i][2]=x->argument;out->words[i][3]=x->remaining;
        out->words[i][4]=i+1u<q->count?i+2u:0u;
    }
    out->count=q->count;out->wait_flag=q->wait_flag;
    return 1;
}
static int spider_state_venom_check_preview(const SpiderStateVenomLogical *q,
                                              const SpiderStateVenomPreview *p){
    unsigned i;
    if(q->count>SPIDER_STATE_VENOM_COMMAND_MAX || p->count!=q->count || q->wait_flag>1u || p->wait_flag!=q->wait_flag)return 0;
    for(i=0;i<q->count;++i){
        const SpiderStateVenomTimed *x=&q->commands[i];
        const uint32_t *w=p->words[i];
        if(x->opcode==14u){
            if(x->argument || x->remaining || w[0]!=14u || w[1]!=3u ||
               w[2]!=(i+1u<q->count?i+2u:0u) || w[3] || w[4])return 0;
            continue;
        }
        if(w[0]!=x->opcode || w[1]!=5u || w[2]!=x->argument ||
           w[3]!=x->remaining || w[4]!=(i+1u<q->count?i+2u:0u))return 0;
    }
    return 1;
}
static SpiderStateVenomLogicalResult spider_state_venom_preview(
    const SpiderStateMeta *m,const uint8_t *image,uint32_t n,SpiderStateVenomLogicalReport *report){
    SpiderStateVenomLogical q;
    SpiderStateVenomPreview p;
    SpiderStateVenomLogicalResult rc=spider_state_venom_encode(m,image,n,&q,report);
    if(rc!=SPIDER_LOGICAL_OK)return rc;
    if(!spider_state_venom_build_preview(&q,m->trg[2],&p) ||
       !spider_state_venom_check_preview(&q,&p))return SPIDER_LOGICAL_REBUILD;
    report->rebuilt=1;
    return SPIDER_LOGICAL_OK;
}
#endif
