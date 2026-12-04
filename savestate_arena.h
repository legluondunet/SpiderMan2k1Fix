#ifndef SPIDER_SAVESTATE_ARENA_H
#define SPIDER_SAVESTATE_ARENA_H
#include <stdint.h>
#define SPIDER_STATE_ARENA_MAX (32u*1024u*1024u)
typedef struct SpiderStateMeta {
    uint32_t bounds[4],free_head[2],used[2],allocator_id;
    uint32_t roots[11],trg[3],mode;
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
#endif
