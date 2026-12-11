#ifndef SPIDER_SAVESTATE_ACTORS_H
#define SPIDER_SAVESTATE_ACTORS_H
#include "savestate_transaction.h"
/* Private trial only. Exact retail classes authenticated offline:
 * player 0x53c464 (0xefc), camera 0x53b4bc (0x2f4/type 99),
 * Venom 0x53c6b8 (0x468/type 313). No native method calls. */
#define SPIDER_STATE_ACTOR_COUNT 3u
#define SPIDER_STATE_ACTOR_EDITS 32u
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
/* V28: bounded read-only inventories of the two CBody lists whose
 * link layout is already documented above. Other captured roots
 * may have different layouts, and are deliberately not traversed.
 * Allocation matches are candidates, not object lifetime proof. */
#define SPIDER_BODY_LIST_MAX 256u
typedef struct SpiderBodyListEntry {
    SpiderStateActor actor;
    uint32_t vtable,type;
} SpiderBodyListEntry;
typedef struct SpiderBodyList {
    uint32_t count;
    SpiderBodyListEntry items[SPIDER_BODY_LIST_MAX];
} SpiderBodyList;
typedef struct SpiderBodyListDiff {
    uint32_t saved,current,retained,removed,added,reordered;
} SpiderBodyListDiff;
typedef struct SpiderBodyListsReport {
    uint32_t saved_ok,current_ok,saved_alias,current_alias,compared;
    SpiderBodyListDiff lists[2];
    uint32_t topology_ok,topology_blocked,topology_moves[2];
} SpiderBodyListsReport;

static int spider_body_list_read(const SpiderStateMeta *m,const uint8_t *image,
    uint32_t n,uint32_t head,SpiderBodyList *out){
    uint32_t p=head,previous=0,i;
    out->count=0;
    while(p){
        SpiderBodyListEntry e;
        if(out->count>=SPIDER_BODY_LIST_MAX ||
           !spider_state_block_at(m,image,n,p,0x40u,&e.actor.block,&e.actor.off) ||
           spider_state_le32(image+e.actor.off+0x34u)!=previous)return 0;
        for(i=0;i<out->count;++i)
            if(out->items[i].actor.block.off==e.actor.block.off)return 0;
        e.vtable=spider_state_le32(image+e.actor.off);
        e.type=spider_state_le32(image+e.actor.off+0x38u)&0xffffu;
        if(!e.vtable)return 0;
        out->items[out->count++]=e;
        previous=p;p=spider_state_le32(image+e.actor.off+0x20u);
    }
    return 1;
}
static int spider_body_list_alias(const SpiderBodyList *a,const SpiderBodyList *b){
    uint32_t i,j;
    for(i=0;i<a->count;++i)
        for(j=0;j<b->count;++j)
            if(a->items[i].actor.block.off==b->items[j].actor.block.off)return 1;
    return 0;
}
static void spider_body_list_diff(const SpiderBodyList *a,const SpiderBodyList *b,
    SpiderBodyListDiff *r){
    uint32_t i,j,last=0;
    memset(r,0,sizeof(*r));r->saved=a->count;r->current=b->count;
    for(i=0;i<a->count;++i){
        for(j=0;j<b->count;++j){
            if(spider_state_actor_same(&a->items[i].actor,&b->items[j].actor) &&
               a->items[i].vtable==b->items[j].vtable &&
               a->items[i].type==b->items[j].type){
                if(r->retained && j<last)r->reordered=1;
                if(!r->retained || j>last)last=j;
                ++r->retained;break;
            }
        }
    }
    r->removed=a->count-r->retained;r->added=b->count-r->retained;
}
/* V29: one-based slots in a detached doubly linked list. Slot zero
 * is null. No native address or object data is written. Reorder only
 * when both inventories contain precisely the same object identities;
 * creation/deletion and migration between native lists remain blocked. */
typedef struct SpiderBodyTopology {
    uint32_t count,head,tail;
    uint32_t next[SPIDER_BODY_LIST_MAX+1u],previous[SPIDER_BODY_LIST_MAX+1u];
} SpiderBodyTopology;

