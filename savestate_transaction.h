#ifndef SPIDER_SAVESTATE_TRANSACTION_H
#define SPIDER_SAVESTATE_TRANSACTION_H
#include "savestate_arena.h"

/* Private-buffer proof of concept only. No live object access.
 * Candidate CPlayer layout corroborated by spidey-decomp and the
 * supported retail binary. The selected fields are not a complete
 * player state: collision, camera, animation, script, web bookkeeping
 * and clocks must be reconciled before any live restoration. */
#define SPIDER_STATE_PLAYER_BYTES 0xefcu
#define SPIDER_STATE_PLAYER_FIELDS 5u
#define SPIDER_STATE_FIELD_MAX 24u
typedef struct SpiderStateFieldEdit {
    uint32_t off,len;
    uint8_t expected[SPIDER_STATE_FIELD_MAX],desired[SPIDER_STATE_FIELD_MAX];
} SpiderStateFieldEdit;
typedef struct SpiderStatePlayerPlan {
    SpiderStateFieldEdit edits[SPIDER_STATE_PLAYER_FIELDS];
} SpiderStatePlayerPlan;

/* Resolve the native aligned allocation using the byte preceding the
 * returned pointer, then verify the physical allocated header. */
static int spider_state_block_at(const SpiderStateMeta *m,const uint8_t *data,
                                 uint32_t n,uint32_t player,uint32_t min_size,
                                 SpiderStateBlock *found,uint32_t *off){
    SpiderStateWalk w;
    SpiderStateBlock b;
    SpiderStateInventory inv;
    uint32_t header,adjust;
    int rc;
    if(!spider_state_inventory(m,data,n,&inv))return 0;
    if(player<m->bounds[2] || player>=m->bounds[3] ||
       m->bounds[3]-player<min_size ||
       (player&31u))return 0;
    *off=player-m->bounds[0];
    if(*off<33u)return 0;
    adjust=data[*off-1u];
    if(!adjust || adjust>32u || *off<32u+adjust)return 0;
    header=*off-adjust-32u;
    spider_state_walk_init(&w,m,data);
    while((rc=spider_state_walk_next(&w,&b))>0){
        if(b.off>header)return 0;
        if(b.off!=header)continue;
        if(!b.id || b.size<adjust || b.size-adjust<min_size)return 0;
        *found=b;
        return 1;
    }
    return 0;
}

/* V34: resolve a bounded batch of independent aligned allocations
 * with the same minimum extent. Validate the entire arena once,
 * then walk real physical headers in ascending order. Preserve
 * caller order in the result. No cached pointers or persistent
 * indexes; no partial output on malformed/duplicate requests. */
#define SPIDER_STATE_BATCH_MAX 64u
typedef struct SpiderStateBatchEntry {
    SpiderStateBlock block;
    uint32_t off;
} SpiderStateBatchEntry;
static int spider_state_blocks_at(const SpiderStateMeta *m,const uint8_t *data,
    uint32_t n,const uint32_t *pointers,uint32_t count,uint32_t min_size,
    SpiderStateBatchEntry *out){
    SpiderStateBatchEntry entries[SPIDER_STATE_BATCH_MAX];
    SpiderStateInventory inv;
    SpiderStateWalk w;
    SpiderStateBlock b;
    uint32_t headers[SPIDER_STATE_BATCH_MAX],adjust[SPIDER_STATE_BATCH_MAX];
    uint32_t order[SPIDER_STATE_BATCH_MAX],i,j,k,p,off,matched=0;
    int rc;
    if(!count || count>SPIDER_STATE_BATCH_MAX || !min_size ||
       !spider_state_inventory(m,data,n,&inv))return 0;
    for(i=0;i<count;++i){
        p=pointers[i];
        if(p<m->bounds[2] || p>=m->bounds[3] ||
           m->bounds[3]-p<min_size || (p&31u))return 0;
        off=p-m->bounds[0];
        if(off<33u)return 0;
        adjust[i]=data[off-1u];
        if(!adjust[i] || adjust[i]>32u || off<32u+adjust[i])return 0;
        headers[i]=off-adjust[i]-32u;entries[i].off=off;
        j=i;
        while(j && headers[order[j-1u]]>headers[i]){
            order[j]=order[j-1u];--j;
        }
        if(j && headers[order[j-1u]]==headers[i])return 0;
        order[j]=i;
    }
    spider_state_walk_init(&w,m,data);
    while(matched<count && (rc=spider_state_walk_next(&w,&b))>0){
        k=order[matched];
        if(b.off>headers[k])return 0;
        if(b.off!=headers[k])continue;
        if(!b.id || b.size<adjust[k] || b.size-adjust[k]<min_size)return 0;
        entries[k].block=b;++matched;
    }
    if(matched!=count)return 0;
    memcpy(out,entries,count*sizeof(entries[0]));
    return 1;
}

static int spider_state_player_block(const SpiderStateMeta *m,const uint8_t *data,
                                     uint32_t n,SpiderStateBlock *found,uint32_t *off){
    return spider_state_block_at(m,data,n,m->roots[0],SPIDER_STATE_PLAYER_BYTES,found,off);
}

/* The caller must first reject changed world/cleanup generations.
 * Compare offset, ID, size, class and type. Even these are not proof
 * that all referenced resources are alive. Never copy a pointer field. */
