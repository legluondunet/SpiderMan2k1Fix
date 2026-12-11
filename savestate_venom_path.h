#ifndef SPIDER_SAVESTATE_VENOM_PATH_H
#define SPIDER_SAVESTATE_VENOM_PATH_H
#include "savestate_venom_logical.h"

/* Detached typed subset for the single-command 11/12 queues observed
 * in V15. 0x4ECD80 generates an array of count 12-byte XYZ samples.
 * No pointer, allocation ID, or native command link is serialized.
 * Active path only; the post-path helper object at +0x398 is excluded.
 * This is not a complete animation or mission snapshot. */
#define SPIDER_VENOM_PATH_MAX 64u
typedef struct SpiderVenomPathState {
    uint32_t opcode,arg0,arg1,finished;
    uint32_t count,index;
    uint32_t xyz[SPIDER_VENOM_PATH_MAX][3];
    uint32_t script_offset,elapsed,enabled;
    uint32_t anim,frame;
} SpiderVenomPathState;
typedef struct SpiderVenomPathPreview {
    uint32_t words[6],length,count,index;
    uint32_t xyz[SPIDER_VENOM_PATH_MAX][3];
    uint32_t script_offset,elapsed,enabled,anim,frame;
} SpiderVenomPathPreview;
typedef enum SpiderVenomPathResult {
    SPIDER_PATH_OK=0,SPIDER_PATH_ACTOR,SPIDER_PATH_CHAIN,
    SPIDER_PATH_NOT_SINGLE,SPIDER_PATH_OTHER_OPCODE,
    SPIDER_PATH_PHASE,SPIDER_PATH_ARGUMENT,SPIDER_PATH_DEPENDENCY,
    SPIDER_PATH_BUFFER,SPIDER_PATH_PREVIEW
} SpiderVenomPathResult;
typedef struct SpiderVenomPathReport {
    uint32_t opcode,points,index,finished,script_offset,anim,frame,helper_present;
    unsigned rebuilt;
} SpiderVenomPathReport;

/* For 11: constructor 0x4EA130 stores X/Z coordinates and completion
 * flag. Handler 0x4EAF0D requires animation 7, moves along path after
 * frame 3, frees path and sets completion flag before animation ends.
 * For 12: constructor 0x4EA2B8 stores two node IDs; handler 0x4EA9FC
 * advances along path, then frees it and changes to a helper object
 * (+0x398) when index becomes zero. Refuse that separate object. */
