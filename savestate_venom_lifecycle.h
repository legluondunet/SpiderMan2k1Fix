#ifndef SPIDER_SAVESTATE_VENOM_LIFECYCLE_H
#define SPIDER_SAVESTATE_VENOM_LIFECYCLE_H
#include "savestate_venom_plan.h"

/* Detached ownership manifest. Sizes are native requested payloads,
 * not allocator footprint or sufficient native initialization.
 * Owner is a one-based local slot (0 = retained actor). Creation
 * and retirement order is abstract, NOT native destructor order.
 * No game constructors, global lists, native pointers or writes. */
#define SPIDER_LIFE_MAX (SPIDER_STATE_VENOM_COMMAND_MAX+6u+SPIDER_VENOM_WEB_MAX+1u)
enum {
    SPIDER_LIFE_COMMAND=1u,SPIDER_LIFE_PATH,SPIDER_LIFE_HELPER,
    SPIDER_LIFE_WEB,SPIDER_LIFE_POINTS,SPIDER_LIFE_RECORDS,
    SPIDER_LIFE_STRIP,SPIDER_LIFE_STRIP_POINTS,SPIDER_LIFE_EFFECT
};
typedef struct SpiderLifeObject {
    uint32_t kind,bytes,owner,link,texture_slot;
} SpiderLifeObject;
typedef struct SpiderLifeGraph {
    uint32_t count,bytes;
    SpiderLifeObject objects[SPIDER_LIFE_MAX];
} SpiderLifeGraph;
typedef struct SpiderLifePool {
    SpiderLifeGraph graph;
    uint8_t occupied[SPIDER_LIFE_MAX];
    uint32_t count,bytes,slot4_borrows;
} SpiderLifePool;
typedef struct SpiderLifeReport {
    uint32_t old_objects,new_objects,old_bytes,new_bytes,peak_bytes;
    uint32_t staged,retired,rollback_ok,commit_ok,blockers;
    uint32_t slot4_old,slot4_new,slot4_peak,slot4_after,slot4_rollback_ok;
} SpiderLifeReport;

static uint32_t spider_life_add(SpiderLifeGraph *g,uint32_t kind,uint32_t bytes,uint32_t owner){
    SpiderLifeObject *o;
    if(g->count>=SPIDER_LIFE_MAX || !bytes || owner>g->count ||
       bytes>0xffffffffu-g->bytes)return 0;
    o=&g->objects[g->count++];
    o->kind=kind;o->bytes=bytes;o->owner=owner;
    g->bytes+=bytes;return g->count;
}
/* V27 validates the entire detached manifest independently of its
 * producer. A slot is a logical identifier, never a native address.
 * The order below is our manifest schema, NOT native list order. */
