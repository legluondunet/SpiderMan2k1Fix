/* Phase D: optional visual trial. Native renderer consumes a private quad
 * copy; each texture belongs to one exact quad and render epoch. No game
 * object, collision plane, model resource, or original texture is modified. */
#if defined(__i386__)
enum { SA_VISUAL_CAP=8, SA_VISUAL_FRAME_WORK=1600000 };
typedef struct {
  IDirectDrawSurface7 *texture;
  uintptr_t quad;
  LONG flip;
  unsigned draws;
} SAVisualSlot;
static SAVisualSlot shadow_visual_slots[SA_VISUAL_CAP];
static IDirectDrawSurface7 *shadow_visual_source;
static LONG shadow_visual_flip=-1;
static unsigned shadow_visual_used,shadow_visual_work,shadow_visual_disabled;
static unsigned shadow_visual_frames,shadow_visual_prepared,shadow_visual_draws;
static unsigned shadow_visual_refused,shadow_visual_failed,shadow_visual_unused,shadow_visual_budget;
static void shadow_visual_finish_frame(LONG next_flip){
  if(shadow_projection_mode!=2u)return;
  if(!SpiderFOV_GameplayReady()){
    shadow_visual_reset_pool(NULL);return;
  }
  if(shadow_visual_flip!=next_flip-1)return;
  for(unsigned i=0;i<shadow_visual_used;++i)if(!shadow_visual_slots[i].draws)++shadow_visual_unused;
  ++shadow_visual_frames;
  if(shadow_visual_frames<=8u || shadow_visual_frames%120u==0u){
    char line[280];
    snprintf(line,sizeof(line),"SHADOW-VISUAL: flip=%ld actors=%u raster-work=%u frames=%u prepared=%u draws=%u no-draw=%u refused=%u budget=%u failure=%u disabled=%u",
      (long)(next_flip-1),shadow_visual_used,shadow_visual_work,shadow_visual_frames,
      shadow_visual_prepared,shadow_visual_draws,shadow_visual_unused,shadow_visual_refused,
      shadow_visual_budget,shadow_visual_failed,shadow_visual_disabled);log_line(line);
  }
}
static void shadow_visual_reset_pool(IDirectDrawSurface7 *source){
  if(source==shadow_visual_source)return;
  for(unsigned i=0;i<SA_VISUAL_CAP;++i){
    if(shadow_visual_slots[i].texture)IDirectDrawSurface7_Release(shadow_visual_slots[i].texture);
    memset(&shadow_visual_slots[i],0,sizeof(shadow_visual_slots[i]));
  }
  if(shadow_visual_source)IDirectDrawSurface7_Release(shadow_visual_source);
  shadow_visual_source=source;
  if(source)IDirectDrawSurface7_AddRef(source);
}
static int shadow_visual_upload(SAVisualSlot *slot,IDirectDrawSurface7 *source,const uint8_t *alpha){
  DDSURFACEDESC2 desc;
  IDirectDraw7 *dd=NULL;
  IUnknown *owner=NULL;
  HRESULT hr;int ok;
  if(slot->texture && IDirectDrawSurface7_IsLost(slot->texture)!=DD_OK){
    IDirectDrawSurface7_Release(slot->texture);slot->texture=NULL;
  }
  if(!slot->texture){
    if(FAILED(IDirectDrawSurface7_GetDDInterface(source,(void**)&owner)) || !owner){
      if(owner)owner->lpVtbl->Release(owner);
      return 0;
    }
    hr=owner->lpVtbl->QueryInterface(owner,&IID_IDirectDraw7,(void**)&dd);
    owner->lpVtbl->Release(owner);
    if(FAILED(hr)||!dd){if(dd)IDirectDraw7_Release(dd);return 0;}
    memset(&desc,0,sizeof(desc));desc.dwSize=sizeof(desc);
    desc.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT|DDSD_PIXELFORMAT;
    desc.dwWidth=desc.dwHeight=SA_MASK_SIZE;desc.ddsCaps.dwCaps=DDSCAPS_TEXTURE;
    desc.ddpfPixelFormat.dwSize=sizeof(desc.ddpfPixelFormat);
    desc.ddpfPixelFormat.dwFlags=DDPF_RGB|DDPF_ALPHAPIXELS;
    desc.ddpfPixelFormat.dwRGBBitCount=32;
    desc.ddpfPixelFormat.dwRBitMask=0x00ff0000u;
    desc.ddpfPixelFormat.dwGBitMask=0x0000ff00u;
    desc.ddpfPixelFormat.dwBBitMask=0x000000ffu;
    desc.ddpfPixelFormat.dwRGBAlphaBitMask=0xff000000u;
    hr=IDirectDraw7_CreateSurface(dd,&desc,&slot->texture,NULL);
    IDirectDraw7_Release(dd);
    if(FAILED(hr)||!slot->texture){
      if(slot->texture)IDirectDrawSurface7_Release(slot->texture);
      slot->texture=NULL;return 0;
    }
  }
  memset(&desc,0,sizeof(desc));desc.dwSize=sizeof(desc);
  if(FAILED(IDirectDrawSurface7_Lock(slot->texture,NULL,&desc,DDLOCK_WAIT|DDLOCK_WRITEONLY,NULL)))return 0;
  ok=desc.lpSurface && desc.lPitch>=SA_MASK_SIZE*4 && desc.lPitch<=65536 &&
    desc.ddpfPixelFormat.dwRGBBitCount==32u && desc.ddpfPixelFormat.dwRGBAlphaBitMask==0xff000000u &&
    desc.ddpfPixelFormat.dwRBitMask==0x00ff0000u && desc.ddpfPixelFormat.dwGBitMask==0x0000ff00u &&
    desc.ddpfPixelFormat.dwBBitMask==0xffu;
  if(ok)for(unsigned y=0;y<SA_MASK_SIZE;++y)for(unsigned x=0;x<SA_MASK_SIZE;++x){
    DWORD pixel=((DWORD)alpha[y*SA_MASK_SIZE+x]<<24)|shadow_hd_rgb8;
    memcpy((BYTE*)desc.lpSurface+(size_t)y*(size_t)desc.lPitch+x*4u,&pixel,4);
  }
  if(FAILED(IDirectDrawSurface7_Unlock(slot->texture,NULL)))ok=0;
  return ok;
}
/* Resolve from the live captured actor, not a texture/size heuristic. The
 * exact owner fields were authenticated by the inventory and queue tests.
 * Reject aliases, pickups, incomplete parts and alternate materials. */
