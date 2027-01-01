#include "../../shadow_actor_inventory.h"
#include <assert.h>
#include <stdio.h>
typedef uint32_t DWORD;
typedef int32_t LONG;
#define __cdecl
static volatile LONG flip_count;
static int debug_log_enabled=1;
static unsigned shadow_actor_inventory_count,shadow_blackcat_native_verified;
static unsigned char memory[0x10000];
static unsigned material_read_calls;
static unsigned reject_joined;
enum { SPIDER_MENUBG43_RECORD_STRIDE=240, SPIDER_MENUBG43_RECORD_CAP=0x3c00 };
static unsigned char queue[SPIDER_MENUBG43_RECORD_CAP][SPIDER_MENUBG43_RECORD_STRIDE];
#define SPIDER_MENUBG43_RECORD_BASE ((uintptr_t)queue)
static int render_fast_queue_ready;
static unsigned checked_reads;
static DWORD GetCurrentThreadId(void){return 1;}
static LONG InterlockedCompareExchange(volatile LONG *p,LONG x,LONG c){(void)x;(void)c;return *p;}
static DWORD GetEnvironmentVariableA(const char *n,char *s,size_t z){(void)n;(void)s;(void)z;return 0;}
static void log_line(const char *s){(void)s;}
static int shadow_trace_read(uintptr_t p,void *out,size_t bytes){
  ++checked_reads;
  if(p>=SPIDER_MENUBG43_RECORD_BASE && p-SPIDER_MENUBG43_RECORD_BASE<sizeof(queue) &&
     bytes<=sizeof(queue)-(p-SPIDER_MENUBG43_RECORD_BASE)){
    memcpy(out,(const void*)p,bytes);return 1;
  }
  if(p<0x10000u || p-0x10000u>sizeof(memory) || bytes>sizeof(memory)-(p-0x10000u))return 0;
  if(reject_joined && p==0x15000 && bytes==3*16+56){
    memset(out,0xff,bytes-1);return 0;
  }
  if(p>=0x13000u && p<0x13014u)++material_read_calls;
  memcpy(out,memory+p-0x10000u,bytes);return 1;
}
#include "../../shadow_actor_mesh.inc"
static void put(uint32_t p,uint32_t x){memcpy(memory+p-0x10000u,&x,4);}
static void check_mesh_reads(void){
  uint32_t frame[14+0x4d4/4]={0},m[16],header[4]={1,2,3,4},h[4];
  uint32_t *slot=frame+14+0x204/4;
  for(unsigned i=0;i<16;++i)slot[i]=i+1;
  checked_reads=0;
  frame[9]=0x475d83;
  assert(shadow_mesh_matrix(frame,(uintptr_t)slot,m) && !memcmp(m,slot,sizeof(m)));
  frame[9]=0x475d9a;slot[13]=99;
  assert(shadow_mesh_matrix(frame,(uintptr_t)slot,m) && m[13]==99 && checked_reads==0);
  assert(!shadow_mesh_matrix(frame,(uintptr_t)(slot+1),m) && checked_reads==1);
  frame[9]=0x474729;
  assert(!shadow_mesh_matrix(frame,(uintptr_t)slot,m) && checked_reads==2);
  put(0x14000,123);
  assert(shadow_mesh_matrix(frame,0x14000,m) && m[0]==123 && checked_reads==3);
  put(0x14000,0);
  slot=frame+14+0x78/4;
  slot[0]=42;
  assert(!shadow_mesh_matrix(frame,(uintptr_t)slot,m) && checked_reads==4);
  shadow_mesh_direct_installed=1;
  assert(shadow_mesh_matrix(frame,(uintptr_t)slot,m) && m[0]==42);
  frame[9]=0x47473c;slot[0]=43;
  assert(shadow_mesh_matrix(frame,(uintptr_t)slot,m) && m[0]==43 && checked_reads==4);
  assert(!shadow_mesh_matrix(frame,(uintptr_t)(slot+1),m) && checked_reads==5);
  shadow_mesh_direct_installed=0;

  checked_reads=0;
  memcpy(queue[0],header,sizeof(header));
  assert(shadow_projection_read_header(0,h) && !memcmp(h,header,sizeof(h)) && checked_reads==1);
  render_fast_queue_ready=1;
  header[1]=0xabcdef;
  memcpy(queue[0],header,sizeof(header));
  assert(shadow_projection_read_header(0,h) && !memcmp(h,header,sizeof(h)));
  header[3]=8;
  memcpy(queue[SA_QUEUE_CAP-1],header,sizeof(header));
  assert(shadow_projection_read_header(SA_QUEUE_CAP-1,h) && h[3]==8);
  assert(!shadow_projection_read_header(SA_QUEUE_CAP,h));
  assert(!shadow_projection_read_header(UINT32_MAX,h) && checked_reads==1);
  render_fast_queue_ready=0;
}
int main(void){
  uint32_t s[14]={0};
  SpiderShadowInventory r={0};
  const uint32_t owner=0x11000,mesh=0x12000,material=0x13000,matrix=0x14000,stream=0x15000;
  check_mesh_reads();
  shadow_mesh_arm();assert(!shadow_mesh_installed);
  shadow_mesh_installed=1;shadow_mesh_thread=1;
  s[2]=owner;s[4]=0;s[9]=0x475d83;s[10]=mesh;s[11]=material;s[12]=matrix;
  memory[owner-0x10000+0x1f]=2;
  put(mesh,3u<<16);put(mesh+4,2u<<16);
  put(material,stream);put(stream+12,0);put(stream+28,16);put(stream+44,2);
  put(matrix+48,0x3f800000);
  flip_count=58;shadow_actor_mesh_observe(s);assert(!shadow_mesh_count);
  flip_count=59;shadow_actor_mesh_observe(s);
  assert(shadow_mesh_count==1 && shadow_mesh_actors[0].valid_stream==1);
  assert(shadow_mesh_actors[0].vertices==3 && shadow_mesh_actors[0].faces==2);
  assert(shadow_mesh_actors[0].plain==1 && shadow_mesh_actors[0].derived==1 && shadow_mesh_actors[0].reference==1);
  assert(shadow_mesh_actors[0].finite_matrix==1 && shadow_mesh_actors[0].origin_min[0]==1.0f);
  shadow_actor_mesh_observe(s);assert(shadow_mesh_actors[0].duplicate==1);
  s[4]=1;s[9]=0x475d9a;s[11]=matrix;s[13]=material;
  shadow_actor_mesh_observe(s);assert(shadow_mesh_actors[0].valid_stream==2 && shadow_mesh_actors[0].plain==4);
  s[4]=2;s[9]=0x475d83;s[11]=material;s[12]=matrix;put(material+12,0x100);
  shadow_actor_mesh_observe(s);assert(shadow_mesh_actors[0].refused==1);
  r.count=1;r.samples[0].owner=owner;r.samples[0].resource=2;
  shadow_mesh_report(59,&r);shadow_mesh_report(60,&r);
  flip_count=119;s[4]=0;s[9]=0x475d9a;s[11]=matrix;s[13]=material;
  shadow_actor_mesh_observe(s);assert(shadow_mesh_actors[0].calls==1 && shadow_mesh_flip==119);
  shadow_projection_mode=1;
  shadow_projection_submit(owner,0,1); /* rejects wrong vtable */
  shadow_projection_draw(119,1,7,3);assert(shadow_projection_draw_miss==1);
  shadow_projection_queue[1]=(SAQueueEntry){owner,7,3,1,119};
  shadow_projection_draw(119,1,7,3);
  assert(shadow_projection_quad_count==1 && shadow_projection_quads[0].drawn==1);
  shadow_projection_draw(179,1,7,3);assert(shadow_projection_draw_miss==1);
  /* Newly authenticated whole-body route: non-casters must not occupy
   * the actor pool, and the draw's ESI owner—not EBP—must be used. */
  shadow_projection_mode=2;shadow_mesh_direct_installed=1;
  flip_count=180;s[1]=owner;s[2]=0;s[9]=0x474729;s[11]=material;s[12]=matrix;
  shadow_actor_mesh_observe(s);assert(shadow_mesh_count==0 && shadow_mesh_skip_count==1);
  shadow_actor_mesh_observe(s);assert(shadow_mesh_skip_count==1);
  /* A compact world record accidentally carrying a nonzero value at
   * +0xcc and bit 3 at +0x46 is not an authenticated receiver owner. */
  flip_count=181;put(owner,0x53bbd0);memory[owner-0x10000+0x46]=8;
  put(owner+0xcc,0x17000);put(material+12,0);
  shadow_actor_mesh_observe(s);
  assert(shadow_mesh_count==0 && shadow_mesh_skip_count==1);
  flip_count=182;put(owner,0x53bc5c);put(owner+0x38,8);
  shadow_actor_mesh_observe(s);
  assert(shadow_mesh_count==1 && shadow_mesh_actors[0].owner==owner);
  assert(shadow_mesh_actors[0].direct==1 && shadow_mesh_actors[0].expected==1);
  assert(shadow_mesh_actors[0].vtable==0x53bc5c && shadow_mesh_actors[0].type==8);
  assert(shadow_mesh_actors[0].receivers[0]==0x17000 && shadow_mesh_actors[0].valid_stream==1);
  /* Black Cat has an independent native receiver at +0x33c. No new
   * generic receiver is allocated or used even when +0xcc is nonzero. */
  flip_count=183;shadow_blackcat_native_verified=1;
  s[2]=owner;s[4]=0;s[9]=0x475d83;
  put(owner,0x53b448);put(owner+0x38,0x13f);
  put(owner+0x33c,0x18000);put(owner+0xcc,0x17000);
  shadow_actor_mesh_observe(s);
  assert(shadow_mesh_count==1 && shadow_mesh_actors[0].vtable==0x53b448);
  assert(shadow_mesh_actors[0].receivers[0]==0x18000 && !shadow_mesh_actors[0].receivers[1]);
  flip_count=184;put(owner+0x33c,0);
  shadow_actor_mesh_observe(s);assert(!shadow_mesh_count);
  flip_count=185;shadow_blackcat_native_verified=0;put(owner+0x33c,0x18000);
  shadow_actor_mesh_observe(s);assert(!shadow_mesh_count);
  /* Silent visual capture still decodes actual triangles, despite
   * not collecting diagnostic vertex classification counts. */
  debug_log_enabled=0;flip_count=186;put(owner,0x53bc5c);put(owner+0x38,8);
  put(owner+0xcc,0x17000);
  s[1]=owner;s[9]=0x474729;s[11]=material;s[12]=matrix;
  put(mesh+4,1u<<16);put(material,stream);put(material+4,0x16000);
  put(material+12,0);put(material+16,3);
  put(stream,0);put(stream+4,0);put(stream+8,0);put(stream+12,0);
  put(stream+16,0x3f800000);put(stream+20,0);put(stream+24,0);put(stream+28,0);
  put(stream+32,0);put(stream+36,0);put(stream+40,0x3f800000);put(stream+44,0);
  put(matrix,0x3f800000);put(matrix+20,0x3f800000);put(matrix+40,0x3f800000);put(matrix+60,0x3f800000);
  put(0x16000+12,0x00010000);put(0x16000+16,0x00020002);
  material_read_calls=0;shadow_actor_mesh_observe(s);
  assert(material_read_calls==1);
  assert(shadow_mesh_count==1 && shadow_mesh_actors[0].valid_stream==1);
  assert(shadow_mesh_actors[0].plain==0 && shadow_projection_mesh[0].parts==1);
  assert(shadow_projection_mesh[0].nv==3 && shadow_projection_mesh[0].nt==1);
  /* Only diagnostic work may be skipped on non-reporting visual frames. */
  debug_log_enabled=1;flip_count=238;shadow_actor_mesh_observe(s);
  assert(shadow_mesh_actors[0].plain==0 && shadow_mesh_actors[0].origin_min[0]==0.f);
  assert(shadow_mesh_actors[0].finite_matrix==1 && shadow_projection_mesh[0].nt==1);
  SA3 before[3];memcpy(before,shadow_projection_mesh[0].vertices,sizeof(before));
  flip_count=239;shadow_actor_mesh_observe(s);
  assert(shadow_mesh_actors[0].plain==3 && shadow_mesh_actors[0].origin_min[0]==1.f);
  assert(shadow_projection_mesh[0].nt==1 && !memcmp(before,shadow_projection_mesh[0].vertices,sizeof(before)));
  flip_count=240;put(matrix,0x7f800000);shadow_actor_mesh_observe(s);
  assert(!shadow_mesh_actors[0].finite_matrix && shadow_projection_mesh[0].failed);
  flip_count=241;put(matrix,0x3f800000);put(stream+12,16);shadow_actor_mesh_observe(s);
  assert(shadow_projection_mesh[0].failed && shadow_projection_mesh[0].flags_refused);
  /* Exact adjacency uses one fewer checked call, even when the prepared
   * UV count exceeds the physical vertex count. */
  put(stream+12,0);put(material+16,4);
  checked_reads=0;flip_count=242;shadow_actor_mesh_observe(s);
  unsigned split_reads=checked_reads;
  assert(!shadow_projection_joined_reads && shadow_projection_mesh[0].nt==1);
  SATri triangle=shadow_projection_mesh[0].triangles[0];
  memcpy(memory+0x5030,memory+0x6000,56);
  put(material+4,stream+48);
  checked_reads=0;flip_count=243;shadow_actor_mesh_observe(s);
  assert(checked_reads+1==split_reads && shadow_projection_joined_reads==1);
  assert(shadow_projection_mesh[0].nt==1 &&
         !memcmp(before,shadow_projection_mesh[0].vertices,sizeof(before)) &&
         !memcmp(&triangle,shadow_projection_mesh[0].triangles,sizeof(triangle)));
  /* Changes to the same addresses must be visible every call. */
  put(stream+48+52,2);
  flip_count=244;shadow_actor_mesh_observe(s);
  assert(shadow_projection_joined_reads==2 && !shadow_projection_mesh[0].nt &&
         shadow_projection_mesh[0].disabled==1);
  put(stream+48+52,0);put(stream+16,0x40000000);
  reject_joined=1;checked_reads=0;flip_count=245;shadow_actor_mesh_observe(s);
  assert(checked_reads==split_reads+1 && shadow_projection_joined_reads==2);
  assert(shadow_projection_mesh[0].nt==1 && shadow_projection_mesh[0].vertices[1].x==3.f);
  reject_joined=0;
  /* An unreadable adjacent face fails closed, even after a valid draw. */
  put(material,0x1ffd0);put(material+4,0x20000);
  flip_count=246;shadow_actor_mesh_observe(s);
  assert(shadow_projection_mesh[0].failed && !shadow_projection_mesh[0].nt);
  const unsigned char *joined=NULL;
  checked_reads=0;
  assert(!shadow_projection_read_prepared(UINT32_MAX-31u,3u,16u,1u,&joined));
  assert(!shadow_projection_read_prepared(stream,SA_PART_VERT_CAP+1,0,1u,&joined));
  assert(checked_reads==0 && !joined);
  assert(shadow_projection_read_prepared(stream,3u,stream+48,SA_TRI_CAP/2u+1,&joined));
  assert(!joined && checked_reads==1);
  puts("shadow actor mesh dispatch: OK");
}