static int spider_life_matches(const SpiderLifeGraph *g,uint32_t i,uint32_t kind,
    uint32_t bytes,uint32_t owner,uint32_t texture){
    const SpiderLifeObject *o;
    if(i>=g->count)return 0;
    o=&g->objects[i];
    return o->kind==kind && o->bytes==bytes && o->owner==owner &&
        !o->link && o->texture_slot==texture;
}
static int spider_life_graph_valid(const SpiderLifeGraph *g){
    uint32_t i,k,commands=0,bytes=0,n,helper,web,records,strip;
    if(g->count>SPIDER_LIFE_MAX)return 0;
    for(i=0;i<g->count;++i){
        const SpiderLifeObject *o=&g->objects[i];
        if(!o->bytes || o->bytes>0xffffffffu-bytes || o->owner>i)return 0;
        bytes+=o->bytes;
    }
    if(bytes!=g->bytes)return 0;
    while(commands<g->count && g->objects[commands].kind==SPIDER_LIFE_COMMAND)
        ++commands;
    if(commands>SPIDER_STATE_VENOM_COMMAND_MAX)return 0;
    for(i=0;i<commands;++i){
        const SpiderLifeObject *o=&g->objects[i];
        if(o->owner || o->texture_slot ||
           (o->bytes!=12u && o->bytes!=20u && o->bytes!=24u) ||
           (o->bytes==24u && commands!=1u) ||
           o->link!=(i+1u<commands?i+2u:0u))return 0;
    }
    if(commands==g->count)return 1;
    if(commands!=1u)return 0;
    i=commands;
    if(g->objects[i].kind==SPIDER_LIFE_PATH){
        n=g->objects[i].bytes;
        return g->count==2u &&
            (g->objects[0].bytes==20u || g->objects[0].bytes==24u) &&
            (n==32u*12u || n==48u*12u || n==64u*12u) &&
            spider_life_matches(g,i,SPIDER_LIFE_PATH,n,0,0);
    }
    /* A helper owns a web, which owns both point arrays indirectly
     * and the record array. One effect per record borrows slot4.
     * Counts and payload sizes must agree across the entire graph. */
    if(g->objects[0].bytes!=20u || g->count<8u)return 0;
    helper=i+1u;web=i+2u;records=i+4u;
    n=g->objects[i+2u].bytes/16u;
    if(!n || n>SPIDER_VENOM_WEB_MAX || g->count!=7u+n ||
       !spider_life_matches(g,i++,SPIDER_LIFE_HELPER,0x190u,0,0) ||
       !spider_life_matches(g,i++,SPIDER_LIFE_WEB,0x78u,helper,0) ||
       !spider_life_matches(g,i++,SPIDER_LIFE_POINTS,16u*n,web,0) ||
       !spider_life_matches(g,i++,SPIDER_LIFE_RECORDS,28u*n,web,0))return 0;
    for(k=0;k<n;++k)
        if(!spider_life_matches(g,i++,SPIDER_LIFE_EFFECT,0x68u,records,4u))return 0;
    strip=i+1u;
    return spider_life_matches(g,i++,SPIDER_LIFE_STRIP,0x58u,web,0) &&
        spider_life_matches(g,i,SPIDER_LIFE_STRIP_POINTS,32u*n,strip,0);
}
/* Extract requested sizes from validated logical records. Command links
 * are checked as logical indexes. Shared slot4 is never retired. */
static int spider_life_graph(const SpiderVenomComposite *p,SpiderLifeGraph *out){
    SpiderLifeGraph g={0};
    uint32_t i,n,id,helper,web,records,strip,op,words;
    if(p->kind==SPIDER_PLAN_PATH){
        op=p->path.words[0];words=p->path.length;
        if(p->phase.count!=1u || (op!=11u && op!=12u) ||
           words!=spider_state_venom_command_words(op) ||
           p->path.words[1]!=words || p->path.words[words-1u] ||
           p->path.count>SPIDER_VENOM_PATH_MAX ||
           !spider_life_add(&g,SPIDER_LIFE_COMMAND,4u*words,0))return 0;
        if(p->path.count && !spider_life_add(&g,SPIDER_LIFE_PATH,12u*p->path.count,0))return 0;
    }else if(p->kind==SPIDER_PLAN_TIMED || p->kind==SPIDER_PLAN_FADE || p->kind==SPIDER_PLAN_HELPER){
        if(p->queue.count>SPIDER_STATE_VENOM_COMMAND_MAX || p->queue.count!=p->phase.count)return 0;
        for(i=0;i<p->queue.count;++i){
            op=p->queue.words[i][0];words=p->queue.words[i][1];
            if(p->kind==SPIDER_PLAN_HELPER){
                if(p->queue.count!=1u || op!=12u)return 0;
            }else if(op!=6u && op!=8u && (op!=14u || p->kind!=SPIDER_PLAN_FADE))return 0;
            if(words!=spider_state_venom_command_words(op) || words<3u || words>5u ||
               p->queue.words[i][words-1u]!=(i+1u<p->queue.count?i+2u:0u))return 0;
            id=spider_life_add(&g,SPIDER_LIFE_COMMAND,4u*words,0);
            if(!id)return 0;
            g.objects[id-1u].link=p->queue.words[i][words-1u];
        }
        if(p->kind==SPIDER_PLAN_HELPER){
            n=p->helper.count;
            if(p->queue.count!=1u || !spider_geometry_shape(&p->helper))return 0;
            helper=spider_life_add(&g,SPIDER_LIFE_HELPER,0x190u,0);
            web=helper?spider_life_add(&g,SPIDER_LIFE_WEB,0x78u,helper):0;
            if(!web || !spider_life_add(&g,SPIDER_LIFE_POINTS,16u*n,web))return 0;
            records=spider_life_add(&g,SPIDER_LIFE_RECORDS,28u*n,web);
            if(!records)return 0;
            for(i=0;i<n;++i){
                if(!p->helper.segments[i].shared_slot4 || p->helper.segments[i].owns_texture ||
                   !p->helper.segments[i].texture_present)return 0;
                id=spider_life_add(&g,SPIDER_LIFE_EFFECT,0x68u,records);
                if(!id)return 0;
                g.objects[id-1u].texture_slot=4u;
            }
            strip=spider_life_add(&g,SPIDER_LIFE_STRIP,0x58u,web);
            if(!strip || !spider_life_add(&g,SPIDER_LIFE_STRIP_POINTS,32u*n,strip))return 0;
        }
    }else return 0;
    if(!spider_life_graph_valid(&g))return 0;
    *out=g;return 1;
}
static int spider_life_pool_valid(const SpiderLifePool *p){
    uint32_t i,count=0,bytes=0,borrows=0;
    if(p->graph.count>SPIDER_LIFE_MAX)return 0;
    for(i=0;i<p->graph.count;++i){
        const SpiderLifeObject *o=&p->graph.objects[i];
        if(o->owner>i || o->link>p->graph.count || !o->bytes)return 0;
        if(p->occupied[i]>1u)return 0;
        if(!p->occupied[i])continue;
        if(o->owner && !p->occupied[o->owner-1u])return 0;
        if(o->bytes>0xffffffffu-bytes)return 0;
        if(o->texture_slot){
            if(o->kind!=SPIDER_LIFE_EFFECT || o->texture_slot!=4u)return 0;
            ++borrows;
        }
        ++count;bytes+=o->bytes;
    }
    return count==p->count && bytes==p->bytes && borrows==p->slot4_borrows;
}
/* Command links are logical, never dereferenced; partial graphs are
 * not published. Retire dependents before their owner. */