static int spider_venom_path_shape(const SpiderVenomPathState *s,uint32_t nodes){
    if(s->enabled>1u || s->script_offset>SPIDER_STATE_VENOM_TRG_BYTES-2u ||
       (s->script_offset&1u))return 0;
    if(s->opcode==11u){
        if(s->anim!=7u || s->finished>1u)return 0;
        if(s->finished)return s->count==0u && s->index==0u;
        return (s->count==32u || s->count==48u || s->count==64u) &&
            s->index<s->count;
    }
    if(s->opcode==12u)
        return s->finished==0u && s->count==48u && s->index>0u &&
            s->index<s->count && s->arg0<nodes && s->arg1<nodes;
    return 0;
}
static SpiderVenomPathResult spider_venom_path_encode(
    const SpiderStateMeta *m,const uint8_t *image,uint32_t n,
    SpiderVenomPathState *out,SpiderVenomPathReport *report){
    SpiderStateActor actor,resource,path;
    SpiderStateVenomCommands chain;
    SpiderVenomPathState s={0};
    uint32_t ptr,off,cmd,raw_count,raw_index;
    unsigned i,j;
    memset(out,0,sizeof(*out));memset(report,0,sizeof(*report));
    if(!spider_state_find_actor(m,image,n,m->roots[2],0x53c6b8u,313u,0x468u,&actor))
        return SPIDER_PATH_ACTOR;
    if(!spider_state_venom_commands(m,image,n,spider_state_le32(image+actor.off+0x35cu),&chain))
        return SPIDER_PATH_CHAIN;
    if(chain.count!=1u)return SPIDER_PATH_NOT_SINGLE;
    s.opcode=report->opcode=chain.opcode[0];
    if(s.opcode!=11u && s.opcode!=12u)return SPIDER_PATH_OTHER_OPCODE;
    cmd=chain.nodes[0].off;
    s.arg0=spider_state_le32(image+cmd+8u);s.arg1=spider_state_le32(image+cmd+12u);
    s.finished=report->finished=s.opcode==11u?spider_state_le32(image+cmd+16u):0u;
    s.anim=report->anim=spider_state_le32(image+actor.off+0x128u)>>16;
    s.frame=report->frame=spider_state_le32(image+actor.off+0x128u)&0xffffu;
    s.elapsed=spider_state_le32(image+actor.off+0x350u);
    s.enabled=image[actor.off+0x354u];
    ptr=spider_state_le32(image+actor.off+0x358u);
    raw_count=report->points=spider_state_le32(image+actor.off+0x38cu);
    raw_index=report->index=spider_state_le32(image+actor.off+0x394u);
    report->helper_present=spider_state_le32(image+actor.off+0x398u)!=0u;
    if(m->trg[2]!=344u ||
       !spider_state_block_at(m,image,n,m->trg[0],SPIDER_STATE_VENOM_TRG_BYTES,
                              &resource.block,&resource.off) ||
       spider_state_le32(image+resource.off)!=0x4752545fu ||
       ptr<m->trg[0] || ptr-m->trg[0]>SPIDER_STATE_VENOM_TRG_BYTES-2u ||
       (ptr&1u))return SPIDER_PATH_PHASE;
    s.script_offset=report->script_offset=ptr-m->trg[0];
    ptr=spider_state_le32(image+actor.off+0x390u);
    if(report->helper_present || (s.opcode==12u && !raw_index))
        return SPIDER_PATH_DEPENDENCY;
    if(s.opcode==11u && s.finished==1u){
        /* Native free leaves stale count/index. Normalize only the
         * detached absent path; do not write those fields back. */
        if(ptr)return SPIDER_PATH_DEPENDENCY;
    }else{
        s.count=raw_count;s.index=raw_index;
    }
    if(!spider_venom_path_shape(&s,m->trg[2]))return SPIDER_PATH_ARGUMENT;
    if(s.count){
        if(!spider_state_block_at(m,image,n,ptr,s.count*12u,&path.block,&off) ||
           path.block.off==actor.block.off || path.block.off==resource.block.off ||
           path.block.off==chain.nodes[0].block.off)return SPIDER_PATH_BUFFER;
        for(i=0;i<s.count;++i)
            for(j=0;j<3u;++j)s.xyz[i][j]=spider_state_le32(image+off+12u*i+4u*j);
    }
    *out=s;return SPIDER_PATH_OK;
}
static int spider_venom_path_build(const SpiderVenomPathState *s,uint32_t nodes,
                                   SpiderVenomPathPreview *p){
    memset(p,0,sizeof(*p));
    if(!spider_venom_path_shape(s,nodes))return 0;
    p->length=s->opcode==11u?6u:5u;
    p->words[0]=s->opcode;p->words[1]=p->length;
    p->words[2]=s->arg0;p->words[3]=s->arg1;
    if(s->opcode==11u)p->words[4]=s->finished;
    /* Single command: last DWORD is zero; never a game pointer. */
    p->count=s->count;p->index=s->index;
    memcpy(p->xyz,s->xyz,s->count*12u);
    p->script_offset=s->script_offset;p->elapsed=s->elapsed;p->enabled=s->enabled;
    p->anim=s->anim;p->frame=s->frame;
    return 1;
}
static int spider_venom_path_check(const SpiderVenomPathState *s,const SpiderVenomPathPreview *p){
    if((s->opcode!=11u && s->opcode!=12u) || s->count>SPIDER_VENOM_PATH_MAX ||
       p->length!=(s->opcode==11u?6u:5u) ||
       p->words[0]!=s->opcode || p->words[1]!=p->length ||
       p->words[2]!=s->arg0 || p->words[3]!=s->arg1 ||
       p->words[4]!=(s->opcode==11u?s->finished:0u) || p->words[5]!=0u ||
       p->count!=s->count || p->index!=s->index ||
       p->script_offset!=s->script_offset || p->elapsed!=s->elapsed ||
       p->enabled!=s->enabled || p->anim!=s->anim || p->frame!=s->frame)return 0;
    return !memcmp(p->xyz,s->xyz,s->count*12u);
}
static SpiderVenomPathResult spider_venom_path_preview(
    const SpiderStateMeta *m,const uint8_t *image,uint32_t n,SpiderVenomPathReport *report){
    SpiderVenomPathState s;
    SpiderVenomPathPreview p;
    SpiderVenomPathResult rc=spider_venom_path_encode(m,image,n,&s,report);
    if(rc!=SPIDER_PATH_OK)return rc;
    if(!spider_venom_path_build(&s,m->trg[2],&p) ||
       !spider_venom_path_check(&s,&p))return SPIDER_PATH_PREVIEW;
    report->rebuilt=1;return SPIDER_PATH_OK;
}
#endif