static int spider_body_topology_valid(const SpiderBodyTopology *t){
    uint8_t seen[SPIDER_BODY_LIST_MAX+1u]={0};
    uint32_t p=t->head,last=0,visited=0;
    if(t->count>SPIDER_BODY_LIST_MAX || t->next[0] || t->previous[0])return 0;
    while(p){
        if(p>t->count || seen[p] || t->previous[p]!=last)return 0;
        seen[p]=1;++visited;last=p;p=t->next[p];
    }
    return visited==t->count && last==t->tail;
}
static int spider_body_topology_move_after(SpiderBodyTopology *t,uint32_t slot,uint32_t after){
    uint32_t prev,next;
    if(!spider_body_topology_valid(t) || !slot || slot>t->count ||
       after>t->count || slot==after)return 0;
    if(t->previous[slot]==after)return 1;
    prev=t->previous[slot];next=t->next[slot];
    if(prev)t->next[prev]=next;else t->head=next;
    if(next)t->previous[next]=prev;else t->tail=prev;
    next=after?t->next[after]:t->head;
    t->previous[slot]=after;t->next[slot]=next;
    if(after)t->next[after]=slot;else t->head=slot;
    if(next)t->previous[next]=slot;else t->tail=slot;
    return spider_body_topology_valid(t);
}
static int spider_body_topology_trial(const SpiderBodyList *saved,const SpiderBodyList *current,
    uint32_t *moves){
    SpiderBodyTopology t={0};
    uint32_t target[SPIDER_BODY_LIST_MAX],i,j,prev=0,p,steps=0;
    uint8_t used[SPIDER_BODY_LIST_MAX+1u]={0};
    if(saved->count!=current->count || saved->count>SPIDER_BODY_LIST_MAX)return 0;
    t.count=current->count;t.head=t.count?1u:0u;t.tail=t.count;
    for(i=1;i<=t.count;++i){
        t.next[i]=i<t.count?i+1u:0u;t.previous[i]=i-1u;
    }
    for(i=0;i<saved->count;++i){
        for(j=0;j<current->count;++j){
            if(spider_state_actor_same(&saved->items[i].actor,&current->items[j].actor) &&
               saved->items[i].vtable==current->items[j].vtable &&
               saved->items[i].type==current->items[j].type)break;
        }
        if(j==current->count || used[j+1u])return 0;
        target[i]=j+1u;used[j+1u]=1;
    }
    if(!spider_body_topology_valid(&t))return 0;
    for(i=0;i<t.count;++i){
        if(t.previous[target[i]]!=prev){
            if(!spider_body_topology_move_after(&t,target[i],prev))return 0;
            ++steps;
        }
        prev=target[i];
    }
    p=t.head;
    for(i=0;i<t.count;++i){
        if(p!=target[i])return 0;
        p=t.next[p];
    }
    if(p || !spider_body_topology_valid(&t))return 0;
    *moves=steps;return 1;
}
static void spider_body_lists_report(const SpiderStateMeta *sm,const uint8_t *saved,
    const SpiderStateMeta *cm,const uint8_t *current,uint32_t n,SpiderBodyListsReport *r){
    SpiderBodyList a[2],b[2];
    uint32_t i;
    memset(r,0,sizeof(*r));
    if(memcmp(sm->bounds,cm->bounds,sizeof(sm->bounds)))return;
    for(i=0;i<2u;++i){
        if(spider_body_list_read(sm,saved,n,sm->roots[i+1u],&a[i]))r->saved_ok|=1u<<i;
        if(spider_body_list_read(cm,current,n,cm->roots[i+1u],&b[i]))r->current_ok|=1u<<i;
    }
    if(r->saved_ok==3u)r->saved_alias=spider_body_list_alias(&a[0],&a[1]);
    if(r->current_ok==3u)r->current_alias=spider_body_list_alias(&b[0],&b[1]);
    if(r->saved_ok!=3u || r->current_ok!=3u || r->saved_alias || r->current_alias)return;
    for(i=0;i<2u;++i){
        spider_body_list_diff(&a[i],&b[i],&r->lists[i]);
        if(r->lists[i].removed || r->lists[i].added)r->topology_blocked|=1u<<i;
        else if(spider_body_topology_trial(&a[i],&b[i],&r->topology_moves[i]))
            r->topology_ok|=1u<<i;
    }
    r->compared=1;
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

/* Diagnose the existing grouped preflight without relaxing it.
 * Bit positions 0/1/2 denote player/camera/Venom. Missing class
 * and identity mismatches are separated; a long clock age is not
 * mistaken for actor replacement. No pointers printed. */
typedef struct SpiderActorPreflight {
    uint32_t bounds_changed,found_saved,found_current,identity_changed;
    uint32_t init_flags,stale_saved,stale_current,alias;
    uint32_t camera_target_saved,camera_target_current,camera_mode_changed;
    uint32_t player_plan_ok;
    uint32_t payload_moved,header_moved,allocation_id_changed,allocation_size_changed;
    uint32_t camera_mode_saved,camera_mode_current;
    uint32_t camera_relation_saved,camera_relation_current;
} SpiderActorPreflight;

/* Distinguish the existing identity predicate's four components.
 * An ID change is evidence of allocation-identity change, not proof
 * of which constructor ran. Missing actors are handled separately. */
enum {
    SPIDER_ID_PAYLOAD=1u,SPIDER_ID_HEADER=2u,SPIDER_ID_GENERATION=4u,SPIDER_ID_SIZE=8u
};
static uint32_t spider_actor_identity_delta(const SpiderStateActor *a,const SpiderStateActor *b){
    uint32_t d=0;
    if(a->off!=b->off)d|=SPIDER_ID_PAYLOAD;
    if(a->block.off!=b->block.off)d|=SPIDER_ID_HEADER;
    if(a->block.id!=b->block.id)d|=SPIDER_ID_GENERATION;
    if(a->block.size!=b->block.size)d|=SPIDER_ID_SIZE;
    return d;
}
enum {
    SPIDER_CAMERA_ABSENT=0u,SPIDER_CAMERA_NULL,SPIDER_CAMERA_PLAYER,
    SPIDER_CAMERA_SELF,SPIDER_CAMERA_VENOM,SPIDER_CAMERA_OTHER,
    SPIDER_CAMERA_AMBIGUOUS
};
/* Classify the existing +0xFC field by equality with independently
 * resolved actor allocations. OTHER is opaque; never dereference it.
 * The +0x2A0 word is observed, not interpreted as an authenticated
 * camera-state transition or restored. */
static uint32_t spider_camera_relation(const SpiderStateMeta *m,const uint8_t *image,
    const SpiderStateActor a[SPIDER_STATE_ACTOR_COUNT],uint32_t found){
    uint32_t ptr,i,matches=0,result=SPIDER_CAMERA_OTHER;
    if(!(found&2u))return SPIDER_CAMERA_ABSENT;
    ptr=spider_state_le32(image+a[1].off+0xfcu);
    if(!ptr)return SPIDER_CAMERA_NULL;
    for(i=0;i<SPIDER_STATE_ACTOR_COUNT;++i){
        if((found&(1u<<i)) && ptr==m->bounds[0]+a[i].off){
            ++matches;result=SPIDER_CAMERA_PLAYER+i;
        }
    }
    return matches>1u?SPIDER_CAMERA_AMBIGUOUS:result;
}
static uint32_t spider_actor_presence(const SpiderStateMeta *m,const uint8_t *image,uint32_t n,
    SpiderStateActor a[SPIDER_STATE_ACTOR_COUNT]){
    uint32_t mask=0;
    if(spider_state_player_block(m,image,n,&a[0].block,&a[0].off) &&
       spider_state_le32(image+a[0].off)==0x53c464u)mask|=1u;
    if(spider_state_find_actor(m,image,n,m->roots[1],0x53b4bcu,99u,0x2f4u,&a[1]))mask|=2u;
    if(spider_state_find_actor(m,image,n,m->roots[2],0x53c6b8u,313u,0x468u,&a[2]))mask|=4u;
    return mask;
}
static void spider_actor_preflight_report(const SpiderStateMeta *sm,const uint8_t *saved,uint32_t saved_tick,
    const SpiderStateMeta *cm,const uint8_t *current,uint32_t current_tick,uint32_t n,SpiderActorPreflight *r){
    SpiderStateActor a[SPIDER_STATE_ACTOR_COUNT],b[SPIDER_STATE_ACTOR_COUNT];
    SpiderStatePlayerPlan plan;
    uint32_t both,i,j,bit,d;
    memset(r,0,sizeof(*r));
    r->bounds_changed=memcmp(sm->bounds,cm->bounds,sizeof(sm->bounds))!=0;
    r->found_saved=spider_actor_presence(sm,saved,n,a);
    r->found_current=spider_actor_presence(cm,current,n,b);
    both=r->found_saved&r->found_current;
    for(i=0;i<SPIDER_STATE_ACTOR_COUNT;++i){
        bit=1u<<i;
        if(!(both&bit))continue;
        d=spider_actor_identity_delta(&a[i],&b[i]);
        if(d)r->identity_changed|=bit;
        if(d&SPIDER_ID_PAYLOAD)r->payload_moved|=bit;
        if(d&SPIDER_ID_HEADER)r->header_moved|=bit;
        if(d&SPIDER_ID_GENERATION)r->allocation_id_changed|=bit;
        if(d&SPIDER_ID_SIZE)r->allocation_size_changed|=bit;
        if((saved[a[i].off+0x46u]|current[b[i].off+0x46u])&4u)r->init_flags|=bit;
        if(saved_tick-spider_state_le32(saved+a[i].off+0x7cu)>6u)r->stale_saved|=bit;
        if(current_tick-spider_state_le32(current+b[i].off+0x7cu)>6u)r->stale_current|=bit;
        for(j=0;j<i;++j)if((both&(1u<<j)) && a[i].block.off==a[j].block.off)r->alias|=bit|(1u<<j);
    }
    if(r->found_saved&2u)r->camera_target_saved=spider_state_le32(saved+a[1].off+0xfcu)==sm->roots[0];
    if(r->found_current&2u)r->camera_target_current=spider_state_le32(current+b[1].off+0xfcu)==cm->roots[0];
    r->camera_relation_saved=spider_camera_relation(sm,saved,a,r->found_saved);
    r->camera_relation_current=spider_camera_relation(cm,current,b,r->found_current);
    if(r->found_saved&2u)r->camera_mode_saved=spider_state_le32(saved+a[1].off+0x2a0u);
    if(r->found_current&2u)r->camera_mode_current=spider_state_le32(current+b[1].off+0x2a0u);
    if(both&2u)r->camera_mode_changed=r->camera_mode_saved!=r->camera_mode_current;
    r->player_plan_ok=spider_state_plan_player(sm,saved,cm,current,n,&plan);
}

#endif
