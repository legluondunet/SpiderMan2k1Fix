#include <assert.h>
#include <string.h>
#include "savestate_arena.h"
static void put(uint8_t *b,unsigned off,uint32_t v){
    unsigned i; for(i=0;i<4;i++) b[off+i]=(uint8_t)(v>>(i*8));
}
int main(void){
    SpiderStateMeta m={0};
    uint8_t bytes[256]={0};
    unsigned counts[2];
    m.bounds[0]=0x10000;m.bounds[1]=0x10040;
    m.bounds[2]=0x10040;m.bounds[3]=0x10100;
    m.free_head[0]=0x10000;m.free_head[1]=0x10040;
    put(bytes,0,32u<<4);put(bytes,64,160u<<4);
    assert(spider_state_free_lists(&m,bytes,256,counts));
    assert(counts[0]==1 && counts[1]==1);
    assert(!spider_state_free_lists(&m,bytes,255,counts));
    put(bytes,68,0x10040);
    assert(!spider_state_free_lists(&m,bytes,256,counts));
    put(bytes,68,0);put(bytes,64,161u<<4);
    assert(!spider_state_free_lists(&m,bytes,256,counts));
    put(bytes,64,160u<<4);put(bytes,72,1);
    assert(!spider_state_free_lists(&m,bytes,256,counts));
    put(bytes,72,0);m.free_head[1]=0x10020;
    assert(!spider_state_free_lists(&m,bytes,256,counts));
    m.free_head[1]=0x10040;m.bounds[2]++;
    assert(!spider_state_free_lists(&m,bytes,256,counts));
    m.bounds[2]--;
    {uint32_t h=spider_state_hash(bytes,256);bytes[255]^=1;
     assert(spider_state_hash(bytes,256)!=h);}
    {
        SpiderStateInventory inv;
        SpiderStateDiff diff;
        SpiderStateMeta oldm=m,newm=m;
        uint8_t old[256]={0},now[256]={0};
        /* Heap 0 one free block; heap 1 two allocated blocks (64 bytes
         * each including header) and a 64-byte free block. */
        oldm.free_head[1]=0x100c0;oldm.used[1]=128;
        put(old,0,32u<<4);
        put(old,64,(32u<<4)|1u);put(old,72,5);
        put(old,128,(32u<<4)|1u);put(old,136,6);
        put(old,192,32u<<4);
        assert(spider_state_inventory(&oldm,old,256,&inv));
        assert(inv.allocated==2 && inv.allocated_bytes==128);
        assert(inv.free_blocks[0]==1 && inv.free_blocks[1]==1);
        memcpy(now,old,sizeof(now));newm=oldm;
        now[96]=1;
        assert(spider_state_diff(&oldm,old,&newm,now,256,&diff));
        assert(diff.retained==2 && diff.changed_payload==1);
        put(now,136,7);
        assert(spider_state_diff(&oldm,old,&newm,now,256,&diff));
        assert(diff.retained==1 && diff.resized_or_reused==1);
        /* Coalesce second allocated block with adjacent free space. */
        put(now,128,96u<<4);put(now,136,0);newm.free_head[1]=0x10080;newm.used[1]=64;
        assert(spider_state_diff(&oldm,old,&newm,now,256,&diff));
        assert(diff.retained==1 && diff.removed==1 && diff.added==0);
        assert(spider_state_diff(&newm,now,&oldm,old,256,&diff));
        assert(diff.added==1 && diff.removed==0);
        ++newm.used[1];assert(!spider_state_inventory(&newm,now,256,&inv));--newm.used[1];
        put(now,64,(32u<<4)|0u);assert(!spider_state_inventory(&newm,now,256,&inv));
        put(now,64,(32u<<4)|1u);put(now,72,0);assert(!spider_state_inventory(&newm,now,256,&inv));
        put(now,72,5);put(now,128,95u<<4);assert(!spider_state_inventory(&newm,now,256,&inv));
    }
    return 0;
}
