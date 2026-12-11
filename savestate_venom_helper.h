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
/* Observed raw scalar segment fields only. The legacy names below
 * are not authenticated semantics: source-guided CFT4Bit evidence
 * suggests +44/+48/+4C concern an animation frame array, +3A is
 * protection, and +54/+56 animation speed/scale. Keep the existing
 * conservative ownership/presence tests until retail PE verification.
 * No borrowed resource address is serialized. */
typedef struct SpiderVenomSegment {
    uint32_t base[3],amplitude,rate,phase,offset,fraction;
    uint32_t effect_position[3],effect_color,effect_size[2],effect_visible;
    uint32_t owns_texture,texture_present,shared_slot4;
} SpiderVenomSegment;
typedef struct SpiderVenomHelperState {
    uint32_t node[2],phase,step,age,span,count;
    uint32_t origin[3],direction[3];
    uint32_t points[SPIDER_VENOM_WEB_MAX][4];
    uint32_t strip[SPIDER_VENOM_WEB_MAX*2u][4];
    SpiderVenomSegment segments[SPIDER_VENOM_WEB_MAX];
    uint32_t wave_vector[3],wave_enabled;
} SpiderVenomHelperState;
typedef struct SpiderVenomHelperReport {
    uint32_t phase,age,points,blocks;
    unsigned stamp_preview;
    /* Private captured allocation metadata, not serialized state.
     * Slots 0..2 are retained external dependencies; 3..8 are
     * helper/web/points/records/strip/strip points; 9+ are effects. */
    SpiderVenomHelperGraph graph;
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
    uint32_t effect_ptrs[SPIDER_VENOM_WEB_MAX];
    SpiderStateBatchEntry effect_blocks[SPIDER_VENOM_WEB_MAX];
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
    for(i=0;i<3u;++i)s.wave_vector[i]=spider_state_le32(image+web+0x58u+4u*i);
    s.wave_enabled=image[web+0x6du];
    /* 0x4F8F90 and destructor 0x4F90A8: effect pointer at +0x14
     * in each 28-byte record. 0x40DAED installs class 0x53B39C.
     * Do not serialize effect pointers or global list links. */
    for(i=0;i<r->points;++i)
        effect_ptrs[i]=spider_state_le32(image+records+28u*i+20u);
    if(!spider_state_blocks_at(m,image,n,effect_ptrs,r->points,0x68u,effect_blocks))
        return SPIDER_HELPER_GRAPH;
    for(i=0;i<r->points;++i){
        effect=effect_blocks[i].off;
        /* Batch lookup rejects duplicate effect headers; the graph
         * still rejects aliasing with all previously resolved roles. */
        if(g.count>=SPIDER_VENOM_GRAPH_MAX ||
           spider_state_le32(image+effect)!=0x53b39cu)return SPIDER_HELPER_GRAPH;
        for(j=0;j<g.count;++j)
            if(g.blocks[j].off==effect_blocks[i].block.off)return SPIDER_HELPER_GRAPH;
        g.blocks[g.count++]=effect_blocks[i].block;
        {
            const uint8_t *rec=image+records+28u*i,*fx=image+effect;
            SpiderVenomSegment *seg=&s.segments[i];
            /* 0x4F910F..0x4F913D sets base XYZ; 0x4F9439..0x4F9498
             * uses amplitude/rate/phase; 0x4F95CF..0x4F96D2 uses
             * signed offset and interpolation fraction. 0x4F9634
             * writes effect position, 0x408CC0 updates color,
             * 0x40DADA/0x408C70 set dimensions. */
            for(j=0;j<3u;++j){
                seg->base[j]=spider_state_le32(rec+4u*j);
                seg->effect_position[j]=spider_state_le32(fx+0x10u+4u*j);
            }
            seg->amplitude=rec[12];seg->rate=rec[13];
            seg->phase=(uint32_t)rec[14]|((uint32_t)rec[15]<<8);
            seg->offset=rec[16];seg->fraction=rec[17];
            seg->effect_color=spider_state_le32(fx+0x40u);
            seg->effect_size[0]=(uint32_t)fx[0x54u]|((uint32_t)fx[0x55u]<<8);
            seg->effect_size[1]=(uint32_t)fx[0x56u]|((uint32_t)fx[0x57u]<<8);
            seg->effect_visible=fx[0x3au];
            seg->owns_texture=fx[0x44u]!=0;
            seg->texture_present=spider_state_le32(fx+0x48u)!=0;
            /* 0x4F8F77 pushes 4 to 0x408CF0. Setter reads
             * table[4] (0x56EA74), initializes +48/+4C. Only
             * accept the unadvanced shared resource reference. */
            seg->shared_slot4=!seg->owns_texture && m->web_texture_slot4 &&
                spider_state_le32(fx+0x48u)==m->web_texture_slot4 &&
                spider_state_le32(fx+0x4cu)==m->web_texture_slot4;
        }
        for(j=0;j<4u;++j)s.points[i][j]=spider_state_le32(image+points+16u*i+4u*j);
    }
    for(i=0;i<r->points*2u;++i)
        for(j=0;j<4u;++j)s.strip[i][j]=spider_state_le32(image+strip_points+16u*i+4u*j);
    r->blocks=g.count;r->graph=g;
    *out=s;return SPIDER_HELPER_OK;
}
/* V31: compare successful helper inventories from the same arena.
 * A matching physical header/ID/size is an allocation candidate,
 * not proof of object lifetime or native list membership. A
 * changed role is reported separately, never used to rebind an
 * effect to an unrelated record. No native pointers are emitted. */
