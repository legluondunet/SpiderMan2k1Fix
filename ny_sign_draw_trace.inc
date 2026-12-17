/* Read-only native sign material draw observation. The seven texture keys
 * come from authenticated original L1A1_G.tex and face indices 46..52.
 * Resolve live native hash buckets, never call a loading/fallback API.
 * Same texture is used for colored letter and black silhouette. */
static int ny_sign_draw_enabled;
static const uint32_t ny_sign_keys[]={0x1c07871du,0xe980bfd5u,0xd26cfa22u,
  0x78c20848u,0x531ea81fu,0xdbdfac0du,0xf21ab2e5u};
static const char *const ny_sign_names[]={"K","R","O","Y","W","E","N"};
static uint32_t ny_sign_surfaces[7];
static LONG ny_sign_flip=-1;
static unsigned ny_sign_draw_ordinal,ny_sign_frame_rows,ny_sign_rows,ny_sign_registry_rows;
static int ny_sign_registry_ok;
static int ny_sign_draw_init(void) {
  static const BYTE key[]={0x8d,0x44,0xad,0x00,0x8b,0x0c,0xc5,0xdc,0x90,0x6a,0x00,0x8b,0xd1,0x81,0xe2,0xff,0x01,0x00,0x00,0x8b,0x04,0x95,0x34,0xb9,0x6a,0x00};
  static const BYTE chain[]={0x39,0x48,0x14,0x74,0x09,0x8b,0x40,0x20,0x85,0xc0,0x75,0xf4};
  static const BYTE resolver[]={0x8b,0x44,0x24,0x04,0x8d,0x0c,0x40,0x8d,0x14,0x88,0x8b,0x04,0xd5,0xf4,0x12,0xac,0x00,0xc3};
  ny_sign_registry_ok=sizeof(void*)==4 && (uintptr_t)GetModuleHandleA(NULL)==0x400000u &&
    shadow_trace_signature(0x004c955bu,key,sizeof(key)) &&
    shadow_trace_signature(0x004c9579u,chain,sizeof(chain)) &&
    shadow_trace_signature(0x0050f3c0u,resolver,sizeof(resolver));
  log_line(ny_sign_registry_ok?"NY-SIGN-DRAW: ARMED passive native material/depth audit":
    "NY-SIGN-DRAW: REFUSED native registry signature");
  return ny_sign_registry_ok;
}
static uint32_t ny_sign_find_surface(uint32_t key){
  uint32_t p=0,surface=0,next;
  unsigned hops;
  unsigned char node[36];
  uint16_t index=0;
  if(!spark_depth_read(SPIDER_SHADOW_BUCKETS+(key&511u)*4u,&p,4u))return 0;
  for(hops=0;p && hops<512u;hops++){
    if(!spark_depth_read(p,node,sizeof(node)))return 0;
    if(SpiderShadowRegistry_U32(node+20)==key){
      memcpy(&index,node+2,2u);
      if(index<=2u || index>=1024u ||
         !spark_depth_read(SPIDER_SHADOW_SURFACES+(uintptr_t)index*SPIDER_SHADOW_SURFACE_STRIDE,&surface,4u))
        return 0;
      return surface;
    }
    next=SpiderShadowRegistry_U32(node+32);
    if(next==p)return 0;
    p=next;
  }
  return 0;
}
static void ny_sign_draw_observe(void *self,D3DPRIMITIVETYPE type,DWORD fvf,
    LPVOID verts,DWORD count,DWORD icount,int indexed,void *caller){
  IDirect3DDevice7 *dev=(IDirect3DDevice7*)self;
  IDirectDrawSurface7 *tex=NULL;
  const SpiderMenuVertex *v=(const SpiderMenuVertex*)verts;
  LONG flip;
  DWORD rva=0,st[8]={0};
  static const D3DRENDERSTATETYPE states[]={D3DRENDERSTATE_ZENABLE,D3DRENDERSTATE_ZWRITEENABLE,
    D3DRENDERSTATE_ZFUNC,D3DRENDERSTATE_ZBIAS,D3DRENDERSTATE_ALPHATESTENABLE,
    D3DRENDERSTATE_ALPHABLENDENABLE,D3DRENDERSTATE_SRCBLEND,D3DRENDERSTATE_DESTBLEND};
  unsigned i,j,ok=0,black=0,valid=0,found=0;
  float x0=0,x1=0,y0=0,y1=0,z0=0,z1=0,w0=0,w1=0;
  DWORD color=0;
  char line[512];
  if(!ny_sign_draw_enabled || !ny_sign_registry_ok || !dev ||
     ny_sign_rows>=4096u || InterlockedCompareExchange(&menu_upscale_active,0,0)!=0)return;
  flip=InterlockedCompareExchange(&flip_count,0,0);
  /* Entire sampled frames: preserve relative submission order. */
  if(flip<0 || flip%30!=0)return;
  if(ny_sign_flip!=flip){
    ny_sign_flip=flip;ny_sign_draw_ordinal=0;ny_sign_frame_rows=0;
    for(i=0;i<7u;i++){
      ny_sign_surfaces[i]=ny_sign_find_surface(ny_sign_keys[i]);
      if(ny_sign_surfaces[i])++found;
    }
    if(ny_sign_registry_rows<12u && (found || ny_sign_registry_rows<2u)){
      ++ny_sign_registry_rows;
      snprintf(line,sizeof(line),"NY-SIGN-DRAW: REGISTRY flip=%ld matched=%u surfaces=%08lX,%08lX,%08lX,%08lX,%08lX,%08lX,%08lX",
        (long)flip,found,(unsigned long)ny_sign_surfaces[0],(unsigned long)ny_sign_surfaces[1],
        (unsigned long)ny_sign_surfaces[2],(unsigned long)ny_sign_surfaces[3],
        (unsigned long)ny_sign_surfaces[4],(unsigned long)ny_sign_surfaces[5],(unsigned long)ny_sign_surfaces[6]);
      log_line(line);
    }
  }
  ++ny_sign_draw_ordinal;
  if(ny_sign_frame_rows>=256u)return;
  for(i=0;i<7u;i++)if(ny_sign_surfaces[i])break;
  if(i==7u)return;
  if(FAILED(IDirect3DDevice7_GetTexture(dev,0,&tex)) || !tex){
    if(tex)IDirectDrawSurface7_Release(tex);
    return;
  }
  for(i=0;i<7u;i++)if(ny_sign_surfaces[i]==(uint32_t)(uintptr_t)tex)break;
  IDirectDrawSurface7_Release(tex);
  if(i==7u || ny_sign_find_surface(ny_sign_keys[i])!=ny_sign_surfaces[i])return;
  for(j=0;j<8u;j++)
    if(SUCCEEDED(IDirect3DDevice7_GetRenderState(dev,states[j],&st[j])))ok|=1u<<j;
  if(fvf==0x144u && v && count>=3u && count<=256u){
    valid=1;color=v[0].diffuse;
    x0=x1=v[0].x;y0=y1=v[0].y;z0=z1=v[0].z;w0=w1=v[0].rhw;
    for(j=0;j<count;j++){
      if(!isfinite(v[j].x)||!isfinite(v[j].y)||!isfinite(v[j].z)||!isfinite(v[j].rhw)){valid=0;break;}
      if((v[j].diffuse&0xffffffu)==0)++black;
      if(v[j].x<x0)x0=v[j].x;if(v[j].x>x1)x1=v[j].x;
      if(v[j].y<y0)y0=v[j].y;if(v[j].y>y1)y1=v[j].y;
      if(v[j].z<z0)z0=v[j].z;if(v[j].z>z1)z1=v[j].z;
      if(v[j].rhw<w0)w0=v[j].rhw;if(v[j].rhw>w1)w1=v[j].rhw;
    }
  }
  geom_rva(caller,&rva);
  ++ny_sign_frame_rows;
  snprintf(line,sizeof(line),"NY-SIGN-DRAW: n=%u flip=%ld order=%u letter=%s key=%08lX caller=%08lX indexed=%d type=%u fvf=%08lX count=%lu indices=%lu valid=%u rgb0=%08lX black=%u x=%.2f..%.2f y=%.2f..%.2f z=%.8f..%.8f rhw=%.8f..%.8f states-ok=%02X zen=%lu zw=%lu zfunc=%lu zbias=%lu atest=%lu blend=%lu src=%lu dst=%lu",
    ++ny_sign_rows,(long)flip,ny_sign_draw_ordinal,ny_sign_names[i],(unsigned long)ny_sign_keys[i],
    (unsigned long)rva,indexed,(unsigned)type,(unsigned long)fvf,(unsigned long)count,(unsigned long)icount,
    valid,(unsigned long)color,black,x0,x1,y0,y1,z0,z1,w0,w1,ok,
    (unsigned long)st[0],(unsigned long)st[1],(unsigned long)st[2],(unsigned long)st[3],
    (unsigned long)st[4],(unsigned long)st[5],(unsigned long)st[6],(unsigned long)st[7]);
  log_line(line);
}

