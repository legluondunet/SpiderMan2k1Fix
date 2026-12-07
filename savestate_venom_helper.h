#ifndef SPIDER_SAVESTATE_VENOM_HELPER_H
#define SPIDER_SAVESTATE_VENOM_HELPER_H
#include "savestate_venom_path.h"

/* Opcode 12 after path completion (0x4EAD63): helper allocated at
 * 0x4EACF9 (0x190 bytes), vtable 0x53C784 at 0x4F6F7F.
 * Owns a 0x78-byte web object (0x53C758) at +0x17C, whose
 * constructor creates point arrays, segment records, individual
 * effects, and another strip. Native constructors touch global
 * lists and RNG; do not invoke them as a reconstruction shortcut.
 * This is a private dependency inventory + scalar clock model,
 * NOT a serializer or restorer of the entire helper graph. */
#define SPIDER_VENOM_WEB_MAX 40u
#define SPIDER_VENOM_GRAPH_MAX (SPIDER_VENOM_WEB_MAX+9u)
typedef struct SpiderVenomHelperGraph {
    SpiderStateBlock blocks[SPIDER_VENOM_GRAPH_MAX];
    unsigned count;
} SpiderVenomHelperGraph;
typedef struct SpiderVenomHelperState {
    uint32_t node[2],phase,step,age,span,count;
    uint32_t origin[3],direction[3];
    uint32_t points[SPIDER_VENOM_WEB_MAX][4];
    uint32_t strip[SPIDER_VENOM_WEB_MAX*2u][4];
} SpiderVenomHelperState;
typedef struct SpiderVenomHelperReport {
    uint32_t phase,age,points,blocks;
    unsigned stamp_preview;
} SpiderVenomHelperReport;
typedef enum SpiderVenomHelperResult {
    SPIDER_HELPER_OK=0,SPIDER_HELPER_ACTOR,SPIDER_HELPER_COMMAND,
    SPIDER_HELPER_PHASE,SPIDER_HELPER_OBJECT,SPIDER_HELPER_GRAPH,
    SPIDER_HELPER_CLOCK
} SpiderVenomHelperResult;

/* A repeated allocation is not independent ownership. Reject aliases
 * with the actor, command, helper, web, arrays or another effect.
 * The block reader validates alignment, real allocation and extent. */
