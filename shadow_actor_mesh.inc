/* Development-only exact body-part dispatch observer. Does not replace a
 * single polygon, alter interpolation, or emit model data. Both native
 * calls are retained, including their original arguments and return PC. */
enum { SHADOW_MESH_ACTORS=32, SHADOW_MESH_MAX_VERTS=1024 };
typedef struct {
  uint32_t owner,resource,vtable,receivers[2];
  unsigned direct,expected,excluded,type;
  uint64_t parts;
  unsigned calls,path[2],vertices,faces,plain,derived,reference,refused,duplicate;
  unsigned finite_matrix,valid_stream;
  float origin_min[3],origin_max[3];
} ShadowMeshActor;
static ShadowMeshActor shadow_mesh_actors[SHADOW_MESH_ACTORS];
static LONG shadow_mesh_flip=-1;
static DWORD shadow_mesh_thread;
enum { SHADOW_MESH_SKIP_CAP=256 };
static uint32_t shadow_mesh_skipped[SHADOW_MESH_SKIP_CAP];
static unsigned shadow_mesh_skip_count;
static void shadow_mesh_skip(uint32_t owner){
  if(shadow_mesh_skip_count<SHADOW_MESH_SKIP_CAP)shadow_mesh_skipped[shadow_mesh_skip_count++]=owner;
}
static unsigned shadow_mesh_count,shadow_mesh_overflow,shadow_mesh_installed,shadow_mesh_direct_installed;
static unsigned shadow_s6_verified,shadow_s6_header_reads[3];
static unsigned shadow_s8_headers,shadow_s8_local,shadow_s8_checked;
#include "shadow_actor_projection.inc"
#include "shadow_actor_pause.inc"
static int shadow_mesh_read(uintptr_t p,void *out,size_t bytes){return shadow_trace_read(p,out,bytes);}
static unsigned shadow_mesh_finite(uint32_t bits) {return (bits&0x7f800000u)!=0x7f800000u;}
/* Before the four arguments ESP was s+14 (pushal, flags, return PC,
 * arguments). The authenticated split-body LEAs use +0x204 or +0x208
 * after one push. The unsplit LEAs at 47471c/474730 likewise use
 * +0x78 or +0x7c. Only an exact live stack slot qualifies. */
static inline int shadow_mesh_matrix(const uint32_t *s,uintptr_t matrix,uint32_t out[16]){
  const size_t bytes=16u*sizeof(*out);
  unsigned offset=0;
  if(s[9]==0x475d83u || s[9]==0x475d9au)offset=0x204u;
  else if(shadow_mesh_direct_installed && (s[9]==0x474729u || s[9]==0x47473cu))offset=0x78u;
  if(offset && matrix>=(uintptr_t)s &&
     matrix-(uintptr_t)s==14u*sizeof(*s)+offset && matrix<=UINTPTR_MAX-bytes){
    memcpy(out,(const void*)matrix,bytes);return 1;
  }
  return shadow_trace_read(matrix,out,bytes);
}
/* The prepared renderer just read material+12 on this thread. At its
 * exact dispatch site the saved ESI (split) or ECX (whole) still holds
 * the pointer pushed as argument two. Only copy the five live DWORDs
 * if all of them share that same readable 4 KiB page. This permission
 * never extends to the addresses stored in the material. */
static inline int shadow_mesh_local_header(const uint32_t *s,uint32_t material){
  if(!spider_shadow_addr(material,20u) || (material&4095u)>4096u-20u ||
     s[11]!=material)return 0;
  return ((shadow_s6_verified&1u) && s[9]==0x475d83u && s[1]==material) ||
         ((shadow_s6_verified&2u) && s[9]==0x474729u && s[6]==material);
}
/* Split, prepared parts only. The native LOD selector saves EDI at
 * [esp+28h] and tests the first mesh byte before building the matrix.
 * The split dispatch reloads that slot into ECX, then pushes ECX last.
 * Check the live argument, register, stack layout and page. Read fresh
 * counts, never infer them from a cached pointer or prepared UV aliases. */
static int shadow_mesh_live_head(const uint32_t *s,uint32_t mesh){
  return shadow_s8_headers && shadow_projection_mode==2u &&
    s[9]==0x475d83u && s[6]==mesh && s[10]==mesh &&
    spider_shadow_addr(mesh,28u) && (mesh&4095u)<=4096u-28u &&
    (uintptr_t)s[12]==(uintptr_t)s+14u*sizeof(*s)+0x204u &&
    s[14u+0x28u/4u]==mesh;
}
static int shadow_mesh_read_head(const uint32_t *s,uint32_t mesh,unsigned char head[28]){
  if(!spider_shadow_addr(mesh,28u))return 0;
  if(shadow_mesh_live_head(s,mesh)){
    memcpy(head,(const void*)(uintptr_t)mesh,8u);
    ++shadow_s8_local;return 1;
  }
  ++shadow_s8_checked;
  return shadow_trace_read(mesh,head,28u);
}
/* pushfl/pushal layout, followed by the unmodified call frame. EBP is
 * the live CBody, EBX the logical part (actual LOD mesh is argument 1). */