static unsigned shadow_visual_owner(uintptr_t quad){
  unsigned match=SHADOW_MESH_ACTORS;
  for(unsigned i=0;i<shadow_mesh_count;++i){
    const ShadowMeshActor *a=&shadow_mesh_actors[i];
    unsigned char body[0xd0];
    uint32_t vtable,receivers[2]={0};
    unsigned n;
    if(!spider_shadow_addr(a->owner,sizeof(body)) ||
       !shadow_trace_read(a->owner,body,sizeof(body)) || body[0x1f]!=a->resource)continue;
    vtable=spider_shadow_u32(body);
    if(vtable==0x53c464u){
      if(!shadow_trace_read(a->owner+0xac0u,receivers,sizeof(receivers)))continue;
    }else if(vtable!=0x53bc5cu && (body[0x46]&8u))receivers[0]=spider_shadow_u32(body+0xccu);
    if(receivers[0]!=quad && receivers[1]!=quad)continue;
    if(match!=SHADOW_MESH_ACTORS)return SHADOW_MESH_ACTORS;
    n=spider_shadow_parts(shadow_hd_registry_read,a->resource);
    if(!n || n>64u || a->refused || a->duplicate || a->valid_stream!=n || a->finite_matrix!=n ||
       shadow_projection_mesh[i].failed || shadow_projection_mesh[i].parts!=n)return SHADOW_MESH_ACTORS;
    match=i;
  }
  return match;
}
static uintptr_t __cdecl shadow_visual_prepare(uintptr_t original)
    __asm__("shadow_visual_prepare") __attribute__((used,noinline));
