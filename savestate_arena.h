#ifndef SPIDER_SAVESTATE_ARENA_H
#define SPIDER_SAVESTATE_ARENA_H
#include <stdint.h>
#include <string.h>
#define SPIDER_STATE_ARENA_MAX (32u*1024u*1024u)
typedef struct SpiderStateMeta {
    uint32_t bounds[4],free_head[2],used[2],allocator_id;
    uint32_t roots[11],trg[3],mode;
    /* Opaque captured value, compared only; never dereferenced or restored. */
    uint32_t web_texture_slot4;
    /* V36 authenticated CBit list roots/count and opcode15 HUD pulse. */
    uint32_t graphics_roots[2],graphics_count,op15_pulse,op15_pulse_enabled;
} SpiderStateMeta;
static uint32_t spider_state_hash(const uint8_t *p,uint32_t n){
    uint32_t h=2166136261u;
    while(n--){h^=*p++;h*=16777619u;}
    return h;
}
static uint32_t spider_state_le32(const uint8_t *p){
    return (uint32_t)p[0] | ((uint32_t)p[1]<<8) |
        ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}
static int spider_state_bounds(const SpiderStateMeta *m){
    return m->bounds[0]>=0x10000u && m->bounds[1]>m->bounds[0] &&
        m->bounds[1]==m->bounds[2] && m->bounds[3]>m->bounds[2] &&
        m->bounds[1]-m->bounds[0]==64u &&
        m->bounds[3]-m->bounds[2]>=32u &&
        m->bounds[3]-m->bounds[0]<=SPIDER_STATE_ARENA_MAX;
}
/* Validate sorted free lists in a private image, never live memory.
 * Header: upper 28 bits size, next +4, ID +8, header 32 bytes.
 * This is not a proof of complete arena validity or restorability. */
static int spider_state_free_lists(const SpiderStateMeta *m,const uint8_t *data,
                                  uint32_t n,unsigned count[2]){
    unsigned i;
    if(!m || !data || !count || !spider_state_bounds(m) ||
       n!=m->bounds[3]-m->bounds[0])return 0;
    for(i=0;i<2;++i){
        uint32_t lo=m->bounds[2*i],hi=m->bounds[2*i+1];
        uint32_t p=m->free_head[i],previous_end=lo;
        count[i]=0;
        while(p){
            uint32_t off,size,next;
            if(p<previous_end || p<lo || p>=hi || hi-p<32u ||
               ++count[i]>n/32u)return 0;
            off=p-m->bounds[0];
            if(off>n-32u)return 0;
            size=spider_state_le32(data+off)>>4;
            next=spider_state_le32(data+off+4u);
            if(size>hi-p-32u || spider_state_le32(data+off+8u)!=0u)return 0;
            previous_end=p+32u+size;
            if(next && next<previous_end)return 0;
            p=next;
        }
    }
    return 1;
}
/* Walk physical headers from each heap's start to its exact end. Free
 * list membership is authoritative; allocated headers have a nonzero
 * ID and the correct heap nibble. Reconcile native Used (header+payload).
 * No pointer-valued payload is interpreted by this generic inventory. */
typedef struct SpiderStateBlock {
    uint32_t off,size,id;
} SpiderStateBlock;
typedef struct SpiderStateWalk {
    const SpiderStateMeta *meta;
    const uint8_t *data;
    uint32_t pos,free_next,used;
    unsigned heap;
} SpiderStateWalk;
typedef struct SpiderStateInventory {
    unsigned allocated,free_blocks[2];
    uint32_t allocated_bytes;
} SpiderStateInventory;
typedef struct SpiderStateDiff {
    unsigned retained,changed_payload,resized_or_reused,removed,added;
} SpiderStateDiff;
static void spider_state_walk_init(SpiderStateWalk *w,const SpiderStateMeta *m,const uint8_t *data){
    w->meta=m;w->data=data;w->heap=0;w->pos=m->bounds[0];
    w->free_next=m->free_head[0];w->used=0;
}
/* Returns one physical block, including free blocks (id == 0).
 * A negative result means malformed/inconsistent image. */
