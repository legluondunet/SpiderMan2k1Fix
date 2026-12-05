#include <assert.h>
#include <string.h>
#include "savestate_actors.h"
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
    {
        SpiderStateMeta saved_m={0},current_m;
        SpiderStatePlayerPlan plan,bad;
        uint8_t saved[8192]={0},current[8192]={0},original[8192];
        const unsigned p=128u;
        unsigned changed=0,i,j;
        saved_m.bounds[0]=0x10000;saved_m.bounds[1]=0x10040;
        saved_m.bounds[2]=0x10040;saved_m.bounds[3]=0x12000;
        saved_m.free_head[0]=0x10000;
        saved_m.free_head[1]=0x10000+4192;
        saved_m.used[1]=4128;saved_m.roots[0]=0x10000+p;
        put(saved,0,32u<<4);
        put(saved,64,(4096u<<4)|1u);put(saved,72,17u);
        put(saved,4192,(8192u-4192u-32u)<<4);
        saved[p-1]=32;
        put(saved,p,0x53b000);
        saved[p+0x38]=3;
        put(saved,p+0x08,123);
        put(saved,p+0x5d4,0x1000);
        put(saved,p+0x5d8,2);
        saved[p+0xe2]=80;
        current_m=saved_m;
        memcpy(current,saved,sizeof(current));
        put(current,p+0x08,456);
        put(current,p+0x60,34);
        put(current,p+0x5d4,512);
        current[p+0xe2]=40;
        put(current,p+0x3c,0x12345678);
        memcpy(original,current,sizeof(original));
        assert(spider_state_plan_player(&saved_m,saved,&current_m,current,8192,&plan));
        bad=plan;bad.edits[1].off=bad.edits[0].off;
        memcpy(bad.edits[1].expected,current+bad.edits[1].off,bad.edits[1].len);
        assert(!spider_state_apply_private(current,8192,&bad,&changed));
        assert(!memcmp(current,original,sizeof(current)));
        bad=plan;bad.edits[4].off=8191;
        assert(!spider_state_apply_private(current,8192,&bad,&changed));
        assert(!memcmp(current,original,sizeof(current)));
        bad=plan;bad.edits[4].expected[0]^=1;
        assert(!spider_state_apply_private(current,8192,&bad,&changed));
        assert(!memcmp(current,original,sizeof(current)));
        assert(spider_state_apply_private(current,8192,&plan,&changed));
        assert(changed==4);
        for(i=0;i<8192;++i){
            int selected=0;
            for(j=0;j<SPIDER_STATE_PLAYER_FIELDS;++j)
                if(i>=plan.edits[j].off && i-plan.edits[j].off<plan.edits[j].len)selected=1;
            assert(current[i]==(selected?saved[i]:original[i]));
        }
        memcpy(current,original,sizeof(current));put(current,72,18);
        assert(!spider_state_plan_player(&saved_m,saved,&current_m,current,8192,&plan));
        put(current,72,17);put(current,p,0x53b004);
        assert(!spider_state_plan_player(&saved_m,saved,&current_m,current,8192,&plan));
        put(current,p,0x53b000);current[p-1]=0;
        assert(!spider_state_plan_player(&saved_m,saved,&current_m,current,8192,&plan));
    }
    {
        SpiderStateMeta oldm={0},newm;
        SpiderStateActorPlan group;
        uint8_t saved[8192]={0},now[8192],original[8192];
        unsigned changed=0,i,j,selected;
        uint32_t rebased=0;
        const unsigned p=128u,cam=4256u,v=5216u;
        oldm.bounds[0]=0x10000;oldm.bounds[1]=0x10040;
        oldm.bounds[2]=0x10040;oldm.bounds[3]=0x12000;
        oldm.free_head[0]=0x10000;oldm.free_head[1]=0x10000+6400u;
        oldm.used[1]=6400u-64u;
        oldm.roots[0]=0x10000+p;oldm.roots[1]=0x10000+cam;oldm.roots[2]=0x10000+v;
        put(saved,0,32u<<4);
        put(saved,64,(4096u<<4)|1u);put(saved,72,17u);
        put(saved,4192,(928u<<4)|1u);put(saved,4200,18u);
        put(saved,5152,(1216u<<4)|1u);put(saved,5160,19u);
        put(saved,6400,(8192u-6400u-32u)<<4);
        saved[p-1]=saved[cam-1]=saved[v-1]=32;
        put(saved,p,0x53c464);put(saved,cam,0x53b4bc);put(saved,v,0x53c6b8);
        put(saved,p+0x38,3);put(saved,cam+0x38,99);put(saved,v+0x38,313);
        put(saved,cam+0xfc,oldm.roots[0]);put(saved,cam+0x2a0,1);
        put(saved,p+0x7c,98);put(saved,cam+0x7c,99);put(saved,v+0x7c,97);
        put(saved,p+8,123);put(saved,cam+8,456);put(saved,v+8,789);
        newm=oldm;memcpy(now,saved,sizeof(now));
        put(now,p+8,888);put(now,cam+8,999);put(now,v+8,1000);
        put(now,p+0x7c,198);put(now,cam+0x7c,198);put(now,v+0x7c,198);
        put(now,v+0x334,0xdeadbeef);
        memcpy(original,now,sizeof(now));
        assert(spider_state_plan_actors(&oldm,saved,100,&newm,now,200,8192,&group));
        assert(group.count==15);
        assert(spider_state_apply_edits(now,8192,group.edits,group.count,&changed));
        assert(changed==5);
        assert(spider_state_le32(now+p+8)==123 && spider_state_le32(now+cam+8)==456 &&
               spider_state_le32(now+v+8)==789);
        assert(spider_state_le32(now+p+0x7c)==198 && spider_state_le32(now+cam+0x7c)==199 &&
               spider_state_le32(now+v+0x7c)==197);
        for(i=0;i<8192;++i){
            selected=0;
            for(j=0;j<group.count;++j)if(i>=group.edits[j].off && i-group.edits[j].off<group.edits[j].len)selected=1;
            if(!selected)assert(now[i]==original[i]);
        }
        memcpy(now,original,sizeof(now));put(now,v+0x20,newm.roots[2]);
        assert(!spider_state_plan_actors(&oldm,saved,100,&newm,now,200,8192,&group));
        memcpy(now,original,sizeof(now));put(now,5160,20);
        assert(!spider_state_plan_actors(&oldm,saved,100,&newm,now,200,8192,&group));
        memcpy(now,original,sizeof(now));put(now,cam+0xfc,0);
        assert(!spider_state_plan_actors(&oldm,saved,100,&newm,now,200,8192,&group));
        memcpy(now,original,sizeof(now));put(now,cam+0x2a0,2);
        assert(!spider_state_plan_actors(&oldm,saved,100,&newm,now,200,8192,&group));
        memcpy(now,original,sizeof(now));now[v+0x46]=4;
        assert(!spider_state_plan_actors(&oldm,saved,100,&newm,now,200,8192,&group));
        memcpy(now,original,sizeof(now));put(now,v+0x7c,180);
        assert(!spider_state_plan_actors(&oldm,saved,100,&newm,now,200,8192,&group));
        assert(spider_state_rebase_stamp(1u,0xffffffffu,100u,&rebased) && rebased==98u);
        assert(!spider_state_rebase_stamp(100u,101u,200u,&rebased));
        assert(!spider_state_rebase_stamp(100u,90u,200u,&rebased));
    }
    return 0;
}