static void __cdecl shadow_actor_mesh_observe(const uint32_t *s)
  __asm__("shadow_actor_mesh_observe") __attribute__((used,noinline));
static void shadow_actor_mesh_observe_impl(const uint32_t *s) {
  uint32_t owner=s[2],part=s[4],mesh=s[10],material,matrix,m[16],flags=0,stream=0,face_stream=0,prepared_nv=0;
  unsigned path,i,vertices,faces,direct=0;
  unsigned char body[0xd0],head[28],*records=shadow_projection_records;
  const unsigned char *joined_faces=NULL;
  ShadowMeshActor *a;
  LONG flip;
  if(!shadow_mesh_installed || (shadow_projection_mode!=2u && shadow_actor_inventory_count>=120u))return;
  flip=InterlockedCompareExchange(&flip_count,0,0);
  if(flip<0 || (shadow_projection_mode!=2u && flip%60!=59) || GetCurrentThreadId()!=shadow_mesh_thread)return;
  if(s[9]==0x475d83u){path=0;material=s[11];matrix=s[12];}
  else if(s[9]==0x475d9au){path=1;material=s[13];matrix=s[11];}
  else if(s[9]==0x474729u && shadow_mesh_direct_installed){path=0;material=s[11];matrix=s[12];direct=1;owner=s[1];part=0;}
  else if(s[9]==0x47473cu && shadow_mesh_direct_installed){path=1;material=s[13];matrix=s[11];direct=1;owner=s[1];part=0;}
  else return;
  if(part>=64u || !spider_shadow_addr(owner,0x20u))return;
  if(shadow_mesh_flip!=flip){
    shadow_pause_begin(flip);
    shadow_mesh_flip=flip;shadow_mesh_count=shadow_mesh_overflow=shadow_mesh_skip_count=0;
    memset(shadow_mesh_actors,0,sizeof(shadow_mesh_actors));
    shadow_projection_new_frame();
  }
  for(i=0;i<shadow_mesh_count && shadow_mesh_actors[i].owner!=owner;++i){}
  if(i==shadow_mesh_count){
    /* Keep non-casters out of the bounded actor capture pool. */
    for(unsigned j=0;j<shadow_mesh_skip_count;++j)if(shadow_mesh_skipped[j]==owner)return;
    /* The unsplit renderer also serves compact static-world records.
     * ESI is not universally a CBody. Only the authenticated items
     * class has receiver ownership in this experimental route. */
    if(direct){
      uint32_t cls;
      if(!shadow_trace_read(owner,&cls,sizeof(cls)) || cls!=0x53bc5cu){
        shadow_mesh_skip(owner);return;
      }
    }
    size_t body_size=shadow_projection_mode==2u?sizeof(body):0x20u;
    if(!shadow_trace_read(owner,body,body_size))return;
    if(direct && (body[4]&2u))return; /* authenticated unsplit branch */
    uint32_t vtable=spider_shadow_u32(body),receivers[2]={0};
    if(shadow_projection_mode==2u){
      if(!spider_shadow_resolve_receivers(shadow_mesh_read,owner,body,shadow_blackcat_native_verified,receivers)){
        shadow_mesh_skip(owner);return;
      }
      if(!receivers[0]&&!receivers[1]){
        if(debug_log_enabled && vtable==0x53b448u && flip%120==119){
          char line[180];
          snprintf(line,sizeof(line),"SHADOW-BLACKCAT: no native receiver flip=%ld owner=%08lX flags=%02X resource=%u",(long)flip,(unsigned long)owner,body[0x46],body[0x1f]);
          log_line(line);
        }
        shadow_mesh_skip(owner);return;
      }
    }
    if(i==SHADOW_MESH_ACTORS){++shadow_mesh_overflow;return;}
    a=&shadow_mesh_actors[shadow_mesh_count++];a->owner=owner;a->resource=body[0x1f];
    a->direct=direct;a->vtable=vtable;
    if(shadow_projection_mode==2u)a->type=(unsigned)body[0x38]|((unsigned)body[0x39]<<8);
    if(shadow_projection_mode==2u){
      memcpy(a->receivers,receivers,sizeof(receivers));
      a->expected=direct?1u:spider_shadow_parts(shadow_mesh_read,a->resource);
      if(shadow_pause_active)shadow_pause_owner(i,a,body);
    }
  }else a=&shadow_mesh_actors[i];
  const unsigned owner_index=(unsigned)(a-shadow_mesh_actors);
  ++a->calls;++a->path[path];
  if(a->excluded)return;
  if(a->direct!=direct){++a->refused;return;}
  if(a->parts&(UINT64_C(1)<<part)){++a->duplicate;return;}
  a->parts|=UINT64_C(1)<<part;
  if(!shadow_mesh_read_head(s,mesh,head) ||
     !shadow_mesh_matrix(s,matrix,m)){++a->refused;return;}
  vertices=(unsigned)head[2]|((unsigned)head[3]<<8);
  faces=(unsigned)head[6]|((unsigned)head[7]<<8);
  if((head[0]&0x20u) || !vertices || vertices>SHADOW_MESH_MAX_VERTS || !faces){
    ++a->refused;return;
  }
  /* Match the inventory's report cadence. Validation runs on every part. */
  const unsigned report=debug_log_enabled && (shadow_projection_mode!=2u || flip%120==119);
  for(i=0;i<16u && shadow_mesh_finite(m[i]);++i){}
  if(i==16u){
    if(report){
      float origin[3];memcpy(origin,m+12,12);
      for(i=0;i<3u;++i){
        if(!a->finite_matrix || origin[i]<a->origin_min[i])a->origin_min[i]=origin[i];
        if(!a->finite_matrix || origin[i]>a->origin_max[i])a->origin_max[i]=origin[i];
      }
    }
    ++a->finite_matrix;
  }
  SAPausePose *paused=NULL;
  if(path==0u){
    /* 476d35/476db9/476dbc/4771ea: prepared 16-byte vertex
     * stream, with reference/derived records handled by the renderer. */
    uint32_t header[5];
    size_t material_size=shadow_projection_mode?sizeof(header):16u;
    /* The decoder already reads these five adjacent fields. Fetch
     * them together instead of four separate ReadProcessMemory calls. */
    if(shadow_projection_mode==2u && shadow_s6_verified && shadow_mesh_local_header(s,material)){
      memcpy(header,(const void*)(uintptr_t)material,sizeof(header));
      ++shadow_s6_header_reads[direct];
    }else{
      if(!spider_shadow_addr(material,material_size) ||
         !shadow_trace_read(material,header,material_size)){++a->refused;return;}
      ++shadow_s6_header_reads[2];
    }
    flags=header[3];stream=header[0];
    if(shadow_projection_mode){face_stream=header[1];prepared_nv=header[4];}
    if(shadow_pause_active && a->expected && a->expected<=SA_PAUSE_PARTS &&
       !a->refused && !a->duplicate && !shadow_projection_mesh[owner_index].failed &&
       a->calls<=a->expected && a->calls==shadow_pause_poses[owner_index].filled+1u){
      paused=&shadow_pause_poses[owner_index];
      if(shadow_pause_reuse(paused,a,owner_index,part,mesh,material,header,m,vertices,faces))return;
    }
    if((flags&0x110u) || !shadow_projection_read_prepared(stream,vertices,face_stream,
         shadow_projection_mesh[owner_index].failed?0u:faces,&joined_faces)){
      ++a->refused;return;
    }
    /* Raw stream classification is diagnostic only. The actual decoder
     * still validates every flag and reference independently. */
    if(report || paused)for(i=0;i<vertices;++i){
      uint32_t f=spider_shadow_u32(records+i*16u+12u);
      if(f&2u)++a->reference;
      else if(f&16u)++a->derived;
      else ++a->plain;
    }
  }else{
    /* 478600/47861c/4786e7: packed signed XYZ, eight-byte stride. */
    if(!spider_shadow_addr(mesh+28u,vertices*8u) ||
       !shadow_trace_read(mesh+28u,records,vertices*8u)){++a->refused;return;}
    if(report)a->plain+=vertices;
  }
  ++a->valid_stream;a->vertices+=vertices;a->faces+=faces;
  shadow_projection_part(owner_index,path,face_stream,prepared_nv,m,joined_faces,vertices,faces);
  if(paused)shadow_pause_record(paused,a,&shadow_projection_mesh[owner_index]);
}
#if defined(__i386__)
static uint64_t shadow_mesh_capture_ticks;
static unsigned shadow_mesh_capture_samples;
static uint64_t shadow_pause_sample_ticks;
static unsigned shadow_pause_sample_calls;
static LARGE_INTEGER shadow_mesh_capture_frequency;
static unsigned shadow_mesh_capture_us(void){
  return shadow_mesh_capture_samples && shadow_mesh_capture_frequency.QuadPart?
    (unsigned)(1000000.0*(double)shadow_mesh_capture_ticks/
      (double)shadow_mesh_capture_frequency.QuadPart/shadow_mesh_capture_samples):0;
}
#endif
static void __cdecl shadow_actor_mesh_observe(const uint32_t *s) {
#if defined(__i386__)
  LARGE_INTEGER start,end;
  LONG flip=InterlockedCompareExchange(&flip_count,0,0);
  if(debug_log_enabled && shadow_projection_mode==2u && flip%120==119 &&
     (shadow_mesh_capture_frequency.QuadPart || QueryPerformanceFrequency(&shadow_mesh_capture_frequency)) &&
     QueryPerformanceCounter(&start)){
    shadow_actor_mesh_observe_impl(s);
    if(QueryPerformanceCounter(&end) && end.QuadPart>=start.QuadPart){
      shadow_mesh_capture_ticks+=(uint64_t)(end.QuadPart-start.QuadPart);
      ++shadow_mesh_capture_samples;
      if(shadow_pause_active && shadow_mesh_flip==flip){
        shadow_pause_sample_ticks+=(uint64_t)(end.QuadPart-start.QuadPart);
        ++shadow_pause_sample_calls;
      }
    }
    return;
  }
#endif
  shadow_actor_mesh_observe_impl(s);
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
/* Check the load and branch immediately preceding each dispatch window
 * already authenticated by the mesh installers. Do not patch these loads.
 * A mismatch disables only this header shortcut on that path. */
static void shadow_s6_verify_headers(void){
  static const BYTE split[]={0x8b,0x46,0x0c,0xf6,0xc4,0x01,0x75,0x34,0xf6,0xc4,0x40,0x75,0x17};
  static const BYTE whole[]={0x8b,0x41,0x0c,0xf6,0xc4,0x01,0x75,0x2c,0xf6,0xc4,0x40,0x75,0x13};
  shadow_s6_verified=0;
  if(shadow_mesh_installed && shadow_trace_signature(0x475d61u,split,sizeof(split)))
    shadow_s6_verified|=1u;
  if(shadow_mesh_direct_installed && shadow_trace_signature(0x47470bu,whole,sizeof(whole)))
    shadow_s6_verified|=2u;
}
static unsigned shadow_s8_verify_mesh(void){
  static const BYTE primary[]={0x8b,0x3c,0x99,0x89,0x7c,0x24,0x28,0x0f,0x85,0xa7,0,0,0};
  static const BYTE lod[]={0x8b,0x3c,0x81,0x89,0x7c,0x24,0x28,0x0f,0xbf,0x4f,0x18};
  static const BYTE flags[]={0xf6,0x07,0x04,0x75,0x0e};
  static const BYTE entry[]={0x8a,0x08,0x53,0x55,0x56,0xf6,0xc1,0x20};
  return (shadow_s6_verified&1u) &&
    shadow_trace_signature(0x47519au,primary,sizeof(primary)) &&
    shadow_trace_signature(0x475210u,lod,sizeof(lod)) &&
    shadow_trace_signature(0x475276u,flags,sizeof(flags)) &&
    shadow_trace_signature(0x476d0au,entry,sizeof(entry));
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
/* The unsplit body route in the same list renderer supplies ESI (owner),
 * the current whole mesh, and a complete world matrix. 474724/474737
 * invoke the same two target decoders. No shared non-body draw hook. */
static int shadow_mesh_install_direct(void){
  static const BYTE ctx[]={0x8b,0x44,0x24,0x10,0x8d,0x54,0x24,0x78,0x53,0x52,0x51,0x50,0xe8,0xd7,0x25,0x00,0x00,0xeb,0x11,0x8b,0x54,0x24,0x10,0x51,0x8d,0x4c,0x24,0x7c,0x53,0x51,0x52,0xe8,0x44,0x3a,0x00,0x00,0x83,0xc4,0x10};
  static const BYTE branch[]={0xf6,0x46,0x04,0x02,0x74,0x66};
  static const BYTE matrix[]={0xdb,0x46,0x08,0x39,0x1d,0x98,0x0f,0x66,0x00};
  const uintptr_t first=0x474724u,second=0x474737u;
  DWORD old,ignored;uint32_t rel;int ok;
  /* The signature helper deliberately accepts at most 32 bytes. */
  if(!shadow_trace_signature(0x474718u,ctx,19u) ||
     !shadow_trace_signature(0x47472bu,ctx+19u,sizeof(ctx)-19u) ||
     !shadow_trace_signature(0x473d9eu,branch,sizeof(branch)) ||
     !shadow_trace_signature(0x4746a9u,matrix,sizeof(matrix)))return 0;
  if(!VirtualProtect((void*)first,second+5u-first,PAGE_EXECUTE_READWRITE,&old))return 0;
  rel=(uint32_t)((uintptr_t)shadow_mesh_path0-first-5u);memcpy((void*)(first+1),&rel,4);
  rel=(uint32_t)((uintptr_t)shadow_mesh_path1-second-5u);memcpy((void*)(second+1),&rel,4);
  ok=FlushInstructionCache(GetCurrentProcess(),(void*)first,second+5u-first)!=0;
  if(!ok){
    memcpy((void*)first,ctx+12,5);memcpy((void*)second,ctx+31,5);
    FlushInstructionCache(GetCurrentProcess(),(void*)first,second+5u-first);
  }
  if(!VirtualProtect((void*)first,second+5u-first,old,&ignored))log_line("SHADOW-MESH: direct code protection restore warning");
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
  if(shadow_mesh_installed && shadow_projection_mode==2u)shadow_mesh_direct_installed=(unsigned)shadow_mesh_install_direct();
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
  if(shadow_projection_mode==2u){
    log_line("SHADOW-VISUAL: opt-in continuous runtime silhouettes; native receiver copies only");
    log_line(shadow_mesh_direct_installed?"SHADOW-MESH: additional unsplit body dispatch armed":"SHADOW-MESH: unsplit body dispatch refused; original path preserved");
  }
}
static void shadow_mesh_report(LONG flip,const SpiderShadowInventory *r){
  unsigned i,j;
  char line[640];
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
  if(shadow_projection_mode==2u)for(i=0;i<shadow_mesh_count;++i){
    const ShadowMeshActor *a=&shadow_mesh_actors[i];
    const SAGeometry *g=&shadow_projection_mesh[i];
    snprintf(line,sizeof(line),"SHADOW-MESH-CASTER: flip=%ld owner=%08lX class=%08lX resource=%u type=%u receivers=%08lX/%08lX direct=%u expected=%u valid=%u paths=%u/%u refused=%u decoded=%u failed=%u flags=%u faces=%u",
      (long)flip,(unsigned long)a->owner,(unsigned long)a->vtable,a->resource,a->type,
      (unsigned long)a->receivers[0],(unsigned long)a->receivers[1],a->direct,a->expected,a->valid_stream,
      a->path[0],a->path[1],a->refused,g->parts,g->failed,g->flags_refused,g->face_refused);
    log_line(line);
  }
  for(i=0;i<r->count;++i){
    const SpiderShadowReceiverSample *s=&r->samples[i];
    const ShadowMeshActor *a=NULL;
    for(j=0;j<shadow_mesh_count;++j)if(shadow_mesh_actors[j].owner==s->owner &&
      shadow_mesh_actors[j].resource==s->resource){a=&shadow_mesh_actors[j];break;}
    if(!a){
      snprintf(line,sizeof(line),"SHADOW-MESH-OWNER: owner=%08lX kind=%u resource=%u no matching dispatch",
        (unsigned long)s->owner,s->kind,s->resource);log_line(line);continue;
    }
    snprintf(line,sizeof(line),"SHADOW-MESH-OWNER: owner=%08lX kind=%u resource=%u calls=%u paths=%u/%u parts=%016llX candidate=%u stream=%u matrix=%u vertices=%u faces=%u plain/derived/ref=%u/%u/%u refused=%u duplicate=%u direct=%u expected=%u excluded=%u decoded=%u failed=%u flags=%u face=%u matrix-origin-bounds=(%.4g,%.4g,%.4g)..(%.4g,%.4g,%.4g)",
      (unsigned long)a->owner,s->kind,a->resource,a->calls,a->path[0],a->path[1],
      (unsigned long long)a->parts,s->parts,a->valid_stream,a->finite_matrix,a->vertices,a->faces,
      a->plain,a->derived,a->reference,a->refused,a->duplicate,a->direct,a->expected,a->excluded,
      shadow_projection_mesh[j].parts,shadow_projection_mesh[j].failed,shadow_projection_mesh[j].flags_refused,shadow_projection_mesh[j].face_refused,
      a->origin_min[0],a->origin_min[1],a->origin_min[2],a->origin_max[0],a->origin_max[1],a->origin_max[2]);
    log_line(line);
    if(shadow_projection_mode!=2u)shadow_projection_report(flip,s,a,(unsigned)(a-shadow_mesh_actors));
  }
}