static int spider_state_plan_player(const SpiderStateMeta *saved_m,const uint8_t *saved,
                                    const SpiderStateMeta *live_m,const uint8_t *current,
                                    uint32_t n,SpiderStatePlayerPlan *plan){
    static const uint32_t fields[SPIDER_STATE_PLAYER_FIELDS][2]={
        {0x08u,12u}, /* position */
        {0x14u,6u},  /* angles */
        {0x60u,24u}, /* velocity, acceleration */
        {0xe2u,2u},  /* health */
        {0x5d4u,8u}  /* webbing and reserve; timers excluded */
    };
    SpiderStateBlock a,b;
    uint32_t x,y,vt;
    unsigned i;
    memset(plan,0,sizeof(*plan));
    if(memcmp(saved_m->bounds,live_m->bounds,sizeof(saved_m->bounds)) ||
       !spider_state_player_block(saved_m,saved,n,&a,&x) ||
       !spider_state_player_block(live_m,current,n,&b,&y) ||
       x!=y || a.off!=b.off || a.id!=b.id || a.size!=b.size)return 0;
    vt=spider_state_le32(saved+x);
    if(!vt || vt!=spider_state_le32(current+y) ||
       memcmp(saved+x+0x38u,current+y+0x38u,2))return 0;
    for(i=0;i<SPIDER_STATE_PLAYER_FIELDS;++i){
        SpiderStateFieldEdit *e=&plan->edits[i];
        e->off=y+fields[i][0];e->len=fields[i][1];
        memcpy(e->expected,current+e->off,e->len);
        memcpy(e->desired,saved+x+fields[i][0],e->len);
    }
    return 1;
}

/* Apply all edits to a caller-owned PRIVATE copy or none. Check the
 * expected bytes, non-overlap and bounds before the first change.
 * The expected bytes also form the undo record. No OS calls. */
static int spider_state_edits_valid(const uint8_t *scratch,uint32_t n,
    const SpiderStateFieldEdit *edits,unsigned count){
    unsigned i,j;
    if(!count || count>32u)return 0;
    for(i=0;i<count;++i){
        const SpiderStateFieldEdit *e=&edits[i];
        if(!e->len || e->len>SPIDER_STATE_FIELD_MAX ||
           e->off>n || e->len>n-e->off ||
           memcmp(scratch+e->off,e->expected,e->len))return 0;
        for(j=0;j<i;++j){
            const SpiderStateFieldEdit *p=&edits[j];
            if(e->off<p->off+p->len && p->off<e->off+e->len)return 0;
        }
    }
    return 1;
}
static int spider_state_apply_edits(uint8_t *scratch,uint32_t n,
                                    const SpiderStateFieldEdit *edits,unsigned count,
                                    unsigned *changed){
    unsigned i,j;
    *changed=0;
    if(!spider_state_edits_valid(scratch,n,edits,count))return 0;
    for(i=0;i<count;++i){
        const SpiderStateFieldEdit *e=&edits[i];
        if(memcmp(e->expected,e->desired,e->len))++*changed;
        memcpy(scratch+e->off,e->desired,e->len);
    }
    for(i=0;i<count;++i){
        const SpiderStateFieldEdit *e=&edits[i];
        if(memcmp(scratch+e->off,e->desired,e->len)){
            for(j=0;j<count;++j){
                const SpiderStateFieldEdit *p=&edits[j];
                memcpy(scratch+p->off,p->expected,p->len);
            }
            *changed=0;return 0;
        }
    }
    return 1;
}
/* V33: rehearse every interruption position, including after the
 * last field but before publication. Caller-owned private image ONLY.
 * No external worker or native memory may access this buffer.
 * Each prefix is undone in reverse and checked against the expected
 * bytes; a full image hash is compared before/after the trial. */
typedef struct SpiderScalarTrial {
    uint32_t fields,changed,rollback_cases,forward_ok,hash_equal,ok;
} SpiderScalarTrial;
static int spider_state_rehearse_edits(uint8_t *scratch,uint32_t n,
    const SpiderStateFieldEdit *edits,unsigned count,SpiderScalarTrial *r){
    uint32_t before;
    unsigned stop,i,changed=0;
    memset(r,0,sizeof(*r));
    if(!spider_state_edits_valid(scratch,n,edits,count))return 0;
    r->fields=count;before=spider_state_hash(scratch,n);
    for(stop=0;stop<=count;++stop){
        for(i=0;i<stop;++i)
            memcpy(scratch+edits[i].off,edits[i].desired,edits[i].len);
        /* Check the staged prefix and untouched suffix. */
        for(i=0;i<count;++i){
            const SpiderStateFieldEdit *e=&edits[i];
            if(memcmp(scratch+e->off,i<stop?e->desired:e->expected,e->len)){
                while(stop){const SpiderStateFieldEdit *u=&edits[--stop];
                    memcpy(scratch+u->off,u->expected,u->len);}
                return 0;
            }
        }
        i=stop;
        while(i){const SpiderStateFieldEdit *e=&edits[--i];
            memcpy(scratch+e->off,e->expected,e->len);}
        if(!spider_state_edits_valid(scratch,n,edits,count))return 0;
        ++r->rollback_cases;
    }
    if(!spider_state_apply_edits(scratch,n,edits,count,&changed))return 0;
    r->forward_ok=1;r->changed=changed;
    i=count;
    while(i){const SpiderStateFieldEdit *e=&edits[--i];
        memcpy(scratch+e->off,e->expected,e->len);}
    r->hash_equal=spider_state_hash(scratch,n)==before;
    if(!r->hash_equal || !spider_state_edits_valid(scratch,n,edits,count))return 0;
    r->ok=1;return 1;
}
static int spider_state_apply_private(uint8_t *scratch,uint32_t n,
                                      const SpiderStatePlayerPlan *plan,
                                      unsigned *changed){
    return spider_state_apply_edits(scratch,n,plan->edits,SPIDER_STATE_PLAYER_FIELDS,changed);
}
#endif