typedef struct SpiderHelperIdentityReport {
    uint32_t compared,dependency_same,core_same,core_reused;
    uint32_t effects_saved,effects_current,effects_retained;
    uint32_t effects_removed,effects_added,effects_reused,effects_reordered;
    uint32_t cross_role;
} SpiderHelperIdentityReport;
static int spider_helper_block_same(const SpiderStateBlock *a,const SpiderStateBlock *b){
    return a->off==b->off && a->id==b->id && a->size==b->size;
}
static int spider_helper_inventory_valid(const SpiderVenomHelperReport *r){
    uint32_t i,j;
    if(!r->points || r->points>SPIDER_VENOM_WEB_MAX ||
       r->graph.count!=9u+r->points || r->blocks!=r->graph.count)return 0;
    for(i=0;i<r->graph.count;++i){
        if(!r->graph.blocks[i].id || !r->graph.blocks[i].size)return 0;
        for(j=0;j<i;++j)
            if(r->graph.blocks[i].off==r->graph.blocks[j].off)return 0;
    }
    return 1;
}
static void spider_helper_identity_compare(const SpiderStateMeta *sm,const SpiderVenomHelperReport *a,
    const SpiderStateMeta *cm,const SpiderVenomHelperReport *b,SpiderHelperIdentityReport *r){
    uint32_t i,j;
    memset(r,0,sizeof(*r));
    if(memcmp(sm->bounds,cm->bounds,sizeof(sm->bounds)) ||
       !spider_helper_inventory_valid(a) || !spider_helper_inventory_valid(b))return;
    r->compared=1;
    r->effects_saved=a->points;r->effects_current=b->points;
    for(i=0;i<9u;++i){
        const SpiderStateBlock *x=&a->graph.blocks[i],*y=&b->graph.blocks[i];
        if(spider_helper_block_same(x,y)){
            if(i<3u)r->dependency_same|=1u<<i;
            else r->core_same|=1u<<(i-3u);
        }else if(i>=3u && x->off==y->off)
            r->core_reused|=1u<<(i-3u);
    }
    for(i=0;i<a->graph.count;++i){
        const SpiderStateBlock *x=&a->graph.blocks[i];
        for(j=0;j<b->graph.count;++j){
            const SpiderStateBlock *y=&b->graph.blocks[j];
            if(x->off!=y->off)continue;
            if((i<9u || j<9u) && i!=j)++r->cross_role;
            if(i>=9u && j>=9u){
                if(spider_helper_block_same(x,y)){
                    ++r->effects_retained;
                    if(i!=j)++r->effects_reordered;
                }else ++r->effects_reused;
            }
            break;
        }
    }
    r->effects_removed=r->effects_saved-r->effects_retained;
    r->effects_added=r->effects_current-r->effects_retained;
}

/* V36: authenticated CBit links (+4 previous, +8 next), distinct
 * from CBody. FlatBit root 0x56EA50 and GPolyLine root 0x56E9D8.
 * Follow ONLY bounded private image offsets, then validate every
 * candidate as an actual allocation in batches. Other subclasses
 * may not use this allocator; refuse rather than guess. The global
 * CBit count covers more lists, so it is only an upper bound. */
