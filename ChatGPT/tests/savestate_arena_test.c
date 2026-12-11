#include <assert.h>
#include <string.h>
#include "savestate_venom_lifecycle.h"
#include "venom_delay_gate.h"
#include "player_script_model.h"
#include "player_heading_model.h"
#include "script_cadence_model.h"
#include "script_wait_model.h"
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
        {
            SpiderScalarTrial trial;
            assert(spider_state_rehearse_edits(current,8192,plan.edits,SPIDER_STATE_PLAYER_FIELDS,&trial));
            assert(trial.ok && trial.forward_ok && trial.hash_equal &&
                trial.fields==5 && trial.rollback_cases==6 && trial.changed==4);
            assert(!memcmp(current,original,sizeof(current)));
            assert(!spider_state_rehearse_edits(current,8192,bad.edits,SPIDER_STATE_PLAYER_FIELDS,&trial));
            assert(!trial.ok && !memcmp(current,original,sizeof(current)));
        }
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
        {
            const uint32_t ptrs[3]={oldm.roots[2],oldm.roots[0],oldm.roots[1]};
            uint32_t bad[3];
            SpiderStateBatchEntry result[3],unchanged[3];
            SpiderStateBlock single;
            uint32_t off;
            assert(spider_state_blocks_at(&oldm,saved,8192,ptrs,3,0x40,result));
            for(i=0;i<3u;++i){
                assert(spider_state_block_at(&oldm,saved,8192,ptrs[i],0x40,&single,&off));
                assert(result[i].off==off && !memcmp(&result[i].block,&single,sizeof(single)));
            }
            memcpy(unchanged,result,sizeof(result));memcpy(bad,ptrs,sizeof(bad));
            bad[2]=bad[0];assert(!spider_state_blocks_at(&oldm,saved,8192,bad,3,0x40,result));
            assert(!memcmp(result,unchanged,sizeof(result)));
            memcpy(bad,ptrs,sizeof(bad));bad[1]++;
            assert(!spider_state_blocks_at(&oldm,saved,8192,bad,3,0x40,result));
            assert(!spider_state_blocks_at(&oldm,saved,8192,ptrs,3,4096,result));
            assert(!spider_state_blocks_at(&oldm,saved,8192,ptrs,0,0x40,result));
            assert(!spider_state_blocks_at(&oldm,saved,8192,ptrs,65,0x40,result));
            assert(!memcmp(result,unchanged,sizeof(result)));
            memcpy(now,saved,sizeof(now));now[v-1]=0;
            assert(!spider_state_blocks_at(&oldm,now,8192,ptrs,3,0x40,result));
            memcpy(now,saved,sizeof(now));put(now,6400,1);
            assert(!spider_state_blocks_at(&oldm,now,8192,ptrs,3,0x40,result));
            assert(!memcmp(result,unchanged,sizeof(result)));
        }
        newm=oldm;memcpy(now,saved,sizeof(now));
        put(now,p+8,888);put(now,cam+8,999);put(now,v+8,1000);
        put(now,p+0x7c,198);put(now,cam+0x7c,198);put(now,v+0x7c,198);
        put(now,v+0x334,0xdeadbeef);
        memcpy(original,now,sizeof(now));
        {
            SpiderBodyListsReport report;
            SpiderStateMeta a=oldm,b=newm;
            spider_body_lists_report(&a,saved,&b,now,8192,&report);
            assert(report.compared && report.saved_ok==3 && report.current_ok==3);
            assert(report.lists[0].retained==1 && report.lists[1].retained==1);
            assert(report.topology_ok==3 && !report.topology_blocked &&
                !report.topology_moves[0] && !report.topology_moves[1]);
            put(now,5160,20); /* same offset, new allocation identity */
            spider_body_lists_report(&a,saved,&b,now,8192,&report);
            assert(report.compared && report.lists[1].retained==0);
            assert(report.lists[1].removed==1 && report.lists[1].added==1);
            assert(report.topology_ok==1 && report.topology_blocked==2);
            memcpy(now,original,sizeof(now));
            b.roots[2]=b.roots[1];
            spider_body_lists_report(&a,saved,&b,now,8192,&report);
            assert(report.current_alias && !report.compared);
            b=newm;
            put(now,v+0x20,b.roots[2]);
            spider_body_lists_report(&a,saved,&b,now,8192,&report);
            assert(report.current_ok==1 && !report.compared);
            memcpy(now,original,sizeof(now));
            put(now,v+0x34,b.roots[1]);
            spider_body_lists_report(&a,saved,&b,now,8192,&report);
            assert(report.current_ok==1 && !report.compared);
            memcpy(now,original,sizeof(now));
            /* Reorder two members of a synthetic single list. */
            a.roots[1]=b.roots[1]=0;
            a.roots[2]=oldm.roots[1];b.roots[2]=newm.roots[2];
            put(saved,cam+0x20,oldm.roots[2]);put(saved,v+0x34,oldm.roots[1]);
            put(now,v+0x20,newm.roots[1]);put(now,cam+0x34,newm.roots[2]);
            spider_body_lists_report(&a,saved,&b,now,8192,&report);
            assert(report.compared && report.lists[1].retained==2 && report.lists[1].reordered);
            assert(report.topology_ok==3 && !report.topology_blocked && report.topology_moves[1]==1);
            b.roots[2]=newm.roots[1];
            put(now,v+0x20,0);put(now,cam+0x34,0);
            spider_body_lists_report(&a,saved,&b,now,8192,&report);
            assert(report.compared && report.lists[1].retained==1 &&
                report.lists[1].removed==1 && !report.lists[1].reordered);
            assert(report.topology_ok==1 && report.topology_blocked==2);
            put(saved,cam+0x20,0);put(saved,v+0x34,0);
            memcpy(now,original,sizeof(now));
        }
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
        {
            SpiderActorPreflight r;
            SpiderStateMeta missing=newm;
            SpiderStateActor x={0},y={0};
            memcpy(now,original,sizeof(now));
            spider_actor_preflight_report(&oldm,saved,100,&newm,now,200,8192,&r);
            assert(r.found_saved==7 && r.found_current==7 && !r.identity_changed);
            assert(r.camera_relation_saved==SPIDER_CAMERA_PLAYER &&
                r.camera_relation_current==SPIDER_CAMERA_PLAYER && !r.camera_mode_changed);
            put(now,5160,20);
            put(now,cam+0xfc,newm.roots[2]);put(now,cam+0x2a0,2);
            spider_actor_preflight_report(&oldm,saved,100,&newm,now,200,8192,&r);
            assert(r.identity_changed==4 && r.allocation_id_changed==4);
            assert(!r.payload_moved && !r.header_moved && !r.allocation_size_changed);
            assert(r.camera_relation_current==SPIDER_CAMERA_VENOM && r.camera_mode_changed);
            assert(r.camera_mode_saved==1 && r.camera_mode_current==2);
            put(now,cam+0xfc,0);
            spider_actor_preflight_report(&oldm,saved,100,&newm,now,200,8192,&r);
            assert(r.camera_relation_current==SPIDER_CAMERA_NULL);
            put(now,cam+0xfc,0xdeadbeef);
            spider_actor_preflight_report(&oldm,saved,100,&newm,now,200,8192,&r);
            assert(r.camera_relation_current==SPIDER_CAMERA_OTHER);
            put(now,cam+0xfc,newm.roots[1]);
            spider_actor_preflight_report(&oldm,saved,100,&newm,now,200,8192,&r);
            assert(r.camera_relation_current==SPIDER_CAMERA_SELF);
            missing.roots[1]=0;
            spider_actor_preflight_report(&oldm,saved,100,&missing,now,200,8192,&r);
            assert(r.found_current==5 && r.camera_relation_current==SPIDER_CAMERA_ABSENT);
            assert(!r.camera_mode_changed);
            assert(!spider_actor_identity_delta(&x,&y));
            y.off=32;assert(spider_actor_identity_delta(&x,&y)==SPIDER_ID_PAYLOAD);
            y=x;y.block.off=32;assert(spider_actor_identity_delta(&x,&y)==SPIDER_ID_HEADER);
            y=x;y.block.id=1;assert(spider_actor_identity_delta(&x,&y)==SPIDER_ID_GENERATION);
            y=x;y.block.size=32;assert(spider_actor_identity_delta(&x,&y)==SPIDER_ID_SIZE);
            y.off=32;y.block.off=32;y.block.id=1;
            assert(spider_actor_identity_delta(&x,&y)==15u);
        }
        assert(spider_state_rebase_stamp(1u,0xffffffffu,100u,&rebased) && rebased==98u);
        assert(!spider_state_rebase_stamp(100u,101u,200u,&rebased));
        assert(!spider_state_rebase_stamp(100u,90u,200u,&rebased));
    }
    {
        SpiderStateMeta m={0};
        SpiderStateActorPlan plan={0};
        SpiderStateVenomCommands chain;
        uint8_t old[16384]={0},now[16384],original[16384];
        unsigned commands=0,timers=0,changed=0;
        const unsigned v=128u,trg=1344u,cmd=14944u;
        /* Native aligned allocations: Venom, actual-size TRG,
         * and one 5-DWORD command. Free remainder. */
        m.bounds[0]=0x10000;m.bounds[1]=0x10040;
        m.bounds[2]=0x10040;m.bounds[3]=0x14000;
        m.free_head[0]=0x10000;m.free_head[1]=0x10000+15008u;
        m.used[1]=15008u-64u;
        m.roots[2]=0x10000+v;m.trg[0]=0x10000+trg;
        m.trg[1]=m.trg[0]+12;m.trg[2]=344;
        put(old,0,32u<<4);
        put(old,64,(1184u<<4)|1u);put(old,72,17u);
        put(old,1280,(13568u<<4)|1u);put(old,1288,18u);
        put(old,14880,(96u<<4)|1u);put(old,14888,19u);
        put(old,15008,(16384u-15008u-32u)<<4);
        old[v-1]=old[trg-1]=old[cmd-1]=32;
        put(old,v,0x53c6b8);put(old,v+0x38,313);
        put(old,trg,0x4752545f);put(old,v+0x358,m.trg[0]+1024u);
        old[v+0x354]=1;put(old,v+0x350,18);
        put(old,v+0x35c,0x10000+cmd);
        put(old,cmd,8);put(old,cmd+4,5);put(old,cmd+8,68);put(old,cmd+12,100);
        memcpy(now,old,sizeof(now));put(now,v+0x350,23);put(now,cmd+12,75);
        memcpy(original,now,sizeof(now));
        assert(spider_state_venom_commands(&m,old,16384,m.bounds[0]+cmd,&chain));
        assert(chain.count==1 && chain.opcode[0]==8);
        assert(spider_state_extend_venom_plan(&m,old,&m,now,16384,&plan,&commands,&timers)==SPIDER_VENOM_OK);
        assert(plan.count==2 && commands==1 && timers==1);
        assert(spider_state_apply_edits(now,16384,plan.edits,plan.count,&changed));
        assert(changed==2 && !memcmp(now,old,sizeof(now)));
        memcpy(now,original,sizeof(now));plan.count=0;put(now,v+0x358,m.trg[0]+1026u);
        assert(spider_state_extend_venom_plan(&m,old,&m,now,16384,&plan,&commands,&timers)==SPIDER_VENOM_PHASE);
        memcpy(now,original,sizeof(now));now[trg+800]^=1;
        assert(spider_state_extend_venom_plan(&m,old,&m,now,16384,&plan,&commands,&timers)==SPIDER_VENOM_RESOURCE);
        memcpy(now,original,sizeof(now));put(now,cmd+16,m.bounds[0]+cmd);
        assert(spider_state_extend_venom_plan(&m,old,&m,now,16384,&plan,&commands,&timers)==SPIDER_VENOM_CHAIN);
        memcpy(now,original,sizeof(now));put(now,cmd+4,0xffffffffu);
        assert(spider_state_extend_venom_plan(&m,old,&m,now,16384,&plan,&commands,&timers)==SPIDER_VENOM_CHAIN);
        memcpy(now,original,sizeof(now));put(now,14888,20u);
        assert(spider_state_extend_venom_plan(&m,old,&m,now,16384,&plan,&commands,&timers)==SPIDER_VENOM_TOPOLOGY);
        memcpy(now,original,sizeof(now));put(now,cmd+8,69);
        assert(spider_state_extend_venom_plan(&m,old,&m,now,16384,&plan,&commands,&timers)==SPIDER_VENOM_PAYLOAD);
        memcpy(now,original,sizeof(now));put(now,cmd+12,0xffffffffu);
        assert(spider_state_extend_venom_plan(&m,old,&m,now,16384,&plan,&commands,&timers)==SPIDER_VENOM_PAYLOAD);
        memcpy(now,original,sizeof(now));plan.count=31;
        assert(spider_state_extend_venom_plan(&m,old,&m,now,16384,&plan,&commands,&timers)==SPIDER_VENOM_CAPACITY);
        assert(plan.count==31 && timers==0 && !memcmp(now,original,sizeof(now)));
        {
            SpiderStateVenomLogical q;
            SpiderStateVenomPreview preview;
            SpiderStateVenomLogicalReport report;
            const unsigned cmd2=15072u;
            SpiderStateMeta m2=m;
            /* Two typed commands, allocated at different positions.
             * The new block splits the former free tail. */
            m2.free_head[1]=0x10000+15136u;
            m2.used[1]+=128u;
            put(old,15008,(96u<<4)|1u);put(old,15016,21);
            put(old,15136,(16384u-15136u-32u)<<4);
            old[cmd2-1]=32;
            put(old,cmd+16,m2.bounds[0]+cmd2);
            put(old,cmd2,6);put(old,cmd2+4,5);put(old,cmd2+8,12);put(old,cmd2+12,30);
            assert(spider_state_venom_encode(&m2,old,16384,&q,&report)==SPIDER_LOGICAL_OK);
            assert(q.count==2 && report.opcode_mask==((1u<<6)|(1u<<8)));
            assert(q.commands[0].argument==68 && q.commands[1].argument==12);
            assert(spider_state_venom_build_preview(&q,344,&preview));
            assert(preview.words[0][4]==2 && preview.words[1][4]==0);
            assert(spider_state_venom_check_preview(&q,&preview));
            preview.words[0][4]=m2.bounds[0]+cmd2;
            assert(!spider_state_venom_check_preview(&q,&preview));
            /* Recreate the saved logical queue after the current one
             * has become empty. No native allocator operation. */
            memcpy(now,old,sizeof(now));put(now,v+0x35c,0);
            assert(spider_state_venom_preview(&m2,now,16384,&report)==SPIDER_LOGICAL_OK);
            assert(report.count==0 && report.rebuilt==1);
            assert(spider_state_venom_build_preview(&q,344,&preview));
            assert(spider_state_venom_check_preview(&q,&preview));
            assert(preview.count==2);
            /* The additional timed-animation field is restored only
             * in a phase-matched private arena trial. */
            memcpy(now,old,sizeof(now));put(now,cmd2+12,20);plan.count=0;
            assert(spider_state_extend_venom_plan(&m2,old,&m2,now,16384,&plan,&commands,&timers)==SPIDER_VENOM_OK);
            assert(plan.count==3 && timers==2);
            assert(spider_state_apply_edits(now,16384,plan.edits,plan.count,&changed));
            assert(changed==1 && !memcmp(now,old,sizeof(now)));
            /* Actual mixed 6/14 queue shape; opcode14 has only a link. */
            memcpy(now,old,sizeof(now));
            put(now,cmd,6);put(now,cmd+8,12);put(now,cmd+12,30);
            put(now,cmd2,14);put(now,cmd2+4,3);put(now,cmd2+8,0);
            put(now,v+0x218,0x100);
            assert(spider_state_venom_encode(&m2,now,16384,&q,&report)==SPIDER_LOGICAL_OK);
            assert(q.count==2 && report.first_opcode==6 && report.last_opcode==14);
            assert(report.wait_count==1 && q.wait_flag==1);
            {
                SpiderVenomFadeReport fr;
                put(now,v+0x45c,50);put(now,v+0x454,4);
                put(now,v+0x3ac,2);put(now,v+0x80,1);
                assert(spider_fade_preview(&m2,now,16384,&fr)==SPIDER_FADE_OK);
                assert(fr.waits==1 && fr.waiting==1 && fr.next_waiting==1);
                assert(fr.next_brightness==0 && fr.next_shade==0);
                assert(fr.steps==2 && fr.ticks==2);
                put(now,v+0x218,0x180);
                assert(spider_fade_preview(&m2,now,16384,&fr)==SPIDER_FADE_SHAPE);
                put(now,v+0x218,0x100);
            }
            assert(spider_state_venom_build_preview(&q,344,&preview));
            assert(preview.words[0][4]==2 && preview.words[1][1]==3 && preview.words[1][2]==0);
            assert(spider_state_venom_check_preview(&q,&preview));
            preview.words[1][2]=0x1234;assert(!spider_state_venom_check_preview(&q,&preview));
            q.commands[1].argument=1;assert(!spider_state_venom_build_preview(&q,344,&preview));
            /* Unknown semantics are refused, never partially encoded. */
            memcpy(now,old,sizeof(now));put(now,cmd2,12);
            assert(spider_state_venom_encode(&m2,now,16384,&q,&report)==SPIDER_LOGICAL_UNSUPPORTED);
            assert(q.count==0 && report.count==2 && report.opcode_mask==((1u<<8)|(1u<<12)));
            memcpy(now,old,sizeof(now));put(now,cmd2+8,0x10000);
            assert(spider_state_venom_encode(&m2,now,16384,&q,&report)==SPIDER_LOGICAL_ARGUMENT);
            assert(q.count==0);
            memcpy(now,old,sizeof(now));put(now,cmd2+4,6);
            assert(spider_state_venom_encode(&m2,now,16384,&q,&report)==SPIDER_LOGICAL_CHAIN);
            q.count=SPIDER_STATE_VENOM_COMMAND_MAX+1;
            assert(!spider_state_venom_build_preview(&q,344,&preview));
            assert(preview.count==0);
        }
    }
    {
        SpiderStateMeta m={0};
        SpiderVenomPathState s;
        SpiderVenomPathPreview p;
        SpiderVenomPathReport report;
        uint8_t old[16384]={0},now[16384];
        const unsigned v=128u,trg=1344u,cmd=14944u,path=15072u;
        unsigned i;
        m.bounds[0]=0x10000;m.bounds[1]=0x10040;
        m.bounds[2]=0x10040;m.bounds[3]=0x14000;
        m.free_head[0]=0x10000;m.free_head[1]=0x10000+15840u;
        m.used[1]=15840u-64u;m.roots[2]=0x10000+v;
        m.trg[0]=0x10000+trg;m.trg[1]=m.trg[0]+12;m.trg[2]=344;
        put(old,0,32u<<4);
        put(old,64,(1184u<<4)|1u);put(old,72,17u);
        put(old,1280,(13568u<<4)|1u);put(old,1288,18u);
        put(old,14880,(96u<<4)|1u);put(old,14888,19u);
        put(old,15008,(800u<<4)|1u);put(old,15016,20u);
        put(old,15840,(16384u-15840u-32u)<<4);
        old[v-1]=old[trg-1]=old[cmd-1]=old[path-1]=32;
        put(old,v,0x53c6b8);put(old,v+0x38,313);
        put(old,trg,0x4752545f);put(old,v+0x358,m.trg[0]+1024u);
        put(old,v+0x128,(7u<<16)|5u);
        put(old,v+0x350,18);put(old,v+0x35c,m.bounds[0]+cmd);
        put(old,v+0x38c,64);put(old,v+0x390,m.bounds[0]+path);
        put(old,v+0x394,12);
        put(old,cmd,11);put(old,cmd+4,6);put(old,cmd+8,0xfff00000u);put(old,cmd+12,0x01000000u);
        for(i=0;i<64u*3u;++i)put(old,path+4u*i,100u+i);
        assert(spider_venom_path_encode(&m,old,16384,&s,&report)==SPIDER_PATH_OK);
        assert(s.count==64 && s.index==12 && s.xyz[63][2]==291 && s.script_offset==1024);
        {
            SpiderStateAnimationReport ar;
            memcpy(now,old,sizeof(now));
            put(now,v+0x140,0x100); /* mode 0, forward, not completed */
            put(now,v+0x144,(0x8000u<<16)|9u);
            put(now,v+0x148,10);put(now,v+0x14c,0x10000);
            put(now,v+0x80,1);
            assert(spider_animation_venom_preview(&m,now,16384,&ar)==SPIDER_ANIM_OK);
            assert(ar.saved.animation==7 && ar.saved.frame==5 && ar.saved.fraction==0x8000);
            assert(ar.next.frame==6 && ar.next.fraction==0);
            put(now,v+0x148,0);
            assert(spider_animation_venom_preview(&m,now,16384,&ar)==SPIDER_ANIM_SHAPE);
        }
        assert(spider_venom_path_build(&s,344,&p) && spider_venom_path_check(&s,&p));
        assert(p.length==6 && p.words[4]==0 && p.words[5]==0);
        p.xyz[63][2]^=1;assert(!spider_venom_path_check(&s,&p));
        memcpy(now,old,sizeof(now));put(now,v+0x394,64);
        assert(spider_venom_path_preview(&m,now,16384,&report)==SPIDER_PATH_ARGUMENT);
        memcpy(now,old,sizeof(now));put(now,v+0x390,m.bounds[0]+cmd);
        assert(spider_venom_path_preview(&m,now,16384,&report)==SPIDER_PATH_BUFFER);
        memcpy(now,old,sizeof(now));put(now,v+0x358,m.trg[0]-2u);
        assert(spider_venom_path_preview(&m,now,16384,&report)==SPIDER_PATH_PHASE);
        memcpy(now,old,sizeof(now));put(now,cmd+16,1);put(now,v+0x390,0);
        assert(spider_venom_path_encode(&m,now,16384,&s,&report)==SPIDER_PATH_OK);
        assert(s.finished==1 && s.count==0 && s.index==0);
        assert(spider_venom_path_build(&s,344,&p) && p.words[4]==1);
        memcpy(now,old,sizeof(now));put(now,cmd,12);put(now,cmd+4,5);
        put(now,cmd+8,68);put(now,cmd+12,69);put(now,v+0x38c,48);
        assert(spider_venom_path_preview(&m,now,16384,&report)==SPIDER_PATH_OK && report.rebuilt==1);
        put(now,v+0x394,0);
        assert(spider_venom_path_preview(&m,now,16384,&report)==SPIDER_PATH_DEPENDENCY);
        put(now,v+0x394,12);put(now,v+0x398,0x12345678);
        assert(spider_venom_path_preview(&m,now,16384,&report)==SPIDER_PATH_DEPENDENCY);
        put(now,v+0x398,0);put(now,cmd+12,344);
        assert(spider_venom_path_preview(&m,now,16384,&report)==SPIDER_PATH_ARGUMENT);
    }
    {
        SpiderStateMeta m={0};
        SpiderVenomHelperState s;
        SpiderVenomHelperReport r;
        uint8_t old[32768]={0},now[32768];
        /* Ten native aligned allocations; one point/effect is enough
         * to exercise the exact owned graph and alias checks. */
        const unsigned sizes[]={0x468,13434,20,0x190,0x78,16,28,0x58,32,0x68};
        unsigned ptr[10],p=64u,i,payload;
        m.bounds[0]=0x10000;m.bounds[1]=0x10040;
        m.bounds[2]=0x10040;m.bounds[3]=0x18000;
        m.free_head[0]=0x10000;put(old,0,32u<<4);
        for(i=0;i<10u;++i){
            payload=(sizes[i]+32u+31u)&~31u;
            put(old,p,(payload<<4)|1u);put(old,p+8,i+1u);
            ptr[i]=p+64u;old[ptr[i]-1]=32;
            p+=32u+payload;
        }
        m.free_head[1]=m.bounds[0]+p;m.used[1]=p-64u;
        put(old,p,(32768u-p-32u)<<4);
        m.roots[2]=m.bounds[0]+ptr[0];
        m.trg[0]=m.bounds[0]+ptr[1];m.trg[2]=344;
        put(old,ptr[0],0x53c6b8);put(old,ptr[0]+0x38,313);
        put(old,ptr[1],0x4752545f);
        put(old,ptr[0]+0x35c,m.bounds[0]+ptr[2]);
        put(old,ptr[2],12);put(old,ptr[2]+4,5);put(old,ptr[2]+8,68);put(old,ptr[2]+12,69);
        put(old,ptr[0]+0x398,m.bounds[0]+ptr[3]);
        put(old,ptr[3],0x53c784);put(old,ptr[3]+0x7c,98);
        put(old,ptr[3]+0x180,0x900);put(old,ptr[3]+0x184,16);
        put(old,ptr[3]+0x17c,m.bounds[0]+ptr[4]);
        put(old,ptr[4],0x53c758);put(old,ptr[4]+0x3c,1);
        put(old,ptr[4]+0x40,m.bounds[0]+ptr[5]);
        put(old,ptr[4]+0x64,m.bounds[0]+ptr[6]);
        put(old,ptr[4]+0x68,m.bounds[0]+ptr[7]);
        put(old,ptr[5],123);
        put(old,ptr[7],0x53b420);put(old,ptr[7]+0x3c,2);
        put(old,ptr[7]+0x40,m.bounds[0]+ptr[8]);
        put(old,ptr[8]+16,456);
        put(old,ptr[6]+20,m.bounds[0]+ptr[9]);put(old,ptr[9],0x53b39c);
        put(old,ptr[6],5678);put(old,ptr[6]+12,0x34568c04u);
        old[ptr[6]+16]=0xf7;old[ptr[6]+17]=128;
        put(old,ptr[9]+0x10,8765);put(old,ptr[9]+0x40,0x2e808080u);
        put(old,ptr[9]+0x54,0x00b00080u);
        m.web_texture_slot4=0xabcdef00u;
        put(old,ptr[9]+0x48,m.web_texture_slot4);
        put(old,ptr[9]+0x4c,m.web_texture_slot4);
        old[ptr[9]+0x3a]=1;old[ptr[4]+0x6d]=1;
        assert(spider_venom_helper_encode(&m,old,32768,100,&s,&r)==SPIDER_HELPER_OK);
        assert(s.segments[0].base[0]==5678 && s.segments[0].rate==0x8c);
        assert(s.segments[0].phase==0x3456 && s.segments[0].offset==0xf7);
        assert(s.segments[0].effect_position[0]==8765 && s.segments[0].effect_size[1]==0xb0);
        {
            SpiderSegmentPreview sr;
            assert(spider_segments_preview(&m,old,32768,100,200,&sr));
            assert(sr.count==1 && sr.rebased==1 && sr.wave_enabled==1 && sr.missing_textures==0);
            assert(sr.first_angle==spider_segment_angle(0x8c,0x3456,100));
            assert(sr.shared_slot4==1);
            memcpy(now,old,sizeof(now));put(now,ptr[9]+0x4c,0xabcdef08u);
            assert(spider_segments_preview(&m,now,32768,100,200,&sr) && !sr.shared_slot4);
            memcpy(now,old,sizeof(now));now[ptr[9]+0x44]=1;
            assert(spider_segments_preview(&m,now,32768,100,200,&sr) && !sr.shared_slot4);
        }
        assert(s.age==2 && s.phase==0x900 && s.count==1 && r.blocks==10);
        {
            SpiderStateMeta g=m;
            SpiderGraphicsReport report;
            g.graphics_roots[0]=g.bounds[0]+ptr[9];
            g.graphics_roots[1]=g.bounds[0]+ptr[7];g.graphics_count=2;
            memcpy(now,old,sizeof(now));
            spider_graphics_report(&g,now,32768,&r,1,&report);
            assert(report.valid_mask==3 && report.count_ok && report.helper_known);
            assert(report.effects_expected==1 && report.effects_found==1 && report.strip_found);
            g.graphics_count=1;spider_graphics_report(&g,now,32768,&r,1,&report);
            assert(!report.count_ok && !report.effects_found);
            g.graphics_count=2;g.graphics_roots[1]=g.graphics_roots[0];
            spider_graphics_report(&g,now,32768,&r,1,&report);
            assert(report.alias && !report.count_ok);
            g.graphics_roots[1]=g.bounds[0]+ptr[7];
            put(now,ptr[9]+8,g.graphics_roots[0]);
            spider_graphics_report(&g,now,32768,&r,1,&report);
            assert(report.valid_mask==2 && !report.count_ok);
            memcpy(now,old,sizeof(now));put(now,ptr[9]+4,g.graphics_roots[1]);
            spider_graphics_report(&g,now,32768,&r,1,&report);
            assert(report.valid_mask==2 && !report.count_ok);
            memcpy(now,old,sizeof(now));g.graphics_roots[0]=0;
            spider_graphics_report(&g,now,32768,&r,1,&report);
            assert(report.count_ok && !report.effects_found && report.strip_found);
        }
        {
            SpiderVenomHelperReport a=r,b;
            SpiderHelperIdentityReport ir;
            SpiderStateMeta other=m;
            SpiderVenomHelperState tmp;
            memcpy(now,old,sizeof(now));
            assert(spider_venom_helper_encode(&m,now,32768,100,&tmp,&b)==SPIDER_HELPER_OK);
            spider_helper_identity_compare(&m,&a,&m,&b,&ir);
            assert(ir.compared && ir.dependency_same==7 && ir.core_same==63 &&
                ir.effects_retained==1 && !ir.effects_reused && !ir.cross_role);
            put(now,ptr[9]-56,99);
            assert(spider_venom_helper_encode(&m,now,32768,100,&tmp,&b)==SPIDER_HELPER_OK);
            spider_helper_identity_compare(&m,&a,&m,&b,&ir);
            assert(ir.compared && ir.effects_reused==1 && !ir.effects_retained &&
                ir.effects_removed==1 && ir.effects_added==1);
            put(now,ptr[3]-56,98);
            assert(spider_venom_helper_encode(&m,now,32768,100,&tmp,&b)==SPIDER_HELPER_OK);
            spider_helper_identity_compare(&m,&a,&m,&b,&ir);
            assert(ir.core_same==62 && ir.core_reused==1);
            other.bounds[0]++;
            spider_helper_identity_compare(&m,&a,&other,&b,&ir);
            assert(!ir.compared);
            b=a;b.graph.blocks[9]=b.graph.blocks[3];
            spider_helper_identity_compare(&m,&a,&m,&b,&ir);
            assert(!ir.compared);
            /* Synthetic valid inventories with changed record index. */
            a.points=b.points=2;a.blocks=b.blocks=11;
            a.graph.count=11;
            a.graph.blocks[10]=a.graph.blocks[9];
            a.graph.blocks[10].off+=4096;a.graph.blocks[10].id+=100;
            b=a;b.graph.blocks[9]=a.graph.blocks[10];b.graph.blocks[10]=a.graph.blocks[9];
            spider_helper_identity_compare(&m,&a,&m,&b,&ir);
            assert(ir.compared && ir.effects_retained==2 && ir.effects_reordered==2);
            b=a;b.graph.blocks[3]=a.graph.blocks[9];b.graph.blocks[9]=a.graph.blocks[3];
            spider_helper_identity_compare(&m,&a,&m,&b,&ir);
            assert(ir.compared && ir.cross_role==2 && ir.effects_retained==1);
        }
        assert(s.points[0][0]==123 && s.strip[1][0]==456);
        assert(spider_venom_helper_preview(&m,old,32768,100,200,&r,0)==SPIDER_HELPER_OK && r.stamp_preview);
        {
            SpiderVenomHelperState validated,unchanged;
            SpiderGeometryReport a,b;
            SpiderSegmentPreview x,y;
            SpiderVenomSegment segments[SPIDER_VENOM_WEB_MAX];
            assert(spider_venom_helper_preview(&m,old,32768,100,200,&r,&validated)==SPIDER_HELPER_OK);
            assert(!memcmp(&validated,&s,sizeof(s)));
            assert(spider_geometry_roundtrip(&validated,200,&a));
            assert(spider_geometry_preview(&m,old,32768,100,200,&b));
            assert(!memcmp(&a,&b,sizeof(a)));
            assert(spider_segments_build(&validated,100,200,segments,&x));
            assert(spider_segments_preview(&m,old,32768,100,200,&y));
            assert(!memcmp(&x,&y,sizeof(x)));
            memcpy(&unchanged,&validated,sizeof(unchanged));
            memcpy(now,old,sizeof(now));put(now,ptr[9],0);
            assert(spider_venom_helper_preview(&m,now,32768,100,200,&r,&validated)==SPIDER_HELPER_GRAPH);
            assert(!memcmp(&validated,&unchanged,sizeof(validated)));
        }
        {
            SpiderGeometryReport gr;
            SpiderActorPreflight ar;
            assert(spider_geometry_preview(&m,old,32768,100,200,&gr));
            assert(gr.bytes==108 && gr.points==1 && gr.strip_points==2 && gr.effect_slots==1 && gr.rebased_age==2);
            memcpy(now,old,sizeof(now));
            spider_actor_preflight_report(&m,old,100,&m,now,100,32768,&ar);
            assert(ar.found_saved==4 && ar.found_current==4 && !ar.identity_changed);
            put(now,ptr[0]-56,99); /* allocation ID (header+8) */
            spider_actor_preflight_report(&m,old,100,&m,now,100,32768,&ar);
            assert(ar.identity_changed==4);
        }
        memcpy(now,old,sizeof(now));put(now,ptr[3]+0x7c,80);
        assert(spider_venom_helper_preview(&m,now,32768,100,200,&r,0)==SPIDER_HELPER_CLOCK);
        memcpy(now,old,sizeof(now));put(now,ptr[4]+0x3c,41);
        assert(spider_venom_helper_preview(&m,now,32768,100,200,&r,0)==SPIDER_HELPER_GRAPH);
        memcpy(now,old,sizeof(now));put(now,ptr[6]+20,m.bounds[0]+ptr[3]);
        assert(spider_venom_helper_preview(&m,now,32768,100,200,&r,0)==SPIDER_HELPER_GRAPH);
        memcpy(now,old,sizeof(now));put(now,ptr[9],0);
        assert(spider_venom_helper_preview(&m,now,32768,100,200,&r,0)==SPIDER_HELPER_GRAPH);
        memcpy(now,old,sizeof(now));put(now,ptr[7]+0x3c,3);
        assert(spider_venom_helper_preview(&m,now,32768,100,200,&r,0)==SPIDER_HELPER_GRAPH);
        memcpy(now,old,sizeof(now));put(now,ptr[0]+0x394,1);
        assert(spider_venom_helper_preview(&m,now,32768,100,200,&r,0)==SPIDER_HELPER_PHASE);
    }
    {
        SpiderStateAnimation a={0},b={0},unchanged;
        a.animation=7;a.resource=1;a.length=10;a.end=9;
        a.frame=3;a.fraction=0x8000;a.direction=1;a.speed=0x10000;a.delta=1;
        assert(spider_animation_step(&a,&b));
        assert(b.frame==4 && b.fraction==0 && !b.finished);
        a.delta=0;assert(spider_animation_step(&a,&b));
        assert(b.delta==2 && b.frame==4 && b.fraction==0x8000);
        a.frame=8;a.fraction=0xc000;a.delta=2;
        assert(spider_animation_step(&a,&b));
        assert(b.frame==9 && b.fraction==0xc000 && b.finished==1);
        a.mode=1;a.frame=9;a.finished=0;a.fraction=0xc000;
        assert(spider_animation_step(&a,&b));
        assert(b.frame==0 && b.fraction==0xc000 && !b.finished);
        a.direction=255;a.frame=0;a.fraction=0x4000;
        assert(spider_animation_step(&a,&b));
        assert(b.frame==9 && b.fraction==0x4000);
        a.mode=0;a.end=0;assert(spider_animation_step(&a,&b));
        assert(b.frame==0 && b.fraction==0x4000 && b.finished);
        a.direction=0;a.frame=3;assert(spider_animation_step(&a,&b));
        assert(b.frame==3 && b.fraction==0x4000);
        a.mode=1;a.direction=1;a.length=2;a.frame=1;a.delta=6;a.speed=0x100000;
        unchanged=b;assert(!spider_animation_step(&a,&b));assert(!memcmp(&b,&unchanged,sizeof(b)));
        a.length=0;assert(!spider_animation_step(&a,&b));
        a.length=10;a.delta=7;assert(!spider_animation_step(&a,&b));
        a.delta=2;a.speed=0xffffffffu;assert(!spider_animation_step(&a,&b));
    }
    {
        SpiderStateMeta m={0};
        SpiderVenomPhaseReport r;
        SpiderVenomResourceView av,bv;
        uint8_t old[16384]={0},now[16384],original[16384];
        const unsigned v=128u,trg=1344u,cmd=14944u,path=15072u;
        unsigned i;
        m.bounds[0]=0x10000;m.bounds[1]=0x10040;
        m.bounds[2]=0x10040;m.bounds[3]=0x14000;
        m.free_head[0]=0x10000;m.free_head[1]=0x10000+15840u;
        m.used[1]=15840u-64u;m.roots[2]=0x10000+v;
        m.trg[0]=0x10000+trg;m.trg[1]=m.trg[0]+12;m.trg[2]=344;
        put(old,0,32u<<4);
        put(old,64,(1184u<<4)|1u);put(old,72,17u);
        put(old,1280,(13568u<<4)|1u);put(old,1288,18u);
        put(old,14880,(96u<<4)|1u);put(old,14888,19u);
        put(old,15008,(800u<<4)|1u);put(old,15016,20u);
        put(old,15840,(16384u-15840u-32u)<<4);
        old[v-1]=old[trg-1]=old[cmd-1]=old[path-1]=32;
        put(old,v,0x53c6b8);put(old,v+0x38,313);
        put(old,trg,0x4752545f);put(old,trg+4,0x10002);put(old,trg+8,344);
        /* Synthetic relocated node table with an end marker. */
        for(i=0;i<344u;++i)put(old,trg+12u+4u*i,m.trg[0]+1388u+4u*i);
        old[trg+1388u+4u*343u]=255;
        put(old,v+0x358,m.trg[0]+3000u);
        put(old,v+0x128,(7u<<16)|5u);
        put(old,v+0x140,0x100);put(old,v+0x144,9);
        put(old,v+0x148,10);put(old,v+0x14c,0x10000);put(old,v+0x80,2);
        put(old,v+0x350,18);put(old,v+0x35c,m.bounds[0]+cmd);
        put(old,v+0x38c,64);put(old,v+0x390,m.bounds[0]+path);
        put(old,v+0x394,12);
        put(old,cmd,11);put(old,cmd+4,6);put(old,cmd+8,0xfff00000u);put(old,cmd+12,0x01000000u);
        for(i=0;i<64u*3u;++i)put(old,path+4u*i,100u+i);
        memcpy(now,old,sizeof(now));
        put(now,v+0x358,m.trg[0]+3004u);put(now,v+0x350,25);
        put(now,v+0x128,(15u<<16)|2u);
        put(now,v+0x38c,48);put(now,v+0x394,24);
        put(now,cmd,12);put(now,cmd+4,5);put(now,cmd+8,68);put(now,cmd+12,69);
        memcpy(original,now,sizeof(now));
        assert(spider_venom_phase_trial(&m,old,&m,now,16384,&r)==SPIDER_PHASE_OK);
        assert(r.detached==1 && r.old_kind==SPIDER_PHASE_PATH && r.new_kind==SPIDER_PHASE_PATH);
        assert(r.differences==(1u|32u|128u));
        assert(r.old_mask==(1u<<11) && r.new_mask==(1u<<12));
        {
            SpiderVenomComposite plan;
            SpiderVenomCompositeReport cr;
            assert(spider_composite_trial(&m,old,100,&m,now,200,16384,&plan,&cr)==SPIDER_COMPOSITE_OK);
            assert(cr.saved_kind==SPIDER_PLAN_PATH && cr.current_kind==SPIDER_PLAN_PATH && cr.detached);
            assert(plan.path.words[0]==11 && plan.animation.animation==7 && cr.blockers==15u);
            /* Replace current path with the observed wait command.
             * The old V19 guard must still refuse it. */
            put(now,v+0x390,0);put(now,v+0x394,0);
            put(now,cmd,14);put(now,cmd+4,3);put(now,cmd+8,0);
            put(now,v+0x218,0x100);put(now,v+0x45c,29);
            put(now,v+0x454,255);put(now,v+0x3ac,58);
            assert(spider_composite_trial(&m,old,100,&m,now,200,16384,&plan,&cr)==SPIDER_COMPOSITE_OK);
            assert(cr.current_kind==SPIDER_PLAN_FADE && (cr.blockers&SPIDER_BLOCK_FADE_NATIVE));
            assert(spider_venom_phase_trial(&m,old,&m,now,16384,&r)==SPIDER_PHASE_DEPENDENCY);
            assert(spider_composite_trial(&m,now,200,&m,old,300,16384,&plan,&cr)==SPIDER_COMPOSITE_OK);
            assert(plan.kind==SPIDER_PLAN_FADE && plan.fade.hold==29 && plan.queue.words[0][0]==14);
            put(now,v+0x218,0x180);
            assert(spider_composite_trial(&m,now,200,&m,old,300,16384,&plan,&cr)==SPIDER_COMPOSITE_FADE);
            assert(plan.fade.hold==29 && !cr.detached);
            {
                SpiderVenomOp15Observation obs,unchanged;
                SpiderVenomComposite unchanged_plan;
                memcpy(now,original,sizeof(now));
                put(now,v+0x390,0);put(now,v+0x394,0);
                put(now,v+0x128,(8u<<16)|3u);
                put(now,cmd,15);put(now,cmd+4,3);put(now,cmd+8,0);
                assert(spider_venom_op15_observe(&m,now,16384,&obs));
                assert(obs.phase.count==1 && obs.phase.opcode_mask==(1u<<15));
                assert(obs.animation.animation==8 && obs.animation.frame==3);
                assert(!obs.phase.path && !obs.phase.helper);
                {
                    SpiderOp15Step step,previous;
                    SpiderVenomOp15Observation test=obs;
                    test.event_flags44=0x80;test.animation_done_raw=0;test.phase.enabled=0;
                    test.pulse=42;test.pulse_enabled=1;
                    assert(spider_op15_step(&test,&step) && !step.complete && !step.restart_animation);
                    assert(step.next_count==1 && step.next_flags44==0x80 && step.next_pulse==42);
                    test.animation_done_raw=1;
                    assert(spider_op15_step(&test,&step) && !step.complete && step.restart_animation);
                    test.event_flags44=0x81;
                    assert(spider_op15_step(&test,&step) && step.complete && !step.restart_animation);
                    assert(!step.next_count && step.next_enabled && step.next_flags44==0x80 && step.next_pulse==300);
                    test.pulse_enabled=0;
                    assert(spider_op15_step(&test,&step) && step.next_pulse==42);
                    previous=step;test.phase.count=2;
                    assert(!spider_op15_step(&test,&step) && !memcmp(&step,&previous,sizeof(step)));
                }
                memcpy(&unchanged,&obs,sizeof(obs));
                memcpy(&unchanged_plan,&plan,sizeof(plan));
                assert(spider_composite_trial(&m,old,100,&m,now,200,16384,&plan,&cr)==SPIDER_COMPOSITE_QUEUE);
                assert(!cr.detached && !memcmp(&plan,&unchanged_plan,sizeof(plan)));
                assert(spider_composite_trial(&m,now,200,&m,old,300,16384,&plan,&cr)==SPIDER_COMPOSITE_QUEUE);
                assert(!cr.detached && !memcmp(&plan,&unchanged_plan,sizeof(plan)));
                assert(spider_composite_trial(&m,now,200,&m,now,200,16384,&plan,&cr)==SPIDER_COMPOSITE_QUEUE);
                assert(!cr.detached && !memcmp(&plan,&unchanged_plan,sizeof(plan)));
                put(now,cmd+4,4);
                assert(!spider_venom_op15_observe(&m,now,16384,&obs));
                assert(!memcmp(&obs,&unchanged,sizeof(obs)));
                put(now,cmd+4,3);put(now,cmd+8,m.bounds[0]+cmd);
                assert(!spider_venom_op15_observe(&m,now,16384,&obs));
                assert(!memcmp(&obs,&unchanged,sizeof(obs)));
                assert(!spider_venom_op15_observe(&m,old,16384,&obs));
                assert(!memcmp(&obs,&unchanged,sizeof(obs)));
            }
            memcpy(now,original,sizeof(now));
        }
        assert(!memcmp(now,original,sizeof(now)));
        assert(spider_venom_resource_view(&m,old,16384,&av));
        /* Relocated resource table comparison normalizes pointers. */
        { SpiderStateMeta moved=m;
          memcpy(now,old,sizeof(now));for(i=0;i<4u;++i)moved.bounds[i]+=0x20000u;
          moved.trg[0]+=0x20000u;moved.trg[1]+=0x20000u;
          moved.free_head[0]+=0x20000u;moved.free_head[1]+=0x20000u;
          for(i=0;i<344u;++i)put(now,trg+12u+4u*i,moved.trg[0]+1388u+4u*i);
          assert(spider_venom_resource_view(&moved,now,16384,&bv));
          assert(spider_venom_resource_equal(old,&av,now,&bv));
        }
        memcpy(now,original,sizeof(now));now[trg+4000]^=1;
        assert(spider_venom_phase_trial(&m,old,&m,now,16384,&r)==SPIDER_PHASE_RESOURCE);
        memcpy(now,original,sizeof(now));put(now,trg+12,m.trg[0]+4u);
        assert(spider_venom_phase_trial(&m,old,&m,now,16384,&r)==SPIDER_PHASE_RESOURCE);
        memcpy(now,original,sizeof(now));put(now,v+0x358,m.trg[0]+2u);
        assert(spider_venom_phase_trial(&m,old,&m,now,16384,&r)==SPIDER_PHASE_CURSOR);
        memcpy(now,original,sizeof(now));put(now,v+0x398,0x1234);
        assert(spider_venom_phase_trial(&m,old,&m,now,16384,&r)==SPIDER_PHASE_DEPENDENCY);
        assert(!r.detached && r.old_status==SPIDER_PHASE_OK && r.new_status==SPIDER_PHASE_DEPENDENCY);
        memcpy(now,original,sizeof(now));put(now,v+0x148,0);
        assert(spider_venom_phase_trial(&m,old,&m,now,16384,&r)==SPIDER_PHASE_ANIMATION);
        /* Replace a later empty queue with saved active path subset. */
        memcpy(now,original,sizeof(now));put(now,v+0x35c,0);put(now,v+0x390,0);
        assert(spider_venom_phase_trial(&m,old,&m,now,16384,&r)==SPIDER_PHASE_OK);
        assert(r.old_kind==SPIDER_PHASE_PATH && r.new_kind==SPIDER_PHASE_TIMED && r.new_count==0 && r.detached);
    }
    {
        SpiderVenomHelperState a={0},b={0},unchanged;
        SpiderGeometryReport r;
        uint8_t wire[SPIDER_GEOMETRY_MAX_BYTES],bad[SPIDER_GEOMETRY_MAX_BYTES];
        uint32_t i,j,bytes;
        a.node[0]=68;a.node[1]=69;a.phase=2336;a.step=12;a.age=4;a.count=38;
        for(i=0;i<40u;++i)for(j=0;j<4u;++j)a.points[i][j]=i*4u+j;
        for(i=0;i<80u;++i)for(j=0;j<4u;++j)a.strip[i][j]=1000u+i*4u+j;
        bytes=spider_geometry_encode(&a,wire,sizeof(wire));
        assert(bytes==1884u);
        assert(spider_geometry_decode(wire,bytes,&b));
        assert(b.count==38 && b.points[37][3]==151 && b.strip[75][3]==1303);
        assert(b.points[38][0]==0 && b.strip[76][0]==0);
        assert(spider_geometry_roundtrip(&a,1u,&r) && r.rebased_age==4 && r.effect_slots==38);
        a.count=40;a.age=6;
        assert(spider_geometry_roundtrip(&a,200,&r) && r.bytes==1980u && r.strip_points==80);
        bytes=spider_geometry_encode(&a,wire,sizeof(wire));
        assert(spider_geometry_decode(wire,bytes,&b));
        assert(b.count==40 && b.points[39][3]==159 && b.strip[79][3]==1319);
        unchanged=b;
        assert(!spider_geometry_decode(wire,bytes-4,&b));
        memcpy(bad,wire,bytes);put(bad,8,41);
        assert(!spider_geometry_decode(bad,bytes,&b));
        memcpy(bad,wire,bytes);put(bad,28,7);
        assert(!spider_geometry_decode(bad,bytes,&b));
        assert(!memcmp(&b,&unchanged,sizeof(b)));
        assert(!spider_geometry_encode(&a,wire,bytes-1));
        a.count=0;assert(!spider_geometry_encode(&a,wire,sizeof(wire)));
    }
    {
        SpiderVenomHelperState s={0};
        SpiderVenomSegment out[SPIDER_VENOM_WEB_MAX],unchanged[SPIDER_VENOM_WEB_MAX];
        SpiderSegmentPreview r;
        uint32_t i,j;
        s.count=40;s.phase=0x900;s.age=4;s.node[0]=68;s.node[1]=69;
        for(i=0;i<40u;++i){
            s.segments[i].rate=125u+i;
            s.segments[i].phase=1000u+i;
            s.segments[i].effect_position[0]=i*1234u;
            s.segments[i].texture_present=1;
        }
        s.segments[39].owns_texture=1;
        assert(spider_segments_build(&s,0xfffffffeu,3u,out,&r));
        assert(r.count==40 && r.rebased==40 && r.owned_textures==1);
        for(i=0;i<40u;++i){
            assert(out[i].effect_position[0]==i*1234u);
            for(j=0;j<30u;++j)
                assert(spider_segment_angle(s.segments[i].rate,s.segments[i].phase,0xfffffffeu+j)==
                       spider_segment_angle(out[i].rate,out[i].phase,3u+j));
        }
        s.count=38;assert(spider_segments_build(&s,100u,200u,out,&r));
        assert(r.count==38 && !r.owned_textures && out[38].rate==0);
        memcpy(unchanged,out,sizeof(out));
        s.segments[37].rate=256;
        assert(!spider_segments_build(&s,100,200,out,&r));
        assert(!memcmp(out,unchanged,sizeof(out)));
    }
    {
        SpiderVenomFade s={1,0,48,255,254},b,unchanged;
        SpiderVenomFadeReport r={0};
        assert(spider_fade_step(&s,1,&b));
        assert(b.hold==49 && b.shade==255 && b.brightness==255);
        assert(spider_fade_step(&s,2,&b));
        assert(b.hold==50 && b.brightness==247 && b.shade==254);
        s.hold=50;s.brightness=8;s.shade=4;
        assert(spider_fade_step(&s,2,&b));
        assert(b.brightness==0 && b.shade==0 && b.waiting==1);
        assert(spider_fade_step(&b,2,&b));
        assert(b.waiting==0 && b.hold==0 && b.shade==0);
        assert(spider_fade_project(&s,2,&r) && r.steps==2 && r.ticks==4);
        s.hold=0;s.brightness=255;s.shade=0;
        assert(spider_fade_project(&s,1,&r) && r.steps<256);
        s.waiting=0;assert(spider_fade_project(&s,2,&r) && !r.steps);
        s.waiting=1;s.other_wait=1;unchanged=b;
        assert(!spider_fade_step(&s,2,&b) && !memcmp(&b,&unchanged,sizeof(b)));
        s.other_wait=0;assert(!spider_fade_step(&s,0,&b));
        assert(!spider_fade_step(&s,7,&b));
        s.shade=256;assert(!spider_fade_step(&s,2,&b));
    }
    {
        SpiderVenomHelperState s={0},out;
        uint32_t i;
        s.count=38;s.phase=0x900;s.age=2;s.node[0]=68;s.node[1]=69;
        s.wave_enabled=1;s.wave_vector[0]=123;
        for(i=0;i<38;++i){
            s.segments[i].texture_present=1;s.segments[i].shared_slot4=1;
            s.segments[i].rate=125;s.segments[i].phase=i;
        }
        assert(spider_composite_helper(&s,100,200,&out));
        assert(out.count==38 && out.wave_vector[0]==123 && out.wave_enabled==1);
        assert(out.segments[37].phase==spider_segment_rebase(125,37,100,200));
        s.segments[37].shared_slot4=0;
        assert(!spider_composite_helper(&s,100,200,&out));
        assert(out.count==38 && out.segments[37].shared_slot4==1);
    }
    {
        SpiderVenomComposite a={0},b={0};
        SpiderLifeGraph g;
        SpiderLifePool pool;
        SpiderLifeReport r;
        uint32_t i;
        a.kind=b.kind=SPIDER_PLAN_HELPER;
        a.blockers=b.blockers=0x7fu;
        a.phase.count=b.phase.count=1;
        a.queue.count=b.queue.count=1;
        a.queue.words[0][0]=b.queue.words[0][0]=12;
        a.queue.words[0][1]=b.queue.words[0][1]=5;
        a.helper.count=38;b.helper.count=40;
        a.helper.phase=b.helper.phase=0x900;
        for(i=0;i<40u;++i){
            a.helper.segments[i].shared_slot4=b.helper.segments[i].shared_slot4=1;
            a.helper.segments[i].texture_present=b.helper.segments[i].texture_present=1;
        }
        assert(spider_life_trial(&a,&b,&r));
        assert(r.old_objects==47 && r.new_objects==45 && r.rollback_ok==45);
        assert(r.old_bytes==7828 && r.new_bytes==7468 && r.peak_bytes==15296);
        assert(r.staged==45 && r.retired==47 && r.commit_ok && r.blockers);
        assert(r.slot4_old==40 && r.slot4_new==38 && r.slot4_peak==78 &&
            r.slot4_after==38 && r.slot4_rollback_ok==45);
        a.blockers=b.blockers=0x5fu; /* missing external lifetime blocker */
        assert(!spider_life_trial(&a,&b,&r) && !r.commit_ok);
        a.blockers=b.blockers=0x7fu;
        assert(spider_life_trial(&b,&a,&r) && r.rollback_ok==47);
        assert(r.slot4_old==38 && r.slot4_new==40 && r.slot4_peak==78 &&
            r.slot4_after==40 && r.slot4_rollback_ok==47);
        assert(spider_life_graph(&a,&g));
        assert(spider_life_graph_valid(&g));
        {
            SpiderLifeGraph bad=g;
            SpiderLifePool unchanged;
            assert(spider_life_stage(&g,0xffffffffu,&pool)==1);
            memcpy(&unchanged,&pool,sizeof(pool));
            bad.bytes++;
            assert(!spider_life_graph_valid(&bad));
            assert(spider_life_stage(&bad,0xffffffffu,&pool)==-1);
            assert(!memcmp(&pool,&unchanged,sizeof(pool)));
            bad=g;bad.objects[0].link=1;
            assert(!spider_life_graph_valid(&bad));
            bad=g;bad.objects[5].owner=3; /* effect must belong to record array */
            assert(!spider_life_graph_valid(&bad));
            bad=g;bad.objects[5].texture_slot=0;
            assert(!spider_life_graph_valid(&bad));
            bad=g;bad.objects[5].kind=SPIDER_LIFE_POINTS;
            assert(!spider_life_graph_valid(&bad));
            bad=g;bad.objects[5].bytes++;bad.bytes++;
            assert(!spider_life_graph_valid(&bad));
            bad=g;bad.objects[bad.count-1].bytes-=32;bad.bytes-=32;
            assert(!spider_life_graph_valid(&bad));
            bad=g;bad.objects[0].texture_slot=4;
            assert(!spider_life_graph_valid(&bad));
            bad=g;bad.count=SPIDER_LIFE_MAX+1;
            assert(!spider_life_graph_valid(&bad));
            assert(pool.slot4_borrows==38);
            ++pool.slot4_borrows;
            assert(!spider_life_pool_valid(&pool));
            pool=unchanged;
            pool.occupied[0]=2;
            assert(!spider_life_pool_valid(&pool));
            pool=unchanged;pool.occupied[1]=0;
            assert(!spider_life_pool_valid(&pool));
        }
        assert(spider_life_stage(&g,4,&pool)==0 && !pool.count && !pool.bytes && !pool.slot4_borrows);
        assert(spider_life_stage(&g,20,&pool)==0 && !pool.count && !pool.bytes && !pool.slot4_borrows);
        assert(spider_life_stage(&g,0xffffffffu,&pool)==1);
        assert(pool.slot4_borrows==38);
        assert(spider_life_retire(&pool) && !pool.count && !pool.bytes && !pool.slot4_borrows);
        a.helper.segments[37].owns_texture=1;
        assert(!spider_life_trial(&a,&b,&r) && !r.commit_ok);
        a.kind=SPIDER_PLAN_PATH;a.path.length=6;a.path.words[0]=11;a.path.words[1]=6;
        a.path.count=48;
        assert(spider_life_trial(&a,&b,&r));
        assert(r.new_objects==2 && r.new_bytes==600 && r.rollback_ok==2);
        assert(r.slot4_old==40 && !r.slot4_new && r.slot4_peak==40 && !r.slot4_after);
        assert(spider_life_trial(&b,&a,&r));
        assert(!r.slot4_old && r.slot4_new==40 && r.slot4_peak==40 && r.slot4_after==40);
        b.kind=SPIDER_PLAN_FADE;b.phase.count=b.queue.count=2;
        b.queue.words[0][0]=6;b.queue.words[0][4]=2;
        b.queue.words[1][0]=14;b.queue.words[1][1]=3;
        assert(spider_life_trial(&a,&b,&r) && r.old_objects==2 && r.old_bytes==32);
        assert(!r.slot4_old && !r.slot4_new && !r.slot4_peak && !r.slot4_after);
        assert(spider_life_graph(&b,&g) && spider_life_graph_valid(&g));
        g.objects[0].link=1;
        assert(!spider_life_graph_valid(&g));
        assert(spider_life_graph(&a,&g) && spider_life_graph_valid(&g));
        g.objects[1].bytes=12;g.bytes=36;
        assert(!spider_life_graph_valid(&g));
        b.queue.words[0][4]=1;
        assert(!spider_life_trial(&a,&b,&r));
    }
    {
        SpiderBodyTopology t={0};
        SpiderBodyList a={0},b={0};
        uint32_t i,moves=99;
        assert(spider_body_topology_valid(&t));
        assert(spider_body_topology_trial(&a,&b,&moves) && moves==0);
        t.count=3;t.head=1;t.tail=3;
        t.next[1]=2;t.next[2]=3;t.previous[2]=1;t.previous[3]=2;
        assert(spider_body_topology_valid(&t));
        assert(spider_body_topology_move_after(&t,3,0) && t.head==3 && t.tail==2);
        assert(spider_body_topology_move_after(&t,3,2) && t.head==1 && t.tail==3);
        assert(spider_body_topology_move_after(&t,2,0) && t.head==2 && t.tail==3);
        assert(!spider_body_topology_move_after(&t,2,2));
        t.next[3]=2;assert(!spider_body_topology_valid(&t));
        t.next[3]=0;t.previous[1]=0;assert(!spider_body_topology_valid(&t));
        a.count=b.count=SPIDER_BODY_LIST_MAX;
        for(i=0;i<a.count;++i){
            a.items[i].actor.block.id=i+1u;
            a.items[i].actor.off=64u*(i+1u);
            a.items[i].vtable=1;a.items[i].type=99;
            b.items[a.count-1u-i]=a.items[i];
        }
        assert(spider_body_topology_trial(&a,&b,&moves) && moves==a.count-1u);
        b.items[0]=b.items[1];moves=99;
        assert(!spider_body_topology_trial(&a,&b,&moves) && moves==99);
        b.count--;assert(!spider_body_topology_trial(&a,&b,&moves));
    }
    {
        SpiderBodyListsReport body={0};
        SpiderVenomCompositeReport composite={0};
        SpiderLifeReport life={0};
        SpiderScalarTrial scalar={0};
        SpiderUnifiedTrial r;
        body.compared=1;body.topology_ok=3;
        composite.detached=1;composite.blockers=0x7f;
        life.commit_ok=1;life.new_objects=45;
        life.rollback_ok=life.slot4_rollback_ok=45;life.blockers=0x7f;
        life.slot4_old=40;life.slot4_new=life.slot4_after=38;life.slot4_peak=78;
        scalar.ok=scalar.forward_ok=scalar.hash_equal=1;scalar.fields=15;scalar.rollback_cases=16;
        spider_unified_trial(&body,1,&composite,1,&life,1,&scalar,0,&r);
        assert(r.private_ready && r.passed==15 && r.refused==16 && r.blockers==0x7f);
        spider_unified_trial(&body,1,&composite,1,&life,1,&scalar,1,&r);
        assert(r.private_ready && r.passed==31 && !r.refused && r.blockers);
        body.topology_blocked=2;
        spider_unified_trial(&body,1,&composite,1,&life,1,&scalar,1,&r);
        assert(!r.private_ready && (r.refused&SPIDER_UNIFIED_BODY));
        body.topology_blocked=0;life.slot4_after=37;
        spider_unified_trial(&body,1,&composite,1,&life,1,&scalar,1,&r);
        assert(!r.private_ready && (r.refused&SPIDER_UNIFIED_LIFECYCLE));
        life.slot4_after=38;scalar.rollback_cases=15;
        spider_unified_trial(&body,1,&composite,1,&life,1,&scalar,1,&r);
        assert(!r.private_ready && (r.refused&SPIDER_UNIFIED_SCALARS));
        spider_unified_trial(&body,0,&composite,0,&life,0,&scalar,0,&r);
        assert(!r.private_ready && r.blockers);
    }
    {
        uint8_t resource[SPIDER_STATE_VENOM_TRG_BYTES]={0};
        SpiderVenomResourceView view={0};
        SpiderSignalReport r;
        uint32_t i,a,b,c,d,e;
        for(i=0;i<SPIDER_PHASE_NODES;++i)
            view.offsets[i]=SPIDER_PHASE_TABLE_END+16u*i;
        a=view.offsets[1];b=view.offsets[2];c=view.offsets[3];
        d=view.offsets[4];e=view.offsets[5];
        resource[view.offsets[7]]=7;
        resource[a]=1;resource[a+6]=2;resource[a+8]=7;resource[a+10]=7;
        resource[b]=6;resource[b+2]=1;resource[b+4]=7;
        resource[c]=5;resource[c+4]=1;resource[c+6]=7;
        resource[d]=1;resource[d+6]=20; /* crosses the next node */
        resource[e]=2;resource[e+2]=2;resource[e+4]=7;
        resource[e+6]=0xff;resource[e+7]=0xff; /* invalid target */
        spider_signal_sources(resource,&view,7,&r);
        assert(r.valid && r.eligible && r.node_type==7 && r.incoming==3);
        assert(r.sources[0]==1 && r.sources[1]==2 && r.sources[2]==3 && r.sources[3]==0xffff);
        assert(r.decoded==3 && r.malformed==2 && r.unknown==SPIDER_PHASE_NODES-5);
        spider_signal_sources(resource,&view,SPIDER_PHASE_NODES,&r);
        assert(!r.valid && !r.incoming);
        view.offsets[3]=view.offsets[2];
        spider_signal_sources(resource,&view,7,&r);
        assert(!r.valid && !r.incoming);
    }
    {
        SpiderVenomDelayGate g,unchanged;
        assert(spider_venom_delay_gate(0,2,3,&g) && !g.ready && g.elapsed==2);
        assert(spider_venom_delay_gate(2,2,3,&g) && g.ready && g.overshoot==1);
        assert(spider_venom_delay_gate(0,3,3,&g) && g.ready && !g.overshoot);
        assert(spider_venom_delay_gate(12,2,0xffff,&g) && g.immediate && g.ready && !g.overshoot);
        assert(spider_venom_delay_gate(0,3,0xfffe,&g) && !g.ready && !g.immediate);
        assert(spider_venom_delay_gate(0,0,0,&g) && g.ready && !g.overshoot);
        unchanged=g;
        assert(!spider_venom_delay_gate(UINT32_MAX,1,1,&g));
        assert(!spider_venom_delay_gate(0,7,1,&g));
        assert(!spider_venom_delay_gate(0,2,65536,&g));
        assert(!memcmp(&g,&unchanged,sizeof(g)));
    }
    {
        SpiderPlayerWaitStep w,unchanged;
        assert(spider_player_command_words(2)==5 && spider_player_command_words(5)==7);
        assert(spider_player_command_words(9)==4 && spider_player_command_words(15)==3);
        assert(!spider_player_command_words(10) && !spider_player_command_words(0));
        assert(spider_player_wait_step(3,2,&w) && !w.complete && w.next==1);
        assert(spider_player_wait_step(1,1,&w) && !w.complete && w.next==0);
        assert(spider_player_wait_step(0,2,&w) && w.complete && w.next==0);
        assert(spider_player_wait_step(0,0,&w) && !w.complete);
        unchanged=w;
        assert(!spider_player_wait_step(0x80000000u,1,&w));
        assert(!spider_player_wait_step(0,7,&w));
        assert(!memcmp(&w,&unchanged,sizeof(w)));
    }
    {
        uint32_t args[4]={0},pos[3]={0};
        SpiderPlayerDistance d,unchanged;
        SpiderPlayerRouteRun run={0};
        args[0]=63u*4096;args[1]=0;pos[1]=5000u*4096;
        assert(spider_player_distance(2,args,pos,&d) && d.inside && d.squared==3969);
        args[0]=64u*4096;
        assert(spider_player_distance(2,args,pos,&d) && !d.inside && d.squared==4096);
        pos[0]=1; /* +63.999 floors to +63 */
        assert(spider_player_distance(2,args,pos,&d) && d.inside && d.squared==3969);
        args[0]=0;pos[0]=63u*4096+1; /* -63.0002 floors to -64 */
        assert(spider_player_distance(2,args,pos,&d) && !d.inside && d.squared==4096);
        pos[0]=pos[1]=pos[2]=0;
        args[0]=3u*4096;args[1]=4u*4096;args[2]=12u*4096;
        assert(spider_player_distance(2,args,pos,&d) && d.squared==25);
        assert(spider_player_distance(5,args,pos,&d) && d.squared==169);
        unchanged=d;args[0]=0x7fffffffu;
        assert(!spider_player_distance(5,args,pos,&d));
        pos[0]=0x80000000u;
        assert(!spider_player_distance(2,args,pos,&d));
        assert(!spider_player_distance(9,args,pos,&d));
        assert(!memcmp(&d,&unchanged,sizeof(d)));
        d.squared=20000;d.inside=0;
        assert(!spider_player_route_observe(&run,0,&d));
        d.squared=5000;
        assert(!spider_player_route_observe(&run,1,&d));
        d.squared=5100;
        assert(spider_player_route_observe(&run,1,&d) && run.min_sq==5000);
        d.squared=5200;
        assert(!spider_player_route_observe(&run,1,&d) && run.retreat_seen);
        d.squared=4000;d.inside=1;
        assert(!spider_player_route_observe(&run,0,&d) && run.count==1 && run.inside_seen);
        d.squared=6000;d.inside=0;
        assert(!spider_player_route_observe(&run,1,&d) && !run.retreat_seen);
    }
    {
        SpiderHeadingAnchor a={0};
        assert(spider_heading_step(&a,2064,0,2064,1,0,1)==2064 && a.primed && !a.locked);
        assert(spider_heading_step(&a,2064,0,2064,1,1,1)==2064 && a.locked);
        assert(spider_heading_step(&a,2100,0,2100,0,1,0)==2100 && a.locked);
        assert(spider_heading_step(&a,2100,0,2100,0,1,1)==2064);
        assert(spider_heading_step(&a,2101,1,2100,0,1,1)==2101 && !a.locked);
        assert(spider_heading_step(&a,123,0,123,1,0,1)==123 && !a.locked);
        assert(spider_heading_step(&a,124,0,124,1,1,1)==124 && !a.locked);
        assert(spider_heading_step(&a,124,0,124,1,1,1)==124 && a.locked);
        assert(spider_heading_step(&a,125,0,124,0,1,1)==125 && !a.locked);
        assert(spider_heading_step(&a,4,4090,10,1,0,1)==4);
        assert(spider_heading_step(&a,4,4090,10,1,1,1)==4 && a.locked);
        assert(spider_heading_step(&a,6,4090,12,0,1,1)==4);
        assert(spider_heading_step(&a,6,4090,12,0,0,1)==6 && !a.locked);
    }
    {
        /* Reproduce V43's previously rejected stable samples and
         * first camera rotation; no actual runtime success implied. */
        SpiderHeadingAnchor a={0};
        uint32_t motion[3]={0,0,81856};
        assert(spider_heading_reference(21,motion));
        assert(spider_heading_step(&a,2053,1024,1029,
            spider_heading_reference(21,motion),0,1)==2053);
        assert(spider_heading_step(&a,2053,1024,1029,
            spider_heading_reference(21,motion),1,1)==2053 && a.locked);
        assert(spider_heading_step(&a,2319,1024,1295,1,1,1)==2053);
        assert(spider_heading_step(&a,3448,1024,2424,0,1,1)==2053);
        assert(spider_heading_step(&a,3448,1024,2424,0,1,0)==3448);
        motion[0]=2080;assert(spider_heading_reference(21,motion));
        motion[0]=8352;assert(!spider_heading_reference(21,motion));
        motion[0]=0;motion[2]=15328;assert(!spider_heading_reference(21,motion));
        motion[2]=81856;motion[1]=1;assert(!spider_heading_reference(21,motion));
        motion[1]=0;assert(!spider_heading_reference(1,motion));
        assert(spider_heading_step(&a,3448,1024,2424,0,0,1)==3448 && !a.locked);
    }
    {
        SpiderHeadingAnchor a={1,1,1024,1029,2053};
        assert(spider_heading_air_continuous(2,4,1));
        assert(spider_heading_air_continuous(3,8,1));
        assert(!spider_heading_air_continuous(0,0,1));
        assert(!spider_heading_air_continuous(4,8,1));
        assert(!spider_heading_air_continuous(2,9,1));
        assert(spider_heading_air_continuous(0,0,0));
        assert(spider_heading_air_continuous(1,6,0));
        assert(!spider_heading_air_continuous(2,6,0));
        assert(!spider_heading_air_continuous(1,7,0));
        assert(spider_heading_air(&a,3523,1024,2499,1,1)==2053);
        assert(spider_heading_air(&a,3523,1024,2499,1,0)==3523);
        assert(spider_heading_air(&a,3523,1024,2499,0,1)==3523);
        assert(spider_heading_air(&a,3524,1025,2499,1,1)==3524);
        assert(spider_heading_air(&a,3524,1024,2499,1,1)==3524);
        a.locked=0;
        assert(spider_heading_air(&a,3523,1024,2499,1,1)==3523);
    }
    {
        uint8_t resource[SPIDER_STATE_VENOM_TRG_BYTES]={0};
        SpiderVenomResourceView v={0},unchanged;
        SpiderSignalReport r;
        uint32_t base=0x10000000u,i,off;
        /* Construct exact relocated table, then verify shared link decoder. */
        resource[0]='_';resource[1]='T';resource[2]='R';resource[3]='G';
        resource[4]=2;resource[6]=1;resource[8]=88;resource[9]=1;
        for(i=0;i<SPIDER_PHASE_NODES;++i){
            uint32_t p=base+SPIDER_PHASE_TABLE_END+16u*i;
            off=12u+4u*i;
            resource[off]=(uint8_t)p;resource[off+1]=(uint8_t)(p>>8);
            resource[off+2]=(uint8_t)(p>>16);resource[off+3]=(uint8_t)(p>>24);
        }
        resource[SPIDER_PHASE_TABLE_END+16u*(SPIDER_PHASE_NODES-1u)]=255;
        resource[SPIDER_PHASE_TABLE_END+16u*4u]=1;
        off=SPIDER_PHASE_TABLE_END+16u*8u;
        resource[off]=6;resource[off+2]=1;resource[off+4]=4;
        assert(spider_signal_relocated_view(resource,sizeof(resource),base,&v));
        spider_signal_sources(resource,&v,4,&r);
        assert(r.valid && r.eligible && r.incoming==1 && r.sources[0]==8);
        unchanged=v;
        assert(!spider_signal_relocated_view(resource,sizeof(resource)-1u,base,&v));
        assert(!spider_signal_relocated_view(resource,sizeof(resource),0xfffffff0u,&v));
        assert(!spider_signal_relocated_view(resource,sizeof(resource),base+1u,&v));
        memcpy(resource+16u,resource+12u,4u);
        assert(!spider_signal_relocated_view(resource,sizeof(resource),base,&v));
        assert(!memcmp(&v,&unchanged,sizeof(v)));
    }
    {
        SpiderScriptCadence c={0};
        SpiderScriptDeadline d={0},keep;
        unsigned i,j;
        const uint32_t durations[]={32,128,256,128,4,4,4,4,4,4,4,4,4,
            4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,128,32,128};
        const uint32_t patterns[][5]={{1,1,1,1,1},{2,2,2,2,2},
            {3,3,3,3,3},{2,1,3,2,2},{6,6,6,6,6}};
        assert(sizeof(durations)/sizeof(durations[0])==34u);
        for(i=0;i<5u;++i){
            uint32_t tick=0xfffffff0u;
            uint64_t activation=0,last=0;
            unsigned n=0;
            assert(spider_cadence_start(&c,tick,1u,3u));
            for(j=0;j<34u;++j){
                assert(spider_cadence_terminal_wait(&c,activation,durations[j],&d));
                while(!spider_cadence_due(&c,&d)){
                    tick+=patterns[i][n++%5u];
                    assert(spider_cadence_advance(&c,tick,1u,0)>=0);
                }
                assert(d.completion>=last && c.wall>=d.completion);
                assert(c.wall-d.completion<6u);
                last=d.completion;activation=d.next_activation;
            }
            assert(last==1203u);
        }
        assert(spider_cadence_start(&c,100u,2u,3u));
        assert(spider_cadence_advance(&c,102u,2u,0)==0);
        assert(c.wall==2u && c.logical==0u);
        assert(spider_cadence_terminal_wait(&c,0u,1u,&d));
        assert(spider_cadence_advance(&c,102u,2u,1)==0);
        assert(!spider_cadence_due(&c,&d));
        assert(spider_cadence_advance(&c,9000u,2u,0)==0);
        assert(c.wall==2u && c.logical==0u);
        assert(spider_cadence_advance(&c,9001u,2u,0)==1);
        assert(c.wall==3u && c.logical==3u);
        assert(spider_cadence_advance(&c,9004u,2u,0)==1);
        assert(spider_cadence_due(&c,&d));
        assert(spider_cadence_advance(&c,9011u,2u,0)==-1);
        assert(!spider_cadence_due(&c,&d));
        assert(spider_cadence_start(&c,0u,3u,2u));
        assert(!spider_cadence_due(&c,&d)); /* stale epoch */
        keep=d;
        assert(!spider_cadence_terminal_wait(&c,1u,4u,&d));
        assert(!spider_cadence_terminal_wait(&c,0u,0u,&d));
        assert(!spider_cadence_terminal_wait(&c,UINT64_MAX-1u,4u,&d));
        assert(!memcmp(&keep,&d,sizeof(d)));
        assert(spider_cadence_advance(&c,2u,4u,0)==-1);
    }
    {
        SpiderScriptWaitTrial w={0},before;
        uint8_t node[40]={1,0,203,0,0,16,2,0,2,0,3,0,0,2,4,255};
        uint8_t shifted[38]={1,0,203,0,0,16,2,0,2,0,3,0,0,255};
        size_t command=0;
        uint32_t duration=0,i,sum_ref=0,sum_trial=0;
        const uint32_t durations[]={32,128,256,128,4,4,4,4,4,4,4,4,4,
            4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,128,32,128};
        node[34]=0x80;node[35]=0x42;node[36]=4;node[38]=0;node[39]=0x41;
        assert(spider_wait_single_node(node,sizeof(node),0u,10u,&command,&duration));
        assert(command==34u && duration==4u);
        shifted[32]=0x80;shifted[33]=0x42;shifted[34]=4;shifted[36]=0;shifted[37]=0x41;
        assert(spider_wait_single_node(shifted,sizeof(shifted),2u,10u,&command,&duration));
        assert(command==32u && duration==4u);
        node[38]=1;
        assert(!spider_wait_single_node(node,sizeof(node),0u,10u,&command,&duration));
        node[38]=0;node[8]=10;
        assert(!spider_wait_single_node(node,sizeof(node),0u,10u,&command,&duration));
        node[8]=2;
        assert(!spider_wait_single_node(node,sizeof(node)-1u,0u,10u,&command,&duration));
        assert(!spider_wait_single_node(node,sizeof(node),1u,10u,&command,&duration));
        assert(spider_wait_trial_plan(4u,&w));
        assert(w.adjusted==8u && w.native_span==8u && w.reference_span==12u && w.trial_span==12u);
        for(i=0;i<34u;++i){
            assert(spider_wait_trial_plan(durations[i],&w));
            sum_ref+=w.reference_span;sum_trial+=w.trial_span;
        }
        assert(sum_ref==1206u && sum_trial==1212u);
        for(i=1u;i<=65535u;++i){
            if(spider_wait_trial_plan(i,&w)){
                assert(w.adjusted>=i && w.adjusted<=65535u);
                assert(w.trial_span>=w.reference_span && w.trial_span-w.reference_span<=1u);
            }
        }
        before=w;
        assert(!spider_wait_trial_plan(0u,&w));
        assert(!spider_wait_trial_plan(65536u,&w));
        assert(!memcmp(&before,&w,sizeof(w)));
    }
    {
        /* Same original durations as V50 measured main-chain; no
         * scene identity or node IDs enter the generic algorithm. */
        const uint32_t durations[]={32,128,256,128,4,4,4,4,4,4,4,4,4,
            4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,128,32,128};
        SpiderScriptWaitTrial w={0},before;
        unsigned carry=0,other=0,i,rounded_up=0,rounded_down=0;
        uint32_t target=0,total=0;
        for(i=0;i<34u;++i){
            assert(spider_wait_trial_balanced(durations[i],&carry,&w));
            target+=w.reference_span;total+=w.trial_span;
            assert(total==target+carry && carry<=1u);
            assert(w.adjusted>=w.duration);
            rounded_up+=w.trial_span>w.reference_span;
            rounded_down+=w.trial_span<w.reference_span;
        }
        assert(target==1206u && total==1206u && carry==0u);
        assert(rounded_up==3u && rounded_down==3u);
        /* Interleaved independent chains must retain separate carry. */
        assert(spider_wait_trial_balanced(32u,&carry,&w));
        assert(carry==1u && w.trial_span==40u);
        assert(spider_wait_trial_balanced(32u,&other,&w));
        assert(other==1u && w.trial_span==40u);
        assert(spider_wait_trial_balanced(4u,&carry,&w));
        assert(carry==1u && w.trial_span==12u);
        assert(spider_wait_trial_balanced(32u,&carry,&w));
        assert(carry==0u && w.trial_span==38u && other==1u);
        assert(spider_wait_trial_balanced(128u,&other,&w));
        assert(other==0u && w.trial_span==134u);
        /* Exhaustively compare both phases of every legal input to
         * the existing upward-rounded plan. Reject out-of-range. */
        for(i=1u;i<=65535u;++i){
            SpiderScriptWaitTrial original={0};
            int valid=spider_wait_trial_plan(i,&original);
            unsigned phase;
            for(phase=0;phase<=1u;++phase){
                unsigned state=phase;
                before=w;
                if(spider_wait_trial_balanced(i,&state,&w)){
                    assert(valid && w.adjusted>=i);
                    assert(w.adjusted<=original.adjusted);
                    assert(w.trial_span+phase==w.reference_span+state);
                    assert(state<=1u);
                }else{
                    assert(!valid);
                    assert(state==phase && !memcmp(&w,&before,sizeof(w)));
                }
            }
        }
        carry=2u;before=w;
        assert(!spider_wait_trial_balanced(32u,&carry,&w));
        assert(carry==2u && !memcmp(&w,&before,sizeof(w)));
        carry=1u;
        assert(!spider_wait_trial_balanced(0u,&carry,&w));
        assert(carry==1u && !memcmp(&w,&before,sizeof(w)));
    }
    return 0;
}