static uintptr_t __cdecl shadow_visual_prepare(uintptr_t original){
  static const unsigned offsets[]={0x10,0x3c,0x48,0x54};
  LONG flip=InterlockedCompareExchange(&flip_count,0,0);
  uint32_t quad[0x84u/4u];
  int32_t corners[4][3];
  unsigned index;
  DWORD named;
  SAProjection p;
  SAReceiverFit fit;
  SAVisualSlot *slot;
  IDirectDrawSurface7 *source;
  /* The native loop only reads ESI fields and follows its +8 link. Each
   * iteration begins here, before any of the four corner transforms. */
  shadow_visual_original_quad=0;shadow_visual_quad_flip=-1;
  if(shadow_projection_mode!=2u || shadow_visual_disabled || !shadow_hd_enabled ||
     GetCurrentThreadId()!=shadow_mesh_thread || shadow_mesh_flip!=flip ||
     !SpiderFOV_GameplayReady() || *(const volatile DWORD *)(uintptr_t)0x006151F8u ||
     *(const volatile DWORD *)(uintptr_t)0x00682950u ||
     !spider_shadow_addr((uint32_t)original,sizeof(quad)) ||
     !shadow_trace_read(original,quad,sizeof(quad)) || quad[0]!=0x53b35cu)return original;
  if(shadow_visual_flip!=flip){
    shadow_visual_flip=flip;shadow_visual_used=shadow_visual_work=0;
  }
  named=shadow_hd_registry_surface(flip);
  if(!named || quad[0x60u/4u]!=shadow_hd_registry.descriptor)return original;
  index=shadow_visual_owner(original);
  if(index==SHADOW_MESH_ACTORS){++shadow_visual_refused;return original;}
  if(shadow_visual_used>=SA_VISUAL_CAP || shadow_visual_work>=SA_VISUAL_FRAME_WORK){++shadow_visual_budget;return original;}
  for(unsigned i=0;i<4u;++i)memcpy(corners[i],(const BYTE*)quad+offsets[i],12);
  if(!sa_project_expanded(&shadow_projection_mesh[index],corners,shadow_projection_mask,&p,&fit)){
    shadow_visual_work+=p.work;++shadow_visual_refused;return original;
  }
  shadow_visual_work+=p.work;
  if(shadow_visual_work>SA_VISUAL_FRAME_WORK){++shadow_visual_budget;return original;}
  sa_feather(shadow_projection_mask,shadow_projection_alpha);
  source=(IDirectDrawSurface7*)(uintptr_t)named;
  if(!shadow_hd_make(source)){++shadow_visual_failed;return original;}
  shadow_visual_reset_pool(source);
  slot=&shadow_visual_slots[shadow_visual_used];
  if(!shadow_visual_upload(slot,source,shadow_projection_alpha)){
    ++shadow_visual_failed;shadow_visual_disabled=1;
    log_line("SHADOW-VISUAL: mask upload failed; no further expanded quads");return original;
  }
  slot->quad=original;slot->flip=flip;slot->draws=0;
  ++shadow_visual_used;++shadow_visual_prepared;
  memcpy(shadow_visual_quad_copy,quad,sizeof(quad));
  for(unsigned i=0;i<4u;++i)memcpy((BYTE*)shadow_visual_quad_copy+offsets[i],fit.corners[i],12);
  shadow_visual_original_quad=original;shadow_visual_quad_flip=flip;
  return (uintptr_t)shadow_visual_quad_copy;
}
static void __attribute__((naked,noinline,used)) shadow_visual_quad_entry(void){
  __asm__ volatile("pushfl\n\tpushal\n\tpushl %esi\n\tcall shadow_visual_prepare\n\taddl $4,%esp\n\t"
    "movl %eax,4(%esp)\n\tpopal\n\tpopfl\n\t"
    "movl 0x10(%esi),%eax\n\tmovl 0x18(%esi),%edx\n\tmovl 0x14(%esi),%ecx\n\t"
    "pushl $0x4098b7\n\tret");
}
static int shadow_visual_install(void){
  static const BYTE entry[]={0x8b,0x46,0x10,0x8b,0x56,0x18,0x8b,0x4e,0x14};
  static const BYTE next[]={0x8b,0x76,0x08,0x83,0xc4,0x60,0x85,0xf6,0x0f,0x85,0x2c,0xf5,0xff,0xff};
  BYTE patch[sizeof(entry)]={0xe9,0,0,0,0,0x90,0x90,0x90,0x90};
  void *site=(void*)(uintptr_t)0x4098aeu;
  DWORD old,ignored;uint32_t rel=(uint32_t)((uintptr_t)shadow_visual_quad_entry-0x4098b3u);
  int ok;
  if(!shadow_trace_signature(0x4098aeu,entry,sizeof(entry)) ||
     !shadow_trace_signature(0x40a36cu,next,sizeof(next)))return 0;
  if(!VirtualProtect(site,sizeof(entry),PAGE_EXECUTE_READWRITE,&old))return 0;
  memcpy(patch+1,&rel,4);memcpy(site,patch,sizeof(patch));
  ok=FlushInstructionCache(GetCurrentProcess(),site,sizeof(entry))!=0;
  if(!ok){memcpy(site,entry,sizeof(entry));FlushInstructionCache(GetCurrentProcess(),site,sizeof(entry));}
  if(!VirtualProtect(site,sizeof(entry),old,&ignored))log_line("SHADOW-VISUAL: code protection restore warning");
  return ok;
}
static int shadow_visual_draw(LONG flip,uint32_t idx,uint32_t material,uint32_t record_count,
    IDirect3DDevice7 *device,IDirectDrawSurface7 *source,D3DPRIMITIVETYPE type,DWORD fvf,
    LPVOID vertices,DWORD count,DWORD flags,HRESULT *result){
  SAQueueEntry *e;
  SAVisualSlot *slot=NULL;
  DWORD blend=0,atest=0,mag=0,min=0;
  if(shadow_projection_mode!=2u || shadow_visual_flip!=flip || shadow_projection_queue_flip!=flip ||
     idx>=SA_QUEUE_CAP || source!=shadow_visual_source)return 0;
  e=&shadow_projection_queue[idx];
  if(e->flip!=flip || e->material!=material || e->count!=record_count)return 0;
  for(unsigned i=0;i<shadow_visual_used;++i)if(shadow_visual_slots[i].quad==e->quad &&
    shadow_visual_slots[i].flip==flip){slot=&shadow_visual_slots[i];break;}
  if(!slot || !slot->texture)return 0;
  e->flip=-1; /* this queue record cannot authorize a second substitution */
  if(FAILED(IDirect3DDevice7_GetRenderState(device,D3DRENDERSTATE_ALPHABLENDENABLE,&blend)) || !blend ||
     FAILED(IDirect3DDevice7_GetRenderState(device,D3DRENDERSTATE_ALPHATESTENABLE,&atest)) || atest ||
     FAILED(IDirect3DDevice7_GetTextureStageState(device,0,D3DTSS_MAGFILTER,&mag)) || mag!=D3DTFG_LINEAR ||
     FAILED(IDirect3DDevice7_GetTextureStageState(device,0,D3DTSS_MINFILTER,&min)) || min!=D3DTFN_LINEAR ||
     FAILED(IDirect3DDevice7_SetTexture(device,0,slot->texture))){
    ++shadow_visual_failed;shadow_visual_disabled=1;
    log_line("SHADOW-VISUAL: texture/state refusal, disabling future expanded quads");return 0;
  }
  *result=original_draw_primitive(device,type,fvf,vertices,count,flags);
  ++slot->draws;++shadow_visual_draws;
  if(FAILED(*result)){++shadow_visual_failed;shadow_visual_disabled=1;}
  if(FAILED(IDirect3DDevice7_SetTexture(device,0,source))){
    ++shadow_visual_failed;shadow_visual_disabled=1;shadow_hd_enabled=0;
    log_line("SHADOW-VISUAL: original texture restoration failed; replacement disabled");
  }
  return 1;
}
#endif
