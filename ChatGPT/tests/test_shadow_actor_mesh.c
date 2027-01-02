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
static unsigned pause_visible,pause_gate1,pause_gate2;
static uint32_t pause_resource=1,pause_tick=12709;
static uint16_t pause_parts;
#define SA_PAUSE_TEST_INPUT
static int shadow_pause_sample(LONG flip,uint32_t *resource,uint32_t *tick){
  (void)flip;
  if(!pause_visible || pause_gate1!=1u || pause_gate2 || !pause_resource)return 0;
  *resource=pause_resource;*tick=pause_tick;return 1;
}
static int shadow_trace_read(uintptr_t p,void *out,size_t bytes){
  ++checked_reads;
  if(pause_parts && p==0x6b2440u+68u*2u+0x38u && bytes==sizeof(pause_parts)){
    memcpy(out,&pause_parts,bytes);return 1;
  }
  if(p>=SPIDER_MENUBG43_RECORD_BASE && p-SPIDER_MENUBG43_RECORD_BASE<sizeof(queue) &&
     bytes<=sizeof(queue)-(p-SPIDER_MENUBG43_RECORD_BASE)){
    memcpy(out,(const void*)p,bytes);return 1;
  }
  if(p<0x10000u || p-0x10000u>sizeof(memory) || bytes>sizeof(memory)-(p-0x10000u))return 0;
  if(reject_joined && p==0x15000 && bytes==3*16+56){
    memset(out,0xff,bytes-1);return 0;
  }
  if(p>=0x13000u && p<0x13014u)++material_read_calls;
  memcpy(out,memory+(p-0x10000u),bytes);return 1;
}
#include "../../shadow_actor_mesh.inc"
static void put(uint32_t p,uint32_t x){memcpy(memory+(p-0x10000u),&x,4);}
/* Compare the complete state, including partial writes on failure. Two
 * owners start with the same preceding part and a live exported vertex. */
