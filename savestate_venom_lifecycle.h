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
    uint32_t count,bytes;
} SpiderLifePool;
typedef struct SpiderLifeReport {
    uint32_t old_objects,new_objects,old_bytes,new_bytes,peak_bytes;
    uint32_t staged,retired,rollback_ok,commit_ok,blockers;
} SpiderLifeReport;

static uint32_t spider_life_add(SpiderLifeGraph *g,uint32_t kind,uint32_t bytes,uint32_t owner){
    SpiderLifeObject *o;
    if(g->count>=SPIDER_LIFE_MAX || !bytes || owner>g->count ||
       bytes>0xffffffffu-g->bytes)return 0;
    o=&g->objects[g->count++];
    o->kind=kind;o->bytes=bytes;o->owner=owner;
    g->bytes+=bytes;return g->count;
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
    *out=g;return 1;
}
static int spider_life_pool_valid(const SpiderLifePool *p){
    uint32_t i,count=0,bytes=0;
    if(p->graph.count>SPIDER_LIFE_MAX)return 0;
    for(i=0;i<p->graph.count;++i){
        const SpiderLifeObject *o=&p->graph.objects[i];
        if(o->owner>i || o->link>p->graph.count || !o->bytes)return 0;
        if(!p->occupied[i])continue;
        if(o->owner && !p->occupied[o->owner-1u])return 0;
        ++count;bytes+=o->bytes;
    }
    return count==p->count && bytes==p->bytes;
}
/* Command links are logical, never dereferenced; partial graphs are
 * not published. Retire dependents before their owner. */
static int spider_life_retire(SpiderLifePool *p){
    uint32_t i=p->graph.count;
    while(i--){
        if(!p->occupied[i])continue;
        p->occupied[i]=0;--p->count;p->bytes-=p->graph.objects[i].bytes;
        if(!spider_life_pool_valid(p))return 0;
    }
    return !p->count && !p->bytes;
}
static int spider_life_stage(const SpiderLifeGraph *g,uint32_t fail_at,SpiderLifePool *p){
    uint32_t i;
    memset(p,0,sizeof(*p));p->graph=*g;
    if(!spider_life_pool_valid(p))return -1;
    for(i=0;i<g->count;++i){
        if(i==fail_at){
            if(!spider_life_retire(p))return -1;
            return 0;
        }
        p->occupied[i]=1;++p->count;p->bytes+=g->objects[i].bytes;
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
    for(i=0;i<a.count;++i){
        if(spider_life_stage(&a,i,&staged)!=0 || staged.count || staged.bytes ||
           !spider_life_pool_valid(&old) || old.count!=b.count || old.bytes!=b.bytes)return 0;
        ++r->rollback_ok;
    }
    if(spider_life_stage(&a,0xffffffffu,&staged)!=1)return 0;
    r->staged=staged.count;
    retired=old;
    if(!spider_life_retire(&retired) || !spider_life_pool_valid(&staged) ||
       staged.count!=a.count || staged.bytes!=a.bytes)return 0;
    r->retired=b.count;r->commit_ok=1;
    return 1;
}
#endif
