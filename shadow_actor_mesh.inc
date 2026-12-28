/* Development-only exact body-part dispatch observer. Does not replace a
 * single polygon, alter interpolation, or emit model data. Both native
 * calls are retained, including their original arguments and return PC. */
enum { SHADOW_MESH_ACTORS=32, SHADOW_MESH_MAX_VERTS=1024 };
typedef struct {
  uint32_t owner,resource;
  uint64_t parts;
  unsigned calls,path[2],vertices,faces,plain,derived,reference,refused,duplicate;
  unsigned finite_matrix,valid_stream;
  float origin_min[3],origin_max[3];
} ShadowMeshActor;
static ShadowMeshActor shadow_mesh_actors[SHADOW_MESH_ACTORS];
static LONG shadow_mesh_flip=-1;
static DWORD shadow_mesh_thread;
static unsigned shadow_mesh_count,shadow_mesh_overflow,shadow_mesh_installed;
#include "shadow_actor_projection.inc"
static unsigned shadow_mesh_finite(uint32_t bits) {return (bits&0x7f800000u)!=0x7f800000u;}
/* pushfl/pushal layout, followed by the unmodified call frame. EBP is
 * the live CBody, EBX the logical part (actual LOD mesh is argument 1). */
static void __cdecl shadow_actor_mesh_observe(const uint32_t *s)
  __asm__("shadow_actor_mesh_observe") __attribute__((used,noinline));
static void __cdecl shadow_actor_mesh_observe(const uint32_t *s) {
  uint32_t owner=s[2],part=s[4],mesh=s[10],material,matrix,m[16],flags=0,stream=0;
  unsigned path,i,vertices,faces;
  unsigned char body[0x20],head[28],records[SHADOW_MESH_MAX_VERTS*16u];
  ShadowMeshActor *a;
  LONG flip;
  if(!shadow_mesh_installed || (shadow_projection_mode!=2u && shadow_actor_inventory_count>=120u))return;
  flip=InterlockedCompareExchange(&flip_count,0,0);
  if(flip<0 || (shadow_projection_mode!=2u && flip%60!=59) || GetCurrentThreadId()!=shadow_mesh_thread)return;
  if(s[9]==0x475d83u){path=0;material=s[11];matrix=s[12];}
  else if(s[9]==0x475d9au){path=1;material=s[13];matrix=s[11];}
  else return;
  if(part>=64u || !spider_shadow_addr(owner,sizeof(body)) ||
     !shadow_trace_read(owner,body,sizeof(body)))return;
  if(shadow_mesh_flip!=flip){
    shadow_mesh_flip=flip;shadow_mesh_count=shadow_mesh_overflow=0;
    memset(shadow_mesh_actors,0,sizeof(shadow_mesh_actors));
    shadow_projection_new_frame();
  }
  for(i=0;i<shadow_mesh_count && shadow_mesh_actors[i].owner!=owner;++i){}
  if(i==shadow_mesh_count){
    if(i==SHADOW_MESH_ACTORS){++shadow_mesh_overflow;return;}
    a=&shadow_mesh_actors[shadow_mesh_count++];a->owner=owner;a->resource=body[0x1f];
  }else a=&shadow_mesh_actors[i];
  ++a->calls;++a->path[path];
  if(a->parts&(UINT64_C(1)<<part)){++a->duplicate;return;}
  a->parts|=UINT64_C(1)<<part;
  if(!spider_shadow_addr(mesh,sizeof(head)) ||
     !shadow_trace_read(mesh,head,sizeof(head)) ||
     !shadow_trace_read(matrix,m,sizeof(m))){++a->refused;return;}
  vertices=(unsigned)head[2]|((unsigned)head[3]<<8);
  faces=(unsigned)head[6]|((unsigned)head[7]<<8);
  if((head[0]&0x20u) || !vertices || vertices>SHADOW_MESH_MAX_VERTS || !faces){
    ++a->refused;return;
  }
  for(i=0;i<16u && shadow_mesh_finite(m[i]);++i){}
  if(i==16u){
    float origin[3];memcpy(origin,m+12,12);
    for(i=0;i<3u;++i){
      if(!a->finite_matrix || origin[i]<a->origin_min[i])a->origin_min[i]=origin[i];
      if(!a->finite_matrix || origin[i]>a->origin_max[i])a->origin_max[i]=origin[i];
    }
    ++a->finite_matrix;
  }
  if(path==0u){
    /* 476d35/476db9/476dbc/4771ea: prepared 16-byte vertex
     * stream, with reference/derived records handled by the renderer. */
    if(!spider_shadow_addr(material,16) ||
       !shadow_trace_read(material+12u,&flags,4) || (flags&0x110u) ||
       !shadow_trace_read(material,&stream,4) ||
       !spider_shadow_addr(stream,vertices*16u) ||
       !shadow_trace_read(stream,records,vertices*16u)){++a->refused;return;}
    for(i=0;i<vertices;++i){
      uint32_t f=spider_shadow_u32(records+i*16u+12u);
      if(f&2u)++a->reference;
      else if(f&16u)++a->derived;
      else ++a->plain;
    }
  }else{
    /* 478600/47861c/4786e7: packed signed XYZ, eight-byte stride. */
    if(!spider_shadow_addr(mesh+28u,vertices*8u) ||
       !shadow_trace_read(mesh+28u,records,vertices*8u)){++a->refused;return;}
    a->plain+=vertices;
  }
  ++a->valid_stream;a->vertices+=vertices;a->faces+=faces;
  shadow_projection_part((unsigned)(a-shadow_mesh_actors),path,material,m,records,vertices,faces);
}
#if defined(__i386__)
/* Preserve all integer registers/flags; the original call has an empty
 * x87 expression stack and the observer follows the Win32 cdecl ABI.
 * Tail transfer leaves the native return address and arguments intact. */
