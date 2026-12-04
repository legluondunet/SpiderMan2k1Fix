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
    return 0;
}