#define SPIDER_GRAPHICS_LIST_MAX 256u
typedef struct SpiderGraphicsList {
    uint32_t count;
    SpiderStateBlock blocks[SPIDER_GRAPHICS_LIST_MAX];
} SpiderGraphicsList;
typedef struct SpiderGraphicsReport {
    uint32_t valid_mask,alias,count_ok,flat_count,strip_count;
    uint32_t helper_known,effects_expected,effects_found,strip_found;
} SpiderGraphicsReport;
static int spider_graphics_list_read(const SpiderStateMeta *m,const uint8_t *image,
    uint32_t n,uint32_t head,SpiderGraphicsList *out){
    SpiderGraphicsList list={0};
    uint32_t ptrs[SPIDER_GRAPHICS_LIST_MAX],p=head,previous=0,off,i,j,k,batch;
    SpiderStateBatchEntry entries[SPIDER_STATE_BATCH_MAX];
    if(!spider_state_bounds(m) || n!=m->bounds[3]-m->bounds[0])return 0;
    while(p){
        if(list.count>=SPIDER_GRAPHICS_LIST_MAX || p<m->bounds[2] ||
           p>=m->bounds[3] || m->bounds[3]-p<0x3cu || (p&31u))return 0;
        off=p-m->bounds[0];
        if(!spider_state_le32(image+off) ||
           spider_state_le32(image+off+4u)!=previous)return 0;
        for(i=0;i<list.count;++i)if(ptrs[i]==p)return 0;
        ptrs[list.count++]=p;previous=p;
        p=spider_state_le32(image+off+8u);
    }
    for(i=0;i<list.count;i+=batch){
        batch=list.count-i;
        if(batch>SPIDER_STATE_BATCH_MAX)batch=SPIDER_STATE_BATCH_MAX;
        if(!spider_state_blocks_at(m,image,n,ptrs+i,batch,0x3cu,entries))return 0;
        for(j=0;j<batch;++j){
            for(k=0;k<i+j;++k)
                if(list.blocks[k].off==entries[j].block.off)return 0;
            list.blocks[i+j]=entries[j].block;
        }
    }
    *out=list;return 1;
}
static int spider_graphics_has(const SpiderGraphicsList *list,const SpiderStateBlock *b){
    uint32_t i;
    for(i=0;i<list->count;++i)
        if(spider_helper_block_same(&list->blocks[i],b))return 1;
    return 0;
}
static void spider_graphics_report(const SpiderStateMeta *m,const uint8_t *image,
    uint32_t n,const SpiderVenomHelperReport *helper,int helper_ok,SpiderGraphicsReport *r){
    SpiderGraphicsList a,b;
    uint32_t i,j;
    memset(r,0,sizeof(*r));
    if(helper_ok && spider_helper_inventory_valid(helper)){
        r->helper_known=1;r->effects_expected=helper->points;
    }
    if(spider_graphics_list_read(m,image,n,m->graphics_roots[0],&a)){
        r->valid_mask|=1u;r->flat_count=a.count;
    }
    if(spider_graphics_list_read(m,image,n,m->graphics_roots[1],&b)){
        r->valid_mask|=2u;r->strip_count=b.count;
    }
    if(r->valid_mask!=3u)return;
    for(i=0;i<a.count;++i)for(j=0;j<b.count;++j)
        if(a.blocks[i].off==b.blocks[j].off)r->alias=1;
    r->count_ok=!r->alias && a.count+b.count<=m->graphics_count;
    if(!r->count_ok || !r->helper_known)return;
    for(i=0;i<helper->points;++i)
        r->effects_found+=spider_graphics_has(&a,&helper->graph.blocks[9u+i]);
    r->strip_found=spider_graphics_has(&b,&helper->graph.blocks[7]);
}

/* Detached clock preview only. Do not copy saved absolute stamp. */
static SpiderVenomHelperResult spider_venom_helper_preview(
    const SpiderStateMeta *m,const uint8_t *image,uint32_t n,
    uint32_t saved_tick,uint32_t new_tick,SpiderVenomHelperReport *r,
    SpiderVenomHelperState *validated){
    SpiderVenomHelperState s;
    uint32_t stamp;
    SpiderVenomHelperResult rc=spider_venom_helper_encode(m,image,n,saved_tick,&s,r);
    if(rc!=SPIDER_HELPER_OK)return rc;
    if(!spider_state_rebase_stamp(saved_tick,saved_tick-s.age,new_tick,&stamp) ||
       new_tick-stamp!=s.age)return SPIDER_HELPER_CLOCK;
    r->stamp_preview=1;
    if(validated)*validated=s;
    return SPIDER_HELPER_OK;
}
#endif
