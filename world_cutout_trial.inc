/* Experimental, generic classification of native uploaded cutout textures.
 * Only the verified full-upload Blt at 50fea4, never GPU readback per draw.
 * Black modulation remains native, as do materials with broad partial alpha. */
static int world_cutout_trial;
typedef struct {uintptr_t surface;DWORD thread;unsigned eligible;} WorldCutoutEntry;
static WorldCutoutEntry world_cutout_cache[2048];
static unsigned world_cutout_uploads,world_cutout_hits,world_cutout_refused;
static WorldCutoutEntry *world_cutout_entry(void *p){
  return &world_cutout_cache[((uintptr_t)p>>4)&2047u];
}
static void world_cutout_invalidate(void *p){
  if(world_cutout_trial && p){
    WorldCutoutEntry *e=world_cutout_entry(p);
    if(e->surface==(uintptr_t)p)memset(e,0,sizeof(*e));
  }
}
static int world_cutout_classify(unsigned zero,unsigned full,unsigned total){
  return total && zero+full<=total &&
     zero>=(total+99u)/100u && full>=(total+99u)/100u &&
     /* Field histograms: antialiased sign textures have 8.12–19.28%
      * intermediate alpha. Retain the coverage gates and admit <=20%
      * for this opt-in experiment; spatial alpha semantics not proven. */
     (total-zero-full)*5u<=total;
}
static void world_cutout_upload(void *dest,IDirectDrawSurface7 *source,
    LPRECT dstrect,LPRECT srcrect,DWORD flags,void *caller,HRESULT hr){
  DDSURFACEDESC2 sd,dd,lock;
  DWORD rva=0,mask;
  unsigned x,y,zero=0,full=0,total;
  WorldCutoutEntry *entry;
  char msg[240];
  if(!world_cutout_trial || !dest)return;
  world_cutout_invalidate(dest);
  if(FAILED(hr) || !source || dstrect || srcrect || flags!=DDBLT_WAIT ||
     !geom_rva(caller,&rva) || rva!=0x0010fea7u)return;
  memset(&sd,0,sizeof(sd));sd.dwSize=sizeof(sd);
  memset(&dd,0,sizeof(dd));dd.dwSize=sizeof(dd);
  if(FAILED(IDirectDrawSurface7_GetSurfaceDesc(source,&sd)) ||
     FAILED(IDirectDrawSurface7_GetSurfaceDesc((IDirectDrawSurface7*)dest,&dd)) ||
     !(sd.ddsCaps.dwCaps&DDSCAPS_SYSTEMMEMORY) ||
     !(dd.ddsCaps.dwCaps&DDSCAPS_TEXTURE) ||
     sd.dwWidth!=dd.dwWidth || sd.dwHeight!=dd.dwHeight ||
     !sd.dwWidth || !sd.dwHeight || sd.dwWidth>512u || sd.dwHeight>512u ||
     sd.ddpfPixelFormat.dwRGBBitCount!=16u || dd.ddpfPixelFormat.dwRGBBitCount!=16u ||
     !(sd.ddpfPixelFormat.dwFlags&DDPF_ALPHAPIXELS) ||
     !(dd.ddpfPixelFormat.dwFlags&DDPF_ALPHAPIXELS))return;
  mask=sd.ddpfPixelFormat.dwRGBAlphaBitMask;
  if(mask!=0xf000u || dd.ddpfPixelFormat.dwRGBAlphaBitMask!=mask ||
     sd.ddpfPixelFormat.dwRBitMask!=dd.ddpfPixelFormat.dwRBitMask ||
     sd.ddpfPixelFormat.dwGBitMask!=dd.ddpfPixelFormat.dwGBitMask ||
     sd.ddpfPixelFormat.dwBBitMask!=dd.ddpfPixelFormat.dwBBitMask)return;
  memset(&lock,0,sizeof(lock));lock.dwSize=sizeof(lock);
  if(FAILED(IDirectDrawSurface7_Lock(source,NULL,&lock,DDLOCK_READONLY|DDLOCK_WAIT,NULL)))return;
  if(!lock.lpSurface || lock.dwWidth!=sd.dwWidth || lock.dwHeight!=sd.dwHeight ||
     lock.ddpfPixelFormat.dwRGBAlphaBitMask!=mask ||
     lock.ddpfPixelFormat.dwRGBBitCount!=16u ||
     lock.lPitch<(LONG)(sd.dwWidth*2u) || lock.lPitch>65536){
    IDirectDrawSurface7_Unlock(source,NULL);return;
  }
  for(y=0;y<sd.dwHeight;y++){
    const BYTE *row=(const BYTE*)lock.lpSurface+(SIZE_T)y*(SIZE_T)lock.lPitch;
    for(x=0;x<sd.dwWidth;x++){
      uint16_t pixel;memcpy(&pixel,row+x*2u,2u);
      if(!(pixel&mask))++zero;
      else if((pixel&mask)==mask)++full;
    }
  }
  if(FAILED(IDirectDrawSurface7_Unlock(source,NULL)))return;
  total=sd.dwWidth*sd.dwHeight;
  entry=world_cutout_entry(dest);
  entry->surface=(uintptr_t)dest;entry->thread=GetCurrentThreadId();
  entry->eligible=(unsigned)world_cutout_classify(zero,full,total);
  if(debug_log_enabled && (++world_cutout_uploads<=512u || world_cutout_uploads%256u==0u)){
    snprintf(msg,sizeof(msg),"WORLD-CUTOUT: UPLOAD surface=%p size=%lux%lu zero=%u full=%u mid=%u eligible=%u",
      dest,(unsigned long)sd.dwWidth,(unsigned long)sd.dwHeight,zero,full,total-zero-full,entry->eligible);
    log_line(msg);
  }
}
static int world_cutout_draw(void *self,D3DPRIMITIVETYPE type,DWORD fvf,
    LPVOID source,LPVOID drawn,DWORD count,DWORD flags,HRESULT *result){
  const SpiderMenuVertex *v=(const SpiderMenuVertex*)source;
  IDirect3DDevice7 *dev=(IDirect3DDevice7*)self;
  IDirectDrawSurface7 *tex=NULL;
  WorldCutoutEntry *entry;
  DWORD material=0,ze=0,zf=0,zw=0,at=0,af=0,ar=0,ab=0,sb=0,db=0;
  unsigned i,changed=0;
  int ok=1,restored=1;
  char msg[200];
  if(!world_cutout_trial || !source || source!=drawn ||
     world_depth_context.source!=v || world_depth_context.device!=self ||
     world_depth_context.thread!=GetCurrentThreadId() ||
     world_depth_context.rva!=0x00102c72u ||
     type!=D3DPT_TRIANGLEFAN || fvf!=0x144u || (count!=3u && count!=4u))return 0;
  if((v[0].diffuse&0xff000000u)!=0xff000000u || !(v[0].diffuse&0xffffffu))return 0;
  for(i=0;i<count;i++)if(v[i].diffuse!=v[0].diffuse ||
     !isfinite(v[i].z) || v[i].z<0.0f || v[i].z>1.0f)return 0;
  if(!native_queue_read_u32((uintptr_t)source,12u,&material) || !material)return 0;
  entry=world_cutout_entry((void*)(uintptr_t)material);
  if(entry->surface!=material || !entry->eligible || entry->thread!=GetCurrentThreadId())return 0;
  if(FAILED(IDirect3DDevice7_GetTexture(dev,0,&tex)) || !tex ||
     (uintptr_t)tex!=material){
    if(tex)IDirectDrawSurface7_Release(tex);
    return 0;
  }
  IDirectDrawSurface7_Release(tex);
#define WC_GET(st,val) (SUCCEEDED(IDirect3DDevice7_GetRenderState(dev,st,&val)))
  if(!WC_GET(D3DRENDERSTATE_ZENABLE,ze) || ze!=D3DZB_TRUE ||
     !WC_GET(D3DRENDERSTATE_ZFUNC,zf) || zf!=D3DCMP_LESSEQUAL ||
     !WC_GET(D3DRENDERSTATE_ZWRITEENABLE,zw) || zw ||
     !WC_GET(D3DRENDERSTATE_ALPHATESTENABLE,at) || at ||
     !WC_GET(D3DRENDERSTATE_ALPHAFUNC,af) ||
     !WC_GET(D3DRENDERSTATE_ALPHAREF,ar) ||
     !WC_GET(D3DRENDERSTATE_ALPHABLENDENABLE,ab) || !ab ||
     !WC_GET(D3DRENDERSTATE_SRCBLEND,sb) || sb!=D3DBLEND_SRCALPHA ||
     !WC_GET(D3DRENDERSTATE_DESTBLEND,db) || db!=D3DBLEND_INVSRCALPHA)return 0;
#undef WC_GET
  /* Audit the attached depth format even in the native-depth-only A/B. */
  if(!world_depth_trial)world_depth_format(self);
#define WC_SET(bit,st,val) do{if(ok){changed|=(bit);if(FAILED(IDirect3DDevice7_SetRenderState(dev,st,val)))ok=0;}}while(0)
  WC_SET(1u,D3DRENDERSTATE_ALPHAFUNC,D3DCMP_GREATEREQUAL);
  WC_SET(2u,D3DRENDERSTATE_ALPHAREF,128u);
  WC_SET(4u,D3DRENDERSTATE_ALPHATESTENABLE,TRUE);
  WC_SET(8u,D3DRENDERSTATE_ZWRITEENABLE,TRUE);
#undef WC_SET
  if(ok)*result=original_draw_primitive(self,type,fvf,drawn,count,flags);
#define WC_RESTORE(bit,st,val) do{if((changed&(bit)) && FAILED(IDirect3DDevice7_SetRenderState(dev,st,val)))restored=0;}while(0)
  WC_RESTORE(8u,D3DRENDERSTATE_ZWRITEENABLE,zw);
  WC_RESTORE(4u,D3DRENDERSTATE_ALPHATESTENABLE,at);
  WC_RESTORE(2u,D3DRENDERSTATE_ALPHAREF,ar);
  WC_RESTORE(1u,D3DRENDERSTATE_ALPHAFUNC,af);
#undef WC_RESTORE
  if(!restored){
    world_cutout_trial=0;
    log_line("WORLD-CUTOUT: WARNING state restore failed; trial disabled");
  }
  if(!ok){
    if(debug_log_enabled && ++world_cutout_refused<=8u)log_line("WORLD-CUTOUT: FALLBACK state setup failed");
    return 0;
  }
  if(debug_log_enabled && (++world_cutout_hits<=32u || world_cutout_hits%300u==0u)){
    snprintf(msg,sizeof(msg),"WORLD-CUTOUT: DRAW n=%u surface=%08lX rgb=%08lX restored=%d hr=%08lX",
      world_cutout_hits,(unsigned long)material,(unsigned long)v[0].diffuse,restored,(unsigned long)*result);
    log_line(msg);
  }
  return 1;
}