static int spider_life_retire(SpiderLifePool *p){
    uint32_t i=p->graph.count;
    if(!spider_life_graph_valid(&p->graph) || !spider_life_pool_valid(p))return 0;
    while(i--){
        if(!p->occupied[i])continue;
        /* Drop only this simulated borrow. The resource is external
         * even when its local borrower count reaches zero. */
        if(p->graph.objects[i].texture_slot==4u){
            if(!p->slot4_borrows)return 0;
            --p->slot4_borrows;
        }
        p->occupied[i]=0;--p->count;p->bytes-=p->graph.objects[i].bytes;
        if(!spider_life_pool_valid(p))return 0;
    }
    return !p->count && !p->bytes && !p->slot4_borrows;
}
static int spider_life_stage(const SpiderLifeGraph *g,uint32_t fail_at,SpiderLifePool *p){
    uint32_t i;
    if(!spider_life_graph_valid(g))return -1;
    memset(p,0,sizeof(*p));p->graph=*g;
    if(!spider_life_pool_valid(p))return -1;
    for(i=0;i<g->count;++i){
        if(i==fail_at){
            if(!spider_life_retire(p))return -1;
            return 0;
        }
        p->occupied[i]=1;++p->count;p->bytes+=g->objects[i].bytes;
        if(g->objects[i].texture_slot==4u)++p->slot4_borrows;
        if(!spider_life_pool_valid(p))return -1;
    }
    return 1;
}
/* Simulate every staged allocation failure, then successful
 * replacement in private bookkeeping. No real allocations occur. */