static SAGeometry *check_part(uint32_t stream,const unsigned char *faces,unsigned nf,
    unsigned prepared,unsigned base,unsigned nt,float x){
  float matrix[16]={1,0,0,0,0,1,0,0,0,0,1,0,x,0,0,1};
  uint32_t m[16];memcpy(m,matrix,sizeof(m));
  for(unsigned i=0;i<2;++i){
    SAGeometry *g=&shadow_projection_mesh[i];
    memset(g,0,sizeof(*g));g->nv=base;g->nt=nt;g->parts=1;
    g->exports[0]=(SA3){x+10.f,2.f,3.f};g->ne=1;
    shadow_s4=i;
    shadow_projection_part(i,0,stream,prepared,m,faces,4,nf);
  }
  assert(!memcmp(&shadow_projection_mesh[0],&shadow_projection_mesh[1],sizeof(SAGeometry)));
  return &shadow_projection_mesh[1];
}
static void check_topology(void){
  const uint32_t stream=0x25000u;
  unsigned char f[(SA_TOPOLOGY_FACES+1u)*56u]={0};
  uint16_t q[]={4,1,2,3,0x8004,1,2,2};
  uint32_t ref=2,export_flag=1;
  shadow_projection_mode=2;
  memset(shadow_projection_records,0,64);
  memcpy(shadow_projection_records+12,&ref,4);
  memcpy(shadow_projection_records+28,&export_flag,4);
  memcpy(f+12,q,8);memcpy(f+56+12,q+4,8);f[112+52]=2;
  SAGeometry *g=check_part(stream,f,3,5,3,2,1.f);
  assert(g->nt==5 && g->disabled==1 && g->degenerate==1 && shadow_topology_misses==1);
  f[20]=55; /* unrelated data */
  g=check_part(stream,f,3,5,3,8,2.f);
  assert(shadow_topology_hits==1 && g->nt==11 && g->vertices[3].x==12.f &&
         g->exports[1].x==2.f && g->refs==1 && g->triangles[8].a==3);
  /* Neither a previously valid entry nor the same address can authorize
   * a new invalid vertex, alias source, disabled face or seam reference. */
  shadow_projection_records[14]=1;
  assert(check_part(stream,f,3,5,3,2,2.f)->flags_refused==1);
  shadow_projection_records[14]=0;
  f[4]=4;assert(check_part(stream,f,3,5,3,2,2.f)->face_refused==1);
  f[4]=3;assert(check_part(stream,f,3,5,3,2,2.f)->triangles[2].a==6);
  f[52]=2;assert(check_part(stream,f,3,5,3,2,2.f)->face_refused==1);
  f[52]=0;f[56+16]=9;assert(check_part(stream,f,3,5,3,2,2.f)->face_refused==1);
  f[56+16]=2;f[12]=5;assert(check_part(stream,f,3,5,3,2,2.f)->face_refused==1);
  f[12]=4;assert(check_part(stream,f,3,4,3,2,2.f)->face_refused==1);
  assert(check_part(stream,f,3,5,4,2,2.f)->triangles[2].a==7);
  g=check_part(stream,f,3,5,4,SA_TRI_CAP-1u,2.f);
  assert(g->failed && g->nt==SA_TRI_CAP && shadow_topology_bypass==1);
  g=check_part(stream,f,SA_TOPOLOGY_FACES+1u,5,4,2,2.f);
  assert(!g->failed && g->nt==5 && shadow_topology_bypass==2);
  assert(shadow_topology_changes>=5 && shadow_topology_faces==3);
  /* Force a collision in every way. A replacement must remain local
   * to the selected set, even at the largest cacheable face count. */
  unsigned evictions=shadow_topology_evictions;
  uint32_t addr=stream;
  for(unsigned i=0;i<=SA_TOPOLOGY_WAYS;++i){
    do{addr+=4;}while(shadow_topology_set(addr)!=shadow_topology_set(stream));
    f[4]=(i&1u)?3:0;
    g=check_part(addr,f,SA_TOPOLOGY_FACES,5,4,0,3.f);
    assert(!g->failed && g->triangles[0].a==4u+f[4]);
    unsigned hits=shadow_topology_hits;
    assert(!check_part(addr,f,SA_TOPOLOGY_FACES,5,4,0,4.f)->failed);
    assert(shadow_topology_hits==hits+1u);
  }
  assert(shadow_topology_evictions>evictions);
}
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
static void check_live_head(void){
  /* The x86 runtime can represent both pointers. Host non-PIE builds
   * exercise the same address arithmetic with real low-memory arrays. */
  static uint32_t f[14+0x204/4+16];
  static _Alignas(4096) unsigned char page[4096];
  unsigned char h[28]={0};
  unsigned prior=shadow_projection_mode;
  uint32_t addr=0x11000u;
  f[6]=f[10]=f[24]=addr;f[9]=0x475d83u;
  f[12]=(uint32_t)(uintptr_t)(f+14+0x204/4);
  shadow_projection_mode=2;shadow_s8_headers=0;
  assert(!shadow_mesh_live_head(f,addr));
  put(addr,0x00030000);put(addr+4,0x00050000);
  assert(shadow_mesh_read_head(f,addr,h) && h[2]==3 && h[6]==5);
  shadow_s8_headers=1;
  if((uintptr_t)page<=UINT32_MAX && (uintptr_t)(f+14+0x204/4)<=UINT32_MAX){
    addr=(uint32_t)(uintptr_t)(page+4096-28);
    f[6]=f[10]=f[24]=addr;
    page[4096-26]=6;page[4096-22]=8;
    unsigned reads=checked_reads;
    assert(shadow_mesh_live_head(f,addr));
    assert(shadow_mesh_read_head(f,addr,h) && h[2]==6 && h[6]==8);
    page[4096-26]=9;page[4096-22]=12;
    assert(shadow_mesh_read_head(f,addr,h) && h[2]==9 && h[6]==12);
    assert(reads==checked_reads && shadow_s8_local==2);
    for(unsigned i=0;i<4;i++){
      unsigned idx=(unsigned[]){6,10,12,24}[i];
      f[idx]+=4u;assert(!shadow_mesh_live_head(f,addr));f[idx]-=4u;
    }
    f[9]=0x474729;assert(!shadow_mesh_live_head(f,addr));
    f[9]=0x475d9a;assert(!shadow_mesh_live_head(f,addr));
    f[9]=0x475d83;shadow_projection_mode=1;assert(!shadow_mesh_live_head(f,addr));
    shadow_projection_mode=2;
    for(unsigned i=0;i<4;i++){
      uint32_t bad=(uint32_t[]){addr+4u,addr-1u,0xfffcu,0xfffffffcu}[i];
      f[6]=f[10]=f[24]=bad;assert(!shadow_mesh_live_head(f,bad));
    }
  }
  shadow_projection_mode=prior;shadow_s8_headers=0;
}
static void check_material_guards(void){
  uint32_t f[14]={0};
  for(unsigned direct=0;direct<2u;direct++){
    unsigned reg=direct?6u:1u;
    f[9]=direct?0x474729u:0x475d83u;
    f[11]=f[reg]=0x11fecu; /* last five DWORDs fit exactly */
    shadow_s6_verified=direct?1u:2u;
    assert(!shadow_mesh_local_header(f,f[11]));
    shadow_s6_verified=direct?2u:1u;
    assert(shadow_mesh_local_header(f,f[11]));
    f[reg]+=4u;
    assert(!shadow_mesh_local_header(f,f[11]));
    assert(!shadow_mesh_local_header(f,f[reg]));
    f[11]=f[reg]; /* the flags fit, but the fifth DWORD crosses a page */
    assert(!shadow_mesh_local_header(f,f[11]));
    f[11]=f[reg]=0x11002u;
    assert(!shadow_mesh_local_header(f,f[11]));
    f[11]=f[reg]=0xfffffff0u;
    assert(!shadow_mesh_local_header(f,f[11]));
    f[11]=f[reg]=0x11000u;
    f[9]=direct?0x47473cu:0x475d9au; /* packed renderer */
    assert(!shadow_mesh_local_header(f,f[11]));
  }
  shadow_s6_verified=0;
}
/* The second part consumes a vertex exported by the first. Reusing the
 * first part must restore its decoder state before a changed second part. */
