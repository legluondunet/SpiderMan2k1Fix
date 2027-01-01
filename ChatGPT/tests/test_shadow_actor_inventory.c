#include "../../shadow_actor_inventory.h"
#include <assert.h>
#include <stdio.h>
typedef struct {uint32_t address;unsigned char bytes[0xd0];} Block;
static Block blocks[24];
static unsigned used;
static unsigned char *block(uint32_t address){
  unsigned i;for(i=0;i<used;++i)if(blocks[i].address==address)return blocks[i].bytes;
  assert(used<24);blocks[used].address=address;return blocks[used++].bytes;
}
static void put(uint32_t address,unsigned offset,uint32_t v){memcpy(block(address)+offset,&v,4);}
static int read_mem(uintptr_t address,void *out,size_t length){
  unsigned i;for(i=0;i<used;++i)if(address>=blocks[i].address &&
    address-blocks[i].address<=sizeof(blocks[i].bytes) &&
    length<=sizeof(blocks[i].bytes)-(address-blocks[i].address)){
    memcpy(out,blocks[i].bytes+(address-blocks[i].address),length);return 1;
  }
  return 0;
}
static void quad(uint32_t p,uint32_t next,uint32_t prev,uint32_t descriptor){
  put(p,0,0x53b35c);put(p,4,prev);put(p,8,next);put(p,0x60,descriptor);
  put(p,0x10,12);put(p,0x3c,34);put(p,0x48,56);put(p,0x54,78);
}
int main(void){
  const uint32_t player=0x100000,enemy=0x110000,pickup=0x120000;
  const uint32_t a=0x200000,b=0x210000,c=0x220000,d=0x230000,e=0x240000,desc=0x300000;
  const uint32_t heads[]={0x6a9038u,0x60fb94u,0x56efe4u,0x60dab8u,0x60daacu,
    0x56e89cu,0x56e990u,0x56e994u,0x60dab4u};
  SpiderShadowInventory r;
  unsigned i;
  for(i=0;i<sizeof(heads)/sizeof(heads[0]);++i)put(heads[i],0,0);
  put(heads[0],0,player);put(heads[1],0,pickup);put(heads[2],0,enemy);
  put(player,0,0x53c464);put(player+0xac0,0,a);
  put(player+0xac0,4,b);
  /* Shadow-only classification must use the current main receiver.
   * Never adopt another material, alias, stale address or wrong class. */
  int32_t origin[3]={0};
  put(player,8,7);put(player,12,(uint32_t)-95);put(player,16,11);
  assert(spider_shadow_player_origin(read_mem,a,origin));
  assert(origin[0]==7 && origin[1]==-95 && origin[2]==11);
  assert(!spider_shadow_player_origin(read_mem,b,origin));
  put(player+0xac0,0,c);
  assert(!spider_shadow_player_origin(read_mem,a,origin));
  put(player+0xac0,0,a);put(player+0xac0,4,a);
  assert(!spider_shadow_player_origin(read_mem,a,origin));
  put(player+0xac0,4,b);put(player,0,0x53c6b8);
  assert(!spider_shadow_player_origin(read_mem,a,origin));
  put(player,0,0x53c464);put(heads[0],0,0x140000);
  assert(!spider_shadow_player_origin(read_mem,a,origin));
  put(heads[0],0,player);
  put(enemy,0,0x53c6b8);block(enemy)[0x46]=8;put(enemy,0xcc,c);
  put(pickup,0,0x53bc5c);block(pickup)[0x46]=8;put(pickup,0xcc,d);
  put(0x56eb2c,0,a);
  quad(a,b,0,desc);quad(b,c,a,desc+1);quad(c,d,b,desc);quad(d,e,c,desc);quad(e,0,d,desc);
  spider_shadow_inventory(read_mem,desc,1,&r);
  assert(r.quads==5 && r.named==4);
  assert(r.player_direct==1 && r.player_alt==1 && r.generic==1 && r.pickup==1 && r.unmatched==1);
  assert(!r.aliases && !r.quad_incomplete && !r.body_incomplete && r.count==4);
  assert(r.samples[0].kind==1 && r.samples[0].named && r.samples[0].corners[3][0]==78);
  assert(r.samples[1].kind==2 && !r.samples[1].named);
  assert(r.samples[2].owner==enemy);
  assert(r.samples[3].kind==4 && r.samples[3].owner==pickup && r.samples[3].named);
  /* Never attribute a non-Shadow2 quad to an arbitrary body. */
  put(enemy,0xcc,b);spider_shadow_inventory(read_mem,desc,1,&r);
  assert(!r.generic && r.player_alt==1 && r.unmatched==2 && !r.aliases);
  put(enemy,0xcc,a);spider_shadow_inventory(read_mem,desc,1,&r);
  assert(r.aliases==1);
  /* Black Cat actually owns the previously unmatched native quad e.
   * Her generic receiver field must never be treated as a second shadow. */
  const uint32_t cat=0x130000;
  put(heads[6],0,cat);put(cat,0,0x53b448);put(cat,0x38,0x13f);
  put(cat+0x33c,0,e);block(cat)[0x46]=8;put(cat,0xcc,d);
  put(enemy,0xcc,c);
  spider_shadow_inventory(read_mem,desc,1,&r);
  assert(r.generic==2 && !r.unmatched && !r.aliases && r.count==5);
  unsigned found=0;
  for(i=0;i<r.count;++i)if(r.samples[i].owner==cat){
    assert(r.samples[i].quad==e && r.samples[i].kind==3);++found;
  }
  assert(found==1);
  spider_shadow_inventory(read_mem,desc,0,&r);
  assert(r.generic==1 && r.unmatched==1 && !r.aliases);
  put(cat+0x33c,0,0);
  spider_shadow_inventory(read_mem,desc,1,&r);
  assert(r.generic==1 && r.unmatched==1 && !r.aliases);
  /* A cyclic list is bounded and explicitly incomplete. */
  put(e,8,a);spider_shadow_inventory(read_mem,desc,1,&r);assert(r.quad_incomplete);
  puts("shadow actor inventory: ownership, alternate material, pickup isolation, cycle guard OK");
  return 0;
}
