#ifndef SPIDER_SAVESTATE_ACTORS_H
#define SPIDER_SAVESTATE_ACTORS_H
#include "savestate_transaction.h"
/* Private trial only. Exact retail classes authenticated offline:
 * player 0x53c464 (0xefc), camera 0x53b4bc (0x2f4/type 99),
 * Venom 0x53c6b8 (0x468/type 313). No native method calls. */
#define SPIDER_STATE_ACTOR_COUNT 3u
#define SPIDER_STATE_ACTOR_EDITS 20u
typedef struct SpiderStateActor {
    SpiderStateBlock block;
    uint32_t off;
} SpiderStateActor;
typedef struct SpiderStateActorPlan {
    SpiderStateFieldEdit edits[SPIDER_STATE_ACTOR_EDITS];
    unsigned count;
} SpiderStateActorPlan;

/* List link (+0x20 next, +0x34 previous) confirmed by 0x460260.
 * Require every visited item to be a valid aligned native allocation.
 * Reject malformed links, cycles, duplicate target classes and
 * suspended/unlisted actors rather than guessing from arbitrary data. */
static int spider_state_find_actor(const SpiderStateMeta *m,const uint8_t *data,
                                   uint32_t n,uint32_t head,uint32_t vt,uint32_t type,
                                   uint32_t size,SpiderStateActor *out){
    uint32_t p=head,previous=0,off;
    unsigned hops=0,matches=0;
    SpiderStateBlock b;
    while(p){
        if(++hops>256u ||
           !spider_state_block_at(m,data,n,p,0x40u,&b,&off) ||
           spider_state_le32(data+off+0x34u)!=previous)return 0;
        if(spider_state_le32(data+off)==vt){
            if(++matches>1u ||
               (spider_state_le32(data+off+0x38u)&0xffffu)!=type ||
               !spider_state_block_at(m,data,n,p,size,&out->block,&out->off))return 0;
        }
        previous=p;p=spider_state_le32(data+off+0x20u);
    }
    return matches==1u;
}
static int spider_state_actor_set(const SpiderStateMeta *m,const uint8_t *data,
                                  uint32_t n,SpiderStateActor a[SPIDER_STATE_ACTOR_COUNT]){
    if(!spider_state_player_block(m,data,n,&a[0].block,&a[0].off) ||
       spider_state_le32(data+a[0].off)!=0x53c464u ||
       !spider_state_find_actor(m,data,n,m->roots[1],0x53b4bcu,99u,0x2f4u,&a[1]) ||
       !spider_state_find_actor(m,data,n,m->roots[2],0x53c6b8u,313u,0x468u,&a[2]))return 0;
    /* Only the camera actually tracking the player is in this subset.
     * Scripted camera hand-offs and different modes are not restored. */
    return spider_state_le32(data+a[1].off+0xfcu)==m->roots[0];
}
static int spider_state_actor_same(const SpiderStateActor *a,const SpiderStateActor *b){
    return a->off==b->off && a->block.off==b->block.off &&
        a->block.id==b->block.id && a->block.size==b->block.size;
}
/* CBody::EveryFrame (0x460ED0) reads third native tick minus +0x7C.
 * Preserve the saved relative age under the current monotonic clock.
 * Restrict to initialized and recently updated actors; do not guess
 * after long suspension or a backwards counter discontinuity. */
static int spider_state_rebase_stamp(uint32_t old_tick,uint32_t old_stamp,
                                     uint32_t new_tick,uint32_t *stamp){
    uint32_t age=old_tick-old_stamp;
    if(age>6u)return 0;
    *stamp=new_tick-age;
    return 1;
}
static int spider_state_actor_edit(SpiderStateActorPlan *p,uint32_t off,uint32_t len,
                                   const uint8_t *expected,const uint8_t *desired){
    SpiderStateFieldEdit *e;
    if(p->count>=SPIDER_STATE_ACTOR_EDITS || !len || len>SPIDER_STATE_FIELD_MAX)return 0;
    e=&p->edits[p->count++];
    e->off=off;e->len=len;
    memcpy(e->expected,expected,len);memcpy(e->desired,desired,len);
    return 1;
}
/* The caller requires the same world epochs and stable leased clock
 * samples. All three identities checked before generating edits.
 * This intentionally covers only known scalar base fields and the
 * relative CBody stamp. No animation pointers, script IP, list links,
 * AI command blocks, camera modes, or allocator state are written. */
static int spider_state_plan_actors(const SpiderStateMeta *saved_m,const uint8_t *saved,
                                    uint32_t saved_tick,const SpiderStateMeta *live_m,
                                    const uint8_t *current,uint32_t current_tick,
                                    uint32_t n,SpiderStateActorPlan *p){
    static const uint32_t fields[4][2]={{0x08u,12u},{0x14u,6u},{0x60u,24u},{0xe2u,2u}};
    SpiderStateActor a[SPIDER_STATE_ACTOR_COUNT],b[SPIDER_STATE_ACTOR_COUNT];
    SpiderStatePlayerPlan player;
    unsigned i,j;
    uint32_t stamp;
    uint8_t raw[4];
    memset(p,0,sizeof(*p));
    if(memcmp(saved_m->bounds,live_m->bounds,sizeof(saved_m->bounds)) ||
       !spider_state_actor_set(saved_m,saved,n,a) ||
       !spider_state_actor_set(live_m,current,n,b) ||
       memcmp(saved+a[1].off+0x2a0u,current+b[1].off+0x2a0u,4) ||
       !spider_state_plan_player(saved_m,saved,live_m,current,n,&player))return 0;
    for(i=0;i<SPIDER_STATE_ACTOR_COUNT;++i){
        if(!spider_state_actor_same(&a[i],&b[i]) ||
           ((saved[a[i].off+0x46u]|current[b[i].off+0x46u])&4u))return 0;
        for(j=0;j<i;++j)if(a[i].block.off==a[j].block.off)return 0;
    }
    for(i=0;i<SPIDER_STATE_PLAYER_FIELDS;++i)p->edits[p->count++]=player.edits[i];
    for(i=1;i<SPIDER_STATE_ACTOR_COUNT;++i){
        /* Camera has no meaningful combat health; omit its health. */
        for(j=0;j<(i==1u?3u:4u);++j){
            uint32_t off=fields[j][0],len=fields[j][1];
            if(!spider_state_actor_edit(p,b[i].off+off,len,current+b[i].off+off,saved+a[i].off+off))return 0;
        }
    }
    for(i=0;i<SPIDER_STATE_ACTOR_COUNT;++i){
        uint32_t old=spider_state_le32(saved+a[i].off+0x7cu);
        uint32_t now=spider_state_le32(current+b[i].off+0x7cu);
        if(current_tick-now>6u ||
           !spider_state_rebase_stamp(saved_tick,old,current_tick,&stamp))return 0;
        for(j=0;j<4u;++j)raw[j]=(uint8_t)(stamp>>(8u*j));
        if(!spider_state_actor_edit(p,b[i].off+0x7cu,4u,current+b[i].off+0x7cu,raw))return 0;
    }
    return p->count==15u;
}
#endif