static int spider_life_trial(const SpiderVenomComposite *saved,const SpiderVenomComposite *current,
    SpiderLifeReport *r){
    SpiderLifeGraph a,b;
    SpiderLifePool old,staged,retired;
    uint32_t i;
    memset(r,0,sizeof(*r));
    if(!spider_life_graph(saved,&a) || !spider_life_graph(current,&b) ||
       spider_life_stage(&b,0xffffffffu,&old)!=1)return 0;
    r->old_objects=b.count;r->new_objects=a.count;r->old_bytes=b.bytes;r->new_bytes=a.bytes;
    r->peak_bytes=a.bytes+b.bytes;r->blockers=saved->blockers|current->blockers;
    if(!r->blockers)return 0;
    /* V32: counts refer only to effects in these private graphs,
     * not the global texture's native reference count. Even zero
     * known borrowers cannot authorize releasing the shared slot.
     * Keep the lifetime blocker for either helper direction. */
    r->slot4_old=old.slot4_borrows;
    r->slot4_new=saved->kind==SPIDER_PLAN_HELPER?saved->helper.count:0u;
    if(r->slot4_old!=(current->kind==SPIDER_PLAN_HELPER?current->helper.count:0u) ||
       ((r->slot4_old || r->slot4_new) && !(r->blockers&SPIDER_BLOCK_TEXTURE_LIFETIME)))return 0;
    r->slot4_peak=r->slot4_old+r->slot4_new;
    retired=old; /* reference image for rollback checks */
    for(i=0;i<a.count;++i){
        if(spider_life_stage(&a,i,&staged)!=0 || staged.count || staged.bytes ||
           !spider_life_pool_valid(&old) || old.count!=b.count || old.bytes!=b.bytes ||
           memcmp(&old,&retired,sizeof(old)))return 0;
        if(staged.slot4_borrows || old.slot4_borrows!=r->slot4_old)return 0;
        ++r->slot4_rollback_ok;
        ++r->rollback_ok;
    }
    if(spider_life_stage(&a,0xffffffffu,&staged)!=1 ||
       staged.slot4_borrows!=r->slot4_new ||
       old.slot4_borrows+staged.slot4_borrows!=r->slot4_peak)return 0;
    r->staged=staged.count;
    retired=old;
    if(!spider_life_retire(&retired) || !spider_life_pool_valid(&staged) ||
       staged.count!=a.count || staged.bytes!=a.bytes)return 0;
    if(retired.slot4_borrows || staged.slot4_borrows!=r->slot4_new)return 0;
    r->slot4_after=staged.slot4_borrows;
    r->retired=b.count;r->commit_ok=1;
    return 1;
}
/* V33: aggregate independent evidence, never turn a private success
 * into authorization for a native transaction. A refused same-phase
 * script trial does not invalidate the detached cross-phase model;
 * it is explicitly recorded as a separate unsupported operation. */
typedef struct SpiderUnifiedTrial {
    uint32_t passed,refused,blockers,private_ready;
} SpiderUnifiedTrial;
enum {
    SPIDER_UNIFIED_BODY=1u,SPIDER_UNIFIED_COMPOSITE=2u,
    SPIDER_UNIFIED_LIFECYCLE=4u,SPIDER_UNIFIED_SCALARS=8u,
    SPIDER_UNIFIED_SAME_PHASE=16u
};
static void spider_unified_trial(const SpiderBodyListsReport *body,
    int composite_ok,const SpiderVenomCompositeReport *composite,
    int life_ok,const SpiderLifeReport *life,
    int scalar_ok,const SpiderScalarTrial *scalar,int same_phase_ok,
    SpiderUnifiedTrial *r){
    const uint32_t base=SPIDER_UNIFIED_BODY|SPIDER_UNIFIED_COMPOSITE|
        SPIDER_UNIFIED_LIFECYCLE|SPIDER_UNIFIED_SCALARS;
    memset(r,0,sizeof(*r));
    if(body->compared && body->topology_ok==3u && !body->topology_blocked)
        r->passed|=SPIDER_UNIFIED_BODY;
    if(composite_ok && composite->detached && composite->blockers)
        r->passed|=SPIDER_UNIFIED_COMPOSITE;
    if(life_ok && life->commit_ok && life->rollback_ok==life->new_objects &&
       life->slot4_rollback_ok==life->new_objects && life->blockers==composite->blockers &&
       life->slot4_after==life->slot4_new && life->slot4_peak==life->slot4_old+life->slot4_new)
        r->passed|=SPIDER_UNIFIED_LIFECYCLE;
    if(scalar_ok && scalar->ok && scalar->forward_ok && scalar->hash_equal &&
       scalar->fields>=15u && scalar->rollback_cases==scalar->fields+1u)
        r->passed|=SPIDER_UNIFIED_SCALARS;
    if(same_phase_ok && (r->passed&SPIDER_UNIFIED_SCALARS))
        r->passed|=SPIDER_UNIFIED_SAME_PHASE;
    r->refused=(base|SPIDER_UNIFIED_SAME_PHASE)&~r->passed;
    r->blockers=SPIDER_BLOCK_WORLD|SPIDER_BLOCK_POSE|SPIDER_BLOCK_NATIVE_QUEUE|
        SPIDER_BLOCK_SCRIPT_BOUNDARY|composite->blockers|life->blockers;
    r->private_ready=(r->passed&base)==base;
}
#endif
