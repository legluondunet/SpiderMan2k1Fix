/* This file is included just after the original D3D draw pointers.
 * The macro below intercepts actual forward calls, not pointer assignments
 * or vtable comparisons. Keep native queue provenance available to every
 * existing UI/shadow helper. Only the final driver vertex copy is remapped. */
#include "world_perspective_depth.h"
static int world_depth_trial;
static int world_depth_precision_trial;
static GUID world_depth_device_class;
static int world_depth_device_class_known;
static unsigned world_depth_applied,world_depth_native,world_depth_other,world_depth_indexed;
typedef struct {
  DWORD thread,rva,count;
  void *device;
  const SpiderMenuVertex *source;
} WorldDepthContext;
static WorldDepthContext world_depth_context;
static void *world_depth_format_device;
static void world_depth_format(void *self){
  IDirect3DDevice7 *dev=(IDirect3DDevice7*)self;
  IDirectDrawSurface7 *target=NULL,*depth=NULL;
  DDSCAPS2 caps;
  DDPIXELFORMAT pf;
  char line[180];
  if(!debug_log_enabled || world_depth_format_device==self)return;
  world_depth_format_device=self;
  memset(&caps,0,sizeof(caps));caps.dwCaps=DDSCAPS_ZBUFFER;
  memset(&pf,0,sizeof(pf));pf.dwSize=sizeof(pf);
  if(SUCCEEDED(IDirect3DDevice7_GetRenderTarget(dev,&target)) && target &&
     SUCCEEDED(IDirectDrawSurface7_GetAttachedSurface(target,&caps,&depth)) && depth &&
     SUCCEEDED(IDirectDrawSurface7_GetPixelFormat(depth,&pf))){
    snprintf(line,sizeof(line),"WORLD-DEPTH: BUFFER bits=%lu depth-mask=%08lX stencil-mask=%08lX",
      (unsigned long)pf.dwZBufferBitDepth,(unsigned long)pf.dwZBitMask,(unsigned long)pf.dwStencilBitMask);
    log_line(line);
  }else log_line("WORLD-DEPTH: BUFFER format unavailable");
  if(depth)IDirectDrawSurface7_Release(depth);
  if(target)IDirectDrawSurface7_Release(target);
}
static HRESULT WINAPI world_depth_forward(void *self,D3DPRIMITIVETYPE type,DWORD fvf,LPVOID verts,DWORD count,DWORD flags){
  SpiderMenuVertex copy[4];
  const SpiderMenuVertex *v=(const SpiderMenuVertex*)verts;
  float n,f;
  DWORD zen=0;
  unsigned i;
  char line[240];
  /* All unrelated, replayed, subdivided, indexed, or non-native primitives
   * keep their original path. Never modify source memory or queue keys. */
  if(!world_depth_trial || world_depth_context.thread!=GetCurrentThreadId() ||
     self!=world_depth_context.device || type!=D3DPT_TRIANGLEFAN ||
     fvf!=0x144u || count!=world_depth_context.count || !v ||
     (count!=3u && count!=4u) || sizeof(*v)!=28u)
    return original_draw_primitive(self,type,fvf,verts,count,flags);
  if(FAILED(IDirect3DDevice7_GetRenderState((IDirect3DDevice7*)self,D3DRENDERSTATE_ZENABLE,&zen)) ||
     zen!=D3DZB_TRUE){
    if(debug_log_enabled && world_depth_native<0xffffffffu)++world_depth_native;
    return original_draw_primitive(self,type,fvf,verts,count,flags);
  }
  /* Native authenticated setter 505bc0 publishes live near/far.
   * Do not change these globals: other native math uses them. */
  memcpy(&n,(const void*)(uintptr_t)0x56817cu,4u);
  memcpy(&f,(const void*)(uintptr_t)0x568180u,4u);
  for(i=0;i<count;i++){
    if(v[i].z!=world_depth_context.source[i].z || v[i].rhw!=world_depth_context.source[i].rhw){
      if(debug_log_enabled && ++world_depth_other<=8u)log_line("WORLD-DEPTH: FALLBACK modified vertex depth or RHW");
      return original_draw_primitive(self,type,fvf,verts,count,flags);
    }
    copy[i]=v[i];
    if(!SpiderWorldDepth_Project(v[i].z,n,f,&copy[i].z)){
      if(debug_log_enabled && ++world_depth_other<=8u)log_line("WORLD-DEPTH: FALLBACK invalid native depth/range");
      return original_draw_primitive(self,type,fvf,verts,count,flags);
    }
  }
  world_depth_format(self);
  HRESULT hr=original_draw_primitive(self,type,fvf,copy,count,flags);
  if(debug_log_enabled && (++world_depth_applied<=12u || world_depth_applied%10000u==0u)){
    snprintf(line,sizeof(line),"WORLD-DEPTH: DRAW n=%u caller=%08lX near=%.8g far=%.8g z=%.8f->%.8f native-noz=%u refused=%u hr=%08lX",
      world_depth_applied,(unsigned long)world_depth_context.rva,n,f,v[0].z,copy[0].z,
      world_depth_native,world_depth_other,(unsigned long)hr);
    log_line(line);
  }
  return hr;
}
/* Only direct calls after this declaration are redirected; original
 * function pointer identity remains available to device instrumentation. */
#define original_draw_primitive(...) world_depth_forward(__VA_ARGS__)