/* Scoped cutout experiment, not a generic transparency fix. In build 462
 * all seven letter materials used SRCALPHA/INVSRCALPHA, Z test LEQUAL,
 * no Z write and no alpha test. 136/249 sampled letter/frame pairs
 * submitted a black triangle after a colored triangle. Preserve blending,
 * require live alpha-bearing texture and exact native queue provenance,
 * and enable depth writes only for alpha >= 128 on COLORED letters.
 * Build 463 corrected overlap but introduced disappearing shadow fragments.
 * Black silhouettes now retain ALL native render states and original draw.
 * State restored after each modified draw, including setup-failure paths. */
static int ny_sign_depth_trial;
/* Sign-only experiment: native TL depth follows a/rhw+b, but Z-buffer
 * interpolation between projected vertices is affine. Subdivide on screen,
 * reconstruct depth from reciprocal W; preserve perspective-correct UV and
 * the native blend/test states. Both planes use the same approximation.
 * Original endpoints and all other draws remain unmodified. */
static int ny_sign_interp_trial;
static unsigned ny_sign_interp_hits,ny_sign_interp_refused;
static SpiderMenuVertex ny_sign_interp_mid(const SpiderMenuVertex *a,const SpiderMenuVertex *b,int perspective){
  SpiderMenuVertex r=*a;
  float sum=a->rhw+b->rhw;
  float ta=a->rhw/sum,tb=b->rhw/sum;
  unsigned j;
  r.x=(a->x+b->x)*0.5f;r.y=(a->y+b->y)*0.5f;
  r.rhw=sum*0.5f;
  r.z=a->z*ta+b->z*tb;
  for(j=0;j<2u;j++){
    float u,v,out;
    memcpy(&u,(const BYTE*)a+20u+4u*j,4u);
    memcpy(&v,(const BYTE*)b+20u+4u*j,4u);
    out=perspective?u*ta+v*tb:(u+v)*0.5f;
    memcpy((BYTE*)&r+20u+4u*j,&out,4u);
  }
  return r;
}
static void ny_sign_interp_split(const SpiderMenuVertex *a,const SpiderMenuVertex *b,
    const SpiderMenuVertex *c,unsigned level,int perspective,SpiderMenuVertex *out,unsigned *n){
  SpiderMenuVertex ab,bc,ca;
  if(!level){out[(*n)++]=*a;out[(*n)++]=*b;out[(*n)++]=*c;return;}
  ab=ny_sign_interp_mid(a,b,perspective);
  bc=ny_sign_interp_mid(b,c,perspective);
  ca=ny_sign_interp_mid(c,a,perspective);
  ny_sign_interp_split(a,&ab,&ca,level-1u,perspective,out,n);
  ny_sign_interp_split(&ab,b,&bc,level-1u,perspective,out,n);
  ny_sign_interp_split(&ca,&bc,c,level-1u,perspective,out,n);
  ny_sign_interp_split(&ab,&bc,&ca,level-1u,perspective,out,n);
}
static int ny_sign_interp_draw(void *self,DWORD fvf,const SpiderMenuVertex *v,DWORD count,
    DWORD flags,uint32_t material,unsigned letter,HRESULT *result){
  IDirect3DDevice7 *dev=(IDirect3DDevice7*)self;
  IDirectDrawSurface7 *tex=NULL;
  DWORD zen=0,zfunc=0,perspective=0;
  SpiderMenuVertex out[1536]; /* at most 2 fan triangles * 4^4 * 3 */
  unsigned j,k,n=0;
  float uv;
  char line[192];
  if(!ny_sign_interp_trial || sizeof(*v)!=28u || (count!=3u && count!=4u))return 0;
  /* Independent live checks: only the already verified sign queue material. */
  if(FAILED(IDirect3DDevice7_GetTexture(dev,0,&tex)) || !tex ||
     (uintptr_t)tex!=(uintptr_t)material){
    if(tex)IDirectDrawSurface7_Release(tex);
    goto refused;
  }
  IDirectDrawSurface7_Release(tex);
  if(FAILED(IDirect3DDevice7_GetRenderState(dev,D3DRENDERSTATE_ZENABLE,&zen)) || zen!=D3DZB_TRUE ||
     FAILED(IDirect3DDevice7_GetRenderState(dev,D3DRENDERSTATE_ZFUNC,&zfunc)) || zfunc!=D3DCMP_LESSEQUAL ||
     FAILED(IDirect3DDevice7_GetRenderState(dev,D3DRENDERSTATE_TEXTUREPERSPECTIVE,&perspective)))goto refused;
  for(j=0;j<count;j++){
    if(!isfinite(v[j].x)||!isfinite(v[j].y)||!isfinite(v[j].rhw)||v[j].rhw<=0.0f ||
       !isfinite(v[j].z)||v[j].z<0.0f||v[j].z>1.0f||
       v[j].diffuse!=v[0].diffuse ||
       fabsf(v[j].z-(0.0229274f/v[j].rhw-0.0008307f))>0.000002f)goto refused;
    for(k=0;k<2u;k++){
      memcpy(&uv,(const BYTE*)&v[j]+20u+4u*k,4u);
      if(!isfinite(uv))goto refused;
    }
  }
  for(j=1;j+1u<count;j++)ny_sign_interp_split(&v[0],&v[j],&v[j+1u],4u,perspective!=0,out,&n);
  *result=original_draw_primitive(self,D3DPT_TRIANGLELIST,fvf,out,n,flags);
  if(++ny_sign_interp_hits<=16u || ny_sign_interp_hits%300u==0u){
    snprintf(line,sizeof(line),"NY-SIGN-INTERP: DRAW n=%u letter=%s rgb=%08lX triangles=%u perspective=%lu hr=%08lX",
      ny_sign_interp_hits,ny_sign_names[letter],(unsigned long)v[0].diffuse,n/3u,
      (unsigned long)perspective,(unsigned long)*result);
    log_line(line);
  }
  return 1; /* do not duplicate a failed native submission */
refused:
  if(++ny_sign_interp_refused<=8u){
    snprintf(line,sizeof(line),"NY-SIGN-INTERP: FALLBACK n=%u letter=%s native depth/texture/state mismatch",
      ny_sign_interp_refused,ny_sign_names[letter]);
    log_line(line);
  }
  return 0;
}

