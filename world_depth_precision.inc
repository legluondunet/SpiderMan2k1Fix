/* Independent high-precision depth-surface experiment. Use the actual
 * successful menu device class to enumerate its supported Z formats,
 * then request a higher-precision gameplay depth buffer only. */
typedef struct {DDPIXELFORMAT best;unsigned bits;} WorldDepthFormatChoice;
static unsigned world_depth_mask_bits(DWORD mask){
  unsigned bits=0;while(mask){bits+=(unsigned)(mask&1u);mask>>=1;}return bits;
}
static HRESULT CALLBACK world_depth_enum_format(LPDDPIXELFORMAT pf,LPVOID opaque){
  WorldDepthFormatChoice *choice=(WorldDepthFormatChoice*)opaque;
  unsigned bits;
  if(!pf || pf->dwSize!=sizeof(*pf) || !(pf->dwFlags&DDPF_ZBUFFER) ||
     (pf->dwFlags&DDPF_STENCILBUFFER) || pf->dwStencilBitMask)return D3DENUMRET_OK;
  bits=world_depth_mask_bits(pf->dwZBitMask);
  if((bits==24u || bits==32u) && bits>choice->bits &&
      pf->dwZBufferBitDepth>=bits){
    choice->best=*pf;choice->bits=bits;
  }
  return D3DENUMRET_OK;
}
static HRESULT world_depth_create_surface(void *self,DDSURFACEDESC2 *desc,
    IDirectDrawSurface7 **out,IUnknown *outer){
  IDirect3D7 *d3d=NULL;
  WorldDepthFormatChoice choice;
  DDSURFACEDESC2 request;
  IDirectDrawSurface7 *candidate=NULL;
  DDPIXELFORMAT actual;
  HRESULT hr;
  char msg[200];
  if(!world_depth_precision_trial || !world_depth_device_class_known ||
     InterlockedCompareExchange(&menu_upscale_active,0,0)!=0 ||
     !desc || !out || outer || !(desc->ddsCaps.dwCaps&DDSCAPS_ZBUFFER) ||
     !(desc->dwFlags&DDSD_PIXELFORMAT) ||
     !(desc->ddpfPixelFormat.dwFlags&DDPF_ZBUFFER) ||
     (desc->ddpfPixelFormat.dwFlags&DDPF_STENCILBUFFER) ||
     world_depth_mask_bits(desc->ddpfPixelFormat.dwZBitMask)!=16u)
    return original_surface_create(self,desc,out,outer);
  memset(&choice,0,sizeof(choice));
  hr=original_dd_query(self,&IID_IDirect3D7,(void**)&d3d);
  if(FAILED(hr) || !d3d){
    if(d3d)IDirect3D7_Release(d3d);
    log_line("WORLD-DEPTH-PRECISION: FALLBACK no D3D7 interface");
    return original_surface_create(self,desc,out,outer);
  }
  hr=IDirect3D7_EnumZBufferFormats(d3d,&world_depth_device_class,
                                 world_depth_enum_format,&choice);
  IDirect3D7_Release(d3d);
  if(FAILED(hr) || !choice.bits){
    log_line("WORLD-DEPTH-PRECISION: FALLBACK no enumerated non-stencil 24/32-bit format");
    return original_surface_create(self,desc,out,outer);
  }
  request=*desc;request.ddpfPixelFormat=choice.best;
  hr=original_surface_create(self,&request,&candidate,NULL);
  memset(&actual,0,sizeof(actual));actual.dwSize=sizeof(actual);
  if(SUCCEEDED(hr) && candidate &&
     SUCCEEDED(IDirectDrawSurface7_GetPixelFormat(candidate,&actual)) &&
     (actual.dwFlags&DDPF_ZBUFFER) && !(actual.dwFlags&DDPF_STENCILBUFFER) &&
     world_depth_mask_bits(actual.dwZBitMask)>=24u){
    *out=candidate;
    snprintf(msg,sizeof(msg),"WORLD-DEPTH-PRECISION: CREATED requested=%u actual=%u mask=%08lX",
             choice.bits,world_depth_mask_bits(actual.dwZBitMask),(unsigned long)actual.dwZBitMask);
    log_line(msg);return hr;
  }
  if(candidate)IDirectDrawSurface7_Release(candidate);
  snprintf(msg,sizeof(msg),"WORLD-DEPTH-PRECISION: FALLBACK higher-precision creation hr=%08lX; original surface",
           (unsigned long)hr);
  log_line(msg);
  return original_surface_create(self,desc,out,outer);
}