static int spider_venom_graph_add(SpiderVenomHelperGraph *g,const SpiderStateMeta *m,
    const uint8_t *image,uint32_t n,uint32_t ptr,uint32_t size,uint32_t *off){
    SpiderStateBlock b;
    unsigned i;
    if(g->count>=SPIDER_VENOM_GRAPH_MAX ||
       !spider_state_block_at(m,image,n,ptr,size,&b,off))return 0;
    for(i=0;i<g->count;++i)if(g->blocks[i].off==b.off)return 0;
    g->blocks[g->count++]=b;return 1;
}
static SpiderVenomHelperResult spider_venom_helper_encode(
    const SpiderStateMeta *m,const uint8_t *image,uint32_t n,uint32_t tick,
    SpiderVenomHelperState *out,SpiderVenomHelperReport *r){
    SpiderStateActor actor;
    SpiderStateVenomCommands chain;
    SpiderVenomHelperGraph g={0};
    SpiderVenomHelperState s={0};
    uint32_t cmd,helper,web,strip,points,records,strip_points,effect,ptr,i,j;
    memset(out,0,sizeof(*out));memset(r,0,sizeof(*r));
    if(!spider_state_find_actor(m,image,n,m->roots[2],0x53c6b8u,313u,0x468u,&actor))
        return SPIDER_HELPER_ACTOR;
    if(!spider_state_venom_commands(m,image,n,spider_state_le32(image+actor.off+0x35cu),&chain) ||
       chain.count!=1u || chain.opcode[0]!=12u)return SPIDER_HELPER_COMMAND;
    cmd=chain.nodes[0].off;
    s.node[0]=spider_state_le32(image+cmd+8u);s.node[1]=spider_state_le32(image+cmd+12u);
    ptr=spider_state_le32(image+actor.off+0x398u);
    if(!ptr || spider_state_le32(image+actor.off+0x390u) ||
       spider_state_le32(image+actor.off+0x394u) ||
       m->trg[2]!=344u || s.node[0]>=m->trg[2] || s.node[1]>=m->trg[2])
        return SPIDER_HELPER_PHASE;
    g.blocks[g.count++]=actor.block;g.blocks[g.count++]=chain.nodes[0].block;
    if(!spider_venom_graph_add(&g,m,image,n,m->trg[0],SPIDER_STATE_VENOM_TRG_BYTES,&i) ||
       spider_state_le32(image+i)!=0x4752545fu ||
       !spider_venom_graph_add(&g,m,image,n,ptr,0x190u,&helper) ||
       spider_state_le32(image+helper)!=0x53c784u)return SPIDER_HELPER_OBJECT;
    s.phase=r->phase=spider_state_le32(image+helper+0x180u);
    s.step=spider_state_le32(image+helper+0x184u);
    s.age=r->age=tick-spider_state_le32(image+helper+0x7cu);
    if(s.phase<0x800u || s.phase>0x1000u || s.age>6u)return SPIDER_HELPER_CLOCK;
    /* 0x4F7270 computes position from origin (+0x10C),
     * span (+0x108) and direction (+0x170). 0x4F7310 updates
     * phase using third native tick minus last-update stamp. */
    s.span=spider_state_le32(image+helper+0x108u);
    for(i=0;i<3u;++i){
        s.origin[i]=spider_state_le32(image+helper+0x10cu+4u*i);
        s.direction[i]=spider_state_le32(image+helper+0x170u+4u*i);
    }
    if(!spider_venom_graph_add(&g,m,image,n,spider_state_le32(image+helper+0x17cu),0x78u,&web) ||
       spider_state_le32(image+web)!=0x53c758u)return SPIDER_HELPER_OBJECT;
    s.count=r->points=spider_state_le32(image+web+0x3cu);
    if(!r->points || r->points>SPIDER_VENOM_WEB_MAX)return SPIDER_HELPER_GRAPH;
    if(!spider_venom_graph_add(&g,m,image,n,spider_state_le32(image+web+0x40u),r->points*16u,&points) ||
       !spider_venom_graph_add(&g,m,image,n,spider_state_le32(image+web+0x64u),r->points*28u,&records) ||
       !spider_venom_graph_add(&g,m,image,n,spider_state_le32(image+web+0x68u),0x58u,&strip) ||
       spider_state_le32(image+strip)!=0x53b420u ||
       spider_state_le32(image+strip+0x3cu)!=r->points*2u ||
       !spider_venom_graph_add(&g,m,image,n,spider_state_le32(image+strip+0x40u),r->points*32u,&strip_points))
        return SPIDER_HELPER_GRAPH;
    /* 0x4F8F90 and destructor 0x4F90A8: effect pointer at +0x14
     * in each 28-byte record. 0x40DAED installs class 0x53B39C.
     * Do not serialize effect pointers or global list links. */
    for(i=0;i<r->points;++i){
        ptr=spider_state_le32(image+records+28u*i+20u);
        if(!spider_venom_graph_add(&g,m,image,n,ptr,0x68u,&effect) ||
           spider_state_le32(image+effect)!=0x53b39cu)return SPIDER_HELPER_GRAPH;
        for(j=0;j<4u;++j)s.points[i][j]=spider_state_le32(image+points+16u*i+4u*j);
    }
    for(i=0;i<r->points*2u;++i)
        for(j=0;j<4u;++j)s.strip[i][j]=spider_state_le32(image+strip_points+16u*i+4u*j);
    r->blocks=g.count;
    *out=s;return SPIDER_HELPER_OK;
}
/* Detached clock preview only. Do not copy saved absolute stamp. */
static SpiderVenomHelperResult spider_venom_helper_preview(
    const SpiderStateMeta *m,const uint8_t *image,uint32_t n,
    uint32_t saved_tick,uint32_t new_tick,SpiderVenomHelperReport *r){
    SpiderVenomHelperState s;
    uint32_t stamp;
    SpiderVenomHelperResult rc=spider_venom_helper_encode(m,image,n,saved_tick,&s,r);
    if(rc!=SPIDER_HELPER_OK)return rc;
    if(!spider_state_rebase_stamp(saved_tick,saved_tick-s.age,new_tick,&stamp) ||
       new_tick-stamp!=s.age)return SPIDER_HELPER_CLOCK;
    r->stamp_preview=1;return SPIDER_HELPER_OK;
}
#endif