static LONG ny_sign_trial_flip=-1;
static uint32_t ny_sign_trial_surfaces[7];
static unsigned ny_sign_trial_hits,ny_sign_trial_refused,ny_sign_trial_shadow_native;
static void ny_sign_trial_note(const char *reason,unsigned letter,DWORD alpha_mask){
  char msg[180];
  if(++ny_sign_trial_refused<=8u){
    snprintf(msg,sizeof(msg),"NY-SIGN-DEPTH: FALLBACK reason=%s letter=%s alpha-mask=%08lX",
      reason,ny_sign_names[letter],(unsigned long)alpha_mask);
    log_line(msg);
  }
}
static int ny_sign_trial_draw(void *self,D3DPRIMITIVETYPE type,DWORD fvf,
    LPVOID source,LPVOID drawn,DWORD count,DWORD flags,void *caller,HRESULT *result){
  IDirect3DDevice7 *dev=(IDirect3DDevice7*)self;
  IDirectDrawSurface7 *tex=NULL;
  const SpiderMenuVertex *v=(const SpiderMenuVertex*)source;
  DDPIXELFORMAT pf;
  LONG flip;
  DWORD rva=0,material=0,record_count=0,ze=0,zf=0,zw=0,at=0,af=0,ar=0,ab=0,sb=0,db=0;
  uint32_t idx;
  unsigned i,j;
  unsigned changed=0;
  int ok=1,restored=1;
  char msg[256];
  if(!ny_sign_depth_trial || !ny_sign_registry_ok || !dev || !source || !drawn ||
     source!=drawn || type!=D3DPT_TRIANGLEFAN || fvf!=0x144u ||
     (count!=3u && count!=4u) ||
     InterlockedCompareExchange(&menu_upscale_active,0,0)!=0 ||
     !geom_rva(caller,&rva) || rva!=0x00102c72u ||
     !SpiderMenubg43_RecordIndex((uintptr_t)source,&idx) ||
     !spark_depth_read((uintptr_t)source-12u,&material,4u) || !material ||
     !spark_depth_read((uintptr_t)source-4u,&record_count,4u) || record_count!=count)return 0;
  flip=InterlockedCompareExchange(&flip_count,0,0);
  if(ny_sign_trial_flip!=flip){
    ny_sign_trial_flip=flip;
    for(i=0;i<7u;i++)ny_sign_trial_surfaces[i]=ny_sign_find_surface(ny_sign_keys[i]);
  }
  for(i=0;i<7u;i++)if(ny_sign_trial_surfaces[i]==material)break;
  if(i==7u || ny_sign_find_surface(ny_sign_keys[i])!=material)return 0;
  /* Only the three uniform diffuse values actually observed in build 462. */
  for(j=0;j<count;j++)
    if(v[j].diffuse!=v[0].diffuse || !isfinite(v[j].z) || v[j].z<0.0f || v[j].z>1.0f)return 0;
  if(v[0].diffuse==0xff000000u){
    if(ny_sign_interp_draw(self,fvf,v,count,flags,material,i,result))return 1;
    if(++ny_sign_trial_shadow_native<=8u || ny_sign_trial_shadow_native%300u==0u){
      snprintf(msg,sizeof(msg),"NY-SIGN-DEPTH: SHADOW-NATIVE n=%u flip=%ld letter=%s",
        ny_sign_trial_shadow_native,(long)flip,ny_sign_names[i]);
      log_line(msg);
    }
    return 0; /* caller performs original draw, no alpha/depth state mutation */
  }
  if(v[0].diffuse!=0xff74b490u && v[0].diffuse!=0xff546664u)return 0;
  memset(&pf,0,sizeof(pf));pf.dwSize=sizeof(pf);
  if(FAILED(IDirect3DDevice7_GetTexture(dev,0,&tex)) || !tex ||
     (uintptr_t)tex!=(uintptr_t)material ||
     FAILED(IDirectDrawSurface7_GetPixelFormat(tex,&pf)) ||
     !(pf.dwFlags&DDPF_ALPHAPIXELS) || !pf.dwRGBAlphaBitMask){
    if(tex)IDirectDrawSurface7_Release(tex);
    ny_sign_trial_note("texture-alpha-unverified",i,pf.dwRGBAlphaBitMask);
    return 0;
  }
  IDirectDrawSurface7_Release(tex);
#define NY_GET(state,value) (SUCCEEDED(IDirect3DDevice7_GetRenderState(dev,state,&value)))
  if(!NY_GET(D3DRENDERSTATE_ZENABLE,ze) || !NY_GET(D3DRENDERSTATE_ZFUNC,zf) ||
     !NY_GET(D3DRENDERSTATE_ZWRITEENABLE,zw) || !NY_GET(D3DRENDERSTATE_ALPHATESTENABLE,at) ||
     !NY_GET(D3DRENDERSTATE_ALPHAFUNC,af) || !NY_GET(D3DRENDERSTATE_ALPHAREF,ar) ||
     !NY_GET(D3DRENDERSTATE_ALPHABLENDENABLE,ab) || !NY_GET(D3DRENDERSTATE_SRCBLEND,sb) ||
     !NY_GET(D3DRENDERSTATE_DESTBLEND,db) || ze!=D3DZB_TRUE || zf!=D3DCMP_LESSEQUAL ||
     zw || at || !ab || sb!=D3DBLEND_SRCALPHA || db!=D3DBLEND_INVSRCALPHA){
    ny_sign_trial_note("native-state-mismatch",i,pf.dwRGBAlphaBitMask);return 0;
  }
#undef NY_GET
  /* Restore even an attempted state change whose API reports failure. */
#define NY_SET(bit,state,value) do {if(ok){changed|=(bit);if(FAILED(IDirect3DDevice7_SetRenderState(dev,state,value)))ok=0;}}while(0)
  NY_SET(1u,D3DRENDERSTATE_ALPHAFUNC,D3DCMP_GREATEREQUAL);
  NY_SET(2u,D3DRENDERSTATE_ALPHAREF,128u);
  NY_SET(4u,D3DRENDERSTATE_ALPHATESTENABLE,TRUE);
  NY_SET(8u,D3DRENDERSTATE_ZWRITEENABLE,TRUE);
#undef NY_SET
  if(ok){
    if(!ny_sign_interp_draw(self,fvf,v,count,flags,material,i,result))
      *result=original_draw_primitive(self,type,fvf,drawn,count,flags);
  }
#define NY_RESTORE(bit,state,value) do {if((changed&(bit)) && FAILED(IDirect3DDevice7_SetRenderState(dev,state,value)))restored=0;}while(0)
  NY_RESTORE(8u,D3DRENDERSTATE_ZWRITEENABLE,zw);
  NY_RESTORE(4u,D3DRENDERSTATE_ALPHATESTENABLE,at);
  NY_RESTORE(2u,D3DRENDERSTATE_ALPHAREF,ar);
  NY_RESTORE(1u,D3DRENDERSTATE_ALPHAFUNC,af);
#undef NY_RESTORE
  if(!restored){
    ny_sign_depth_trial=0;
    log_line("NY-SIGN-DEPTH: WARNING state restore failed; trial disabled");
  }
  if(!ok){ny_sign_trial_note("state-setup-failed",i,pf.dwRGBAlphaBitMask);return 0;}
  if(++ny_sign_trial_hits<=16u || ny_sign_trial_hits%300u==0u){
    snprintf(msg,sizeof(msg),"NY-SIGN-DEPTH: DRAW n=%u flip=%ld letter=%s rgb=%08lX alpha-mask=%08lX hr=%08lX restored=%d",
      ny_sign_trial_hits,(long)flip,ny_sign_names[i],(unsigned long)v[0].diffuse,
      (unsigned long)pf.dwRGBAlphaBitMask,(unsigned long)*result,restored);
    log_line(msg);
  }
  return 1;
}