static int spider_state_walk_next(SpiderStateWalk *w,SpiderStateBlock *b){
    uint32_t hi,packed,total;
    while(w->heap<2u && w->pos==w->meta->bounds[2u*w->heap+1u]){
        if(w->free_next || w->used!=w->meta->used[w->heap])return -1;
        ++w->heap;
        if(w->heap<2u){
            w->pos=w->meta->bounds[2u*w->heap];
            w->free_next=w->meta->free_head[w->heap];w->used=0;
        }
    }
    if(w->heap==2u)return 0;
    hi=w->meta->bounds[2u*w->heap+1u];
    if(w->pos>hi || hi-w->pos<32u ||
       (w->free_next && w->free_next<w->pos))return -1;
    b->off=w->pos-w->meta->bounds[0];
    packed=spider_state_le32(w->data+b->off);
    b->size=packed>>4;
    b->id=spider_state_le32(w->data+b->off+8u);
    if((b->size&3u) || b->size>hi-w->pos-32u)return -1;
    total=32u+b->size;
    if(w->pos==w->free_next){
        if(b->id!=0u)return -1;
        w->free_next=spider_state_le32(w->data+b->off+4u);
        if(w->free_next && (w->free_next<w->pos+total || w->free_next>=hi))return -1;
    }else{
        if(!b->id || b->id>0x7fffffffu || (packed&15u)!=w->heap ||
           (w->free_next && w->free_next<w->pos+total))return -1;
        w->used+=total;
    }
    w->pos+=total;
    return 1;
}
static int spider_state_inventory(const SpiderStateMeta *m,const uint8_t *data,uint32_t n,
                                  SpiderStateInventory *out){
    SpiderStateWalk w;
    SpiderStateBlock b;
    unsigned counts[2];
    int rc;
    memset(out,0,sizeof(*out));
    if(!spider_state_free_lists(m,data,n,counts))return 0;
    spider_state_walk_init(&w,m,data);
    while((rc=spider_state_walk_next(&w,&b))>0){
        if(b.id){++out->allocated;out->allocated_bytes+=32u+b.size;}
        else ++out->free_blocks[w.heap];
    }
    return rc==0 && out->free_blocks[0]==counts[0] &&
        out->free_blocks[1]==counts[1];
}
static int spider_state_next_allocated(SpiderStateWalk *w,SpiderStateBlock *b){
    int rc;
    do {rc=spider_state_walk_next(w,b);}while(rc>0 && !b->id);
    return rc;
}
/* Same generation and same arena bounds are caller requirements.
 * Matching offset/ID/size is an allocation candidate, not an object
 * lifetime proof or permission to write its payload. */
static int spider_state_diff(const SpiderStateMeta *oldm,const uint8_t *old,
                             const SpiderStateMeta *newm,const uint8_t *now,
                             uint32_t n,SpiderStateDiff *out){
    SpiderStateWalk a,b;
    SpiderStateBlock x,y;
    SpiderStateInventory ia,ib;
    int rx,ry;
    memset(out,0,sizeof(*out));
    if(memcmp(oldm->bounds,newm->bounds,sizeof(oldm->bounds)) ||
       !spider_state_inventory(oldm,old,n,&ia) ||
       !spider_state_inventory(newm,now,n,&ib))return 0;
    spider_state_walk_init(&a,oldm,old);spider_state_walk_init(&b,newm,now);
    rx=spider_state_next_allocated(&a,&x);ry=spider_state_next_allocated(&b,&y);
    while(rx>0 || ry>0){
        if(rx<0 || ry<0)return 0;
        if(rx>0 && (!ry || x.off<y.off)){
            ++out->removed;rx=spider_state_next_allocated(&a,&x);
        }else if(ry>0 && (!rx || y.off<x.off)){
            ++out->added;ry=spider_state_next_allocated(&b,&y);
        }else{
            if(x.id==y.id && x.size==y.size){
                ++out->retained;
                if(memcmp(old+x.off+32u,now+y.off+32u,x.size))++out->changed_payload;
            }else ++out->resized_or_reused;
            rx=spider_state_next_allocated(&a,&x);ry=spider_state_next_allocated(&b,&y);
        }
    }
    return rx==0 && ry==0 &&
        out->retained+out->resized_or_reused+out->removed==ia.allocated &&
        out->retained+out->resized_or_reused+out->added==ib.allocated;
}

#endif