static void __attribute__((naked,noinline,used)) shadow_mesh_path0(void){
  __asm__ volatile("pushfl\n\tpushal\n\tpushl %esp\n\tcall shadow_actor_mesh_observe\n\taddl $4,%esp\n\tpopal\n\tpopfl\n\tpushl $0x476d00\n\tret");
}
static void __attribute__((naked,noinline,used)) shadow_mesh_path1(void){
  __asm__ volatile("pushfl\n\tpushal\n\tpushl %esp\n\tcall shadow_actor_mesh_observe\n\taddl $4,%esp\n\tpopal\n\tpopfl\n\tpushl $0x478180\n\tret");
}
static int shadow_mesh_install(void){
  static const BYTE context[]={0x8b,0x4c,0x24,0x28,0x8d,0x84,0x24,0x04,0x02,0x00,0x00,0x6a,0x00,0x50,0x56,0x51,0xe8,0x7d,0x0f,0x00,0x00,0xeb,0x15,0x8b,0x44,0x24,0x28,0x56,0x8d,0x94,0x24,0x08,0x02,0x00,0x00,0x6a,0x00,0x52,0x50,0xe8,0xe6,0x23,0x00,0x00,0x83,0xc4,0x10};
  static const BYTE body[]={0x81,0xec,0xd4,0x04,0x00,0x00,0x53,0x55,0x8b,0xac,0x24,0xe0,0x04,0x00,0x00};
  static const BYTE p0[]={0x8b,0x44,0x24,0x04,0x81,0xec,0x10,0x01,0x00,0x00};
  static const BYTE p1[]={0x81,0xec,0x18,0x01,0x00,0x00,0x53,0x55,0x56,0x8b,0xb4,0x24,0x28,0x01,0x00,0x00};
  const uintptr_t sites[]={0x475d7eu,0x475d95u};
  const uintptr_t hooks[]={(uintptr_t)shadow_mesh_path0,(uintptr_t)shadow_mesh_path1};
  DWORD old,ignored;unsigned i;int ok;
  if(!shadow_trace_signature(0x474c10u,body,sizeof(body)) ||
     !shadow_trace_signature(0x475d6eu,context,23u) ||
     !shadow_trace_signature(0x475d85u,context+23u,sizeof(context)-23u) ||
     !shadow_trace_signature(0x476d00u,p0,sizeof(p0)) ||
     !shadow_trace_signature(0x478180u,p1,sizeof(p1)))return 0;
  if(!VirtualProtect((void*)sites[0],sites[1]+5u-sites[0],PAGE_EXECUTE_READWRITE,&old))return 0;
  for(i=0;i<2u;++i){
    uint32_t rel=(uint32_t)(hooks[i]-sites[i]-5u);
    memcpy((void*)(sites[i]+1u),&rel,sizeof(rel));
  }
  ok=FlushInstructionCache(GetCurrentProcess(),(void*)sites[0],sites[1]+5u-sites[0])!=0;
  if(!ok){
    memcpy((void*)sites[0],context+16,5);memcpy((void*)sites[1],context+39,5);
    FlushInstructionCache(GetCurrentProcess(),(void*)sites[0],sites[1]+5u-sites[0]);
  }
  if(!VirtualProtect((void*)sites[0],sites[1]+5u-sites[0],old,&ignored))
    log_line("SHADOW-MESH: code page protection restore warning");
  return ok;
}
#endif
static void shadow_mesh_arm(void){
  char mode[8];
  DWORD n=GetEnvironmentVariableA("SPIDERMAN2K1FIX_SHADOW_GEOMETRY_TRACE",mode,sizeof(mode));
  unsigned geometry=(n==1u && mode[0]=='1');
  n=GetEnvironmentVariableA("SPIDERMAN2K1FIX_SHADOW_PROJECTION_TRACE",mode,sizeof(mode));
  shadow_projection_mode=(n==1u && mode[0]=='1');
  n=GetEnvironmentVariableA("SPIDERMAN2K1FIX_SHADOW_SILHOUETTES",mode,sizeof(mode));
  if(n==1u && mode[0]=='1')shadow_projection_mode=2u;
  if(!geometry && !shadow_projection_mode)return;
#if defined(__i386__)
  if(shadow_projection_mode && !shadow_projection_preflight()){
    shadow_projection_mode=0;
    log_line("SHADOW-PROJECTION: decoder signature refused; original rendering preserved");
    if(!geometry)return;
  }

  shadow_mesh_thread=GetCurrentThreadId();
  shadow_mesh_installed=(unsigned)shadow_mesh_install();
#endif
  log_line(shadow_mesh_installed?"SHADOW-MESH: exact native part dispatch observer armed; original calls retained":
    "SHADOW-MESH: preflight refused; native render preserved");
#if defined(__i386__)
  if(shadow_projection_mode && shadow_mesh_installed)SpiderFOV_SetWorldQuadObserver(shadow_projection_submit);
  if(shadow_projection_mode==2u && (!shadow_mesh_installed || !SpiderFOV_WorldQuadObserverReady() || !shadow_visual_install())){
    shadow_projection_mode=1u;
    log_line("SHADOW-VISUAL: preflight refused; original rendering preserved");
  }
#endif
  if(shadow_projection_mode==1u)log_line("SHADOW-PROJECTION: runtime triangle decoding and receiver-plane mask diagnostic; no render changes");
  if(shadow_projection_mode==2u)log_line("SHADOW-VISUAL: opt-in continuous runtime silhouettes; native receiver copies only");
}
static void shadow_mesh_report(LONG flip,const SpiderShadowInventory *r){
  unsigned i,j;
  char line[420];
  if(!shadow_mesh_installed)return;
  snprintf(line,sizeof(line),"SHADOW-MESH: flip=%ld matched-frame=%u captured-owners=%u overflow=%u; dispatch not visibility",
    (long)flip,shadow_mesh_flip==flip,shadow_mesh_flip==flip?shadow_mesh_count:0,
    shadow_mesh_flip==flip?shadow_mesh_overflow:0);
  log_line(line);
  if(shadow_projection_mode){
    snprintf(line,sizeof(line),"SHADOW-PROJECTION-QUEUE: flip=%ld matching-epoch=%u quads=%u unmatched-draws=%u",
      (long)flip,shadow_projection_queue_flip==flip,shadow_projection_queue_flip==flip?shadow_projection_quad_count:0,
      shadow_projection_queue_flip==flip?shadow_projection_draw_miss:0);log_line(line);
  }
  if(shadow_mesh_flip!=flip)return;
  for(i=0;i<r->count;++i){
    const SpiderShadowReceiverSample *s=&r->samples[i];
    const ShadowMeshActor *a=NULL;
    for(j=0;j<shadow_mesh_count;++j)if(shadow_mesh_actors[j].owner==s->owner &&
      shadow_mesh_actors[j].resource==s->resource){a=&shadow_mesh_actors[j];break;}
    if(!a){
      snprintf(line,sizeof(line),"SHADOW-MESH-OWNER: owner=%08lX kind=%u resource=%u no matching dispatch",
        (unsigned long)s->owner,s->kind,s->resource);log_line(line);continue;
    }
    snprintf(line,sizeof(line),"SHADOW-MESH-OWNER: owner=%08lX kind=%u resource=%u calls=%u paths=%u/%u parts=%016llX candidate=%u stream=%u matrix=%u vertices=%u faces=%u plain/derived/ref=%u/%u/%u refused=%u duplicate=%u matrix-origin-bounds=(%.4g,%.4g,%.4g)..(%.4g,%.4g,%.4g)",
      (unsigned long)a->owner,s->kind,a->resource,a->calls,a->path[0],a->path[1],
      (unsigned long long)a->parts,s->parts,a->valid_stream,a->finite_matrix,a->vertices,a->faces,
      a->plain,a->derived,a->reference,a->refused,a->duplicate,
      a->origin_min[0],a->origin_min[1],a->origin_min[2],a->origin_max[0],a->origin_max[1],a->origin_max[2]);
    log_line(line);
    if(shadow_projection_mode!=2u)shadow_projection_report(flip,s,a,(unsigned)(a-shadow_mesh_actors));
  }
}