static uint32_t pause_draw[2][14];
static unsigned pause_frame(void){
  unsigned hits=shadow_pause_hits,reads=shadow_projection_joined_reads;
  ++flip_count;
  shadow_actor_mesh_observe(pause_draw[0]);shadow_actor_mesh_observe(pause_draw[1]);
  const SAGeometry *g=&shadow_projection_mesh[0];
  assert(shadow_mesh_count==1 && shadow_mesh_actors[0].valid_stream==2 &&
         shadow_mesh_actors[0].finite_matrix==2 && !shadow_mesh_actors[0].refused);
  assert(!g->failed && g->parts==2 && g->nv==6 && g->nt==2 &&
         g->ne==1 && g->refs==1 && g->degenerate==2);
  assert(!memcmp(&g->vertices[0],&g->vertices[3],sizeof(SA3)));
  assert(g->triangles[0].a==0 && g->triangles[1].a==3);
  hits=shadow_pause_hits-hits;
  assert(hits<=2 && shadow_projection_joined_reads-reads==2-hits);
  return hits;
}
static void check_pause(int logging){
  const uint32_t owner=0x11000,mesh=0x12000,material=0x13000,matrix=0x14000,stream=0x15000;
  memset(memory,0,sizeof(memory));
  put(owner,0x53c550);put(owner+0x38,304);put(owner+0xcc,0x17000);
  memory[0x101f]=2;memory[0x1046]=8;
  put(mesh,3u<<16);put(mesh+4,1u<<16);
  for(unsigned i=0;i<2;++i){
    uint32_t *s=pause_draw[i],v=stream+i*256u;
    s[2]=owner;s[4]=i;s[9]=0x475d83;s[10]=mesh;
    s[11]=material+i*256u;s[12]=matrix+i*256u;
    put(s[11],v);put(s[11]+4,v+48);put(s[11]+16,3);
    for(unsigned j=0;j<4;++j)put(s[12]+20u*j,0x3f800000);
    put(v,0x3f800000);put(v+12,i?2:1);
    put(v+20,0x3f800000);put(v+40,0x3f800000);
    put(v+48+12,0x00010000);put(v+48+16,0x00020002);
  }
  shadow_s4=shadow_s7_pause=1;shadow_projection_mode=2;debug_log_enabled=logging;
  pause_parts=2;pause_visible=pause_gate1=1;pause_gate2=0;
  flip_count=logging?477:357;
  assert(!pause_frame());
  static SAGeometry before;
  before=shadow_projection_mesh[0];
  assert(pause_frame()==2);
  assert(!memcmp(&before,&shadow_projection_mesh[0],sizeof(before)));
  assert(shadow_mesh_actors[0].reference==1 && shadow_mesh_actors[0].plain==5);
  put(matrix+256+48,0x40000000);
  assert(pause_frame()==1 && shadow_projection_mesh[0].vertices[4].x==2.f);
  put(matrix+48,0x3f800000);
  assert(!pause_frame() && shadow_projection_mesh[0].vertices[3].x==2.f);
  assert(pause_frame()==2);
  put(material+16,4);assert(!pause_frame());
  put(owner+8,4096);assert(!pause_frame());
  put(owner+0xcc,0x18000);assert(!pause_frame());
  pause_parts=1;assert(!pause_frame());pause_parts=2;assert(!pause_frame());
  pause_draw[0][4]=1;pause_draw[1][4]=0;assert(!pause_frame());
  pause_draw[0][4]=0;pause_draw[1][4]=1;assert(!pause_frame());
  /* Neither a missing tail nor a newly refused tail may seed the next pose. */
  ++flip_count;shadow_actor_mesh_observe(pause_draw[0]);
  assert(shadow_projection_mesh[0].parts==1 && !pause_frame());
  put(material+256+12,0x10);
  ++flip_count;shadow_actor_mesh_observe(pause_draw[0]);shadow_actor_mesh_observe(pause_draw[1]);
  assert(shadow_mesh_actors[0].refused==1 && shadow_projection_mesh[0].parts==1);
  put(material+256+12,0);assert(!pause_frame());assert(pause_frame()==2);
  ++pause_tick;assert(!pause_frame());
  ++pause_resource;assert(!pause_frame());
  ++flip_count;assert(!pause_frame());
  assert(pause_frame()==2);
  /* Resume before the previous menu ribbon disappears. A modified
   * stream must be visible immediately, even at the same address. */
  put(stream,0x40000000);pause_gate1=0;
  assert(!pause_frame() && shadow_projection_mesh[0].vertices[3].x==3.f);
  pause_gate1=1;assert(!pause_frame());assert(pause_frame()==2);
  pause_gate2=1;assert(!pause_frame());pause_gate2=0;
  assert(!pause_frame());assert(pause_frame()==2);
  pause_visible=0;assert(!pause_frame());pause_visible=1;
  assert(!pause_frame());assert(pause_frame()==2);
  put(stream,0x40400000);
  unsigned waited=0;
  while(waited<31 && pause_frame()==2)++waited;
  assert(waited<31 && shadow_projection_mesh[0].vertices[3].x==4.f);
  shadow_s7_pause=0;assert(!pause_frame());assert(!pause_frame());
  pause_parts=pause_visible=pause_gate1=0;
}
int main(void){
  uint32_t s[14]={0};
  SpiderShadowInventory r={0};
  const uint32_t owner=0x11000,mesh=0x12000,material=0x13000,matrix=0x14000,stream=0x15000;
  check_mesh_reads();check_material_guards();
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
  SA3 before[3];memcpy(before,shadow_projection_mesh[0].vertices,sizeof(before));
  /* The retail register frame is 32-bit. Exercise the real inline copy
   * too when the host test image fits, e.g. gcc -no-pie on Linux. */
  static _Alignas(4096) uint32_t live[5];
  if((uintptr_t)live<=UINT32_MAX){
    memcpy(live,memory+(material-0x10000u),sizeof(live));
    shadow_s6_verified=2;
    s[11]=s[6]=(uint32_t)(uintptr_t)live;
    flip_count=230;shadow_actor_mesh_observe(s);
    assert(shadow_s6_header_reads[1]==1 && shadow_projection_mesh[0].nt==1);
    assert(!memcmp(before,shadow_projection_mesh[0].vertices,sizeof(before)));
    live[3]=0x10; /* a changed flag at the same address still rejects the part */
    flip_count=231;shadow_actor_mesh_observe(s);
    assert(shadow_s6_header_reads[1]==2 && shadow_mesh_actors[0].refused==1);
    s[11]=material;s[6]=0;material_read_calls=0;
    flip_count=232;shadow_actor_mesh_observe(s);
    assert(material_read_calls==1 && shadow_projection_mesh[0].nt==1);
    shadow_s6_verified=0;
  }
  /* Only diagnostic work may be skipped on non-reporting visual frames. */
  debug_log_enabled=1;flip_count=238;shadow_actor_mesh_observe(s);
  assert(shadow_mesh_actors[0].plain==0 && shadow_mesh_actors[0].origin_min[0]==0.f);
  assert(shadow_mesh_actors[0].finite_matrix==1 && shadow_projection_mesh[0].nt==1);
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
  /* Exercise the cache via both the split and adjacent read paths. */
  shadow_s4=1;flip_count=246;shadow_actor_mesh_observe(s);
  put(stream+16,0x40400000);reject_joined=1;
  flip_count=247;shadow_actor_mesh_observe(s);
  assert(shadow_topology_hits==1 && shadow_projection_mesh[0].vertices[1].x==4.f);
  reject_joined=0;
  /* An unreadable adjacent face fails closed, even after a valid draw. */
  put(material,0x1ffd0);put(material+4,0x20000);
  flip_count=248;shadow_actor_mesh_observe(s);
  assert(shadow_projection_mesh[0].failed && !shadow_projection_mesh[0].nt);
  const unsigned char *joined=NULL;
  checked_reads=0;
  assert(!shadow_projection_read_prepared(UINT32_MAX-31u,3u,16u,1u,&joined));
  assert(!shadow_projection_read_prepared(stream,SA_PART_VERT_CAP+1,0,1u,&joined));
  assert(checked_reads==0 && !joined);
  assert(shadow_projection_read_prepared(stream,3u,stream+48,SA_TRI_CAP/2u+1,&joined));
  assert(!joined && checked_reads==1);
  shadow_topology_hits=shadow_topology_misses=shadow_topology_faces=0;
  check_topology();
  check_pause(0);check_pause(1);check_live_head();
  puts("shadow actor mesh dispatch: OK");
}
