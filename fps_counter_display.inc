/* One small cached opaque surface, no GetDC on the game backbuffer.
 * Redraw only when the half-second presentation rate changes. The tiny
 * blit is inside the existing before-PRIMARY presentation order. */
#include "fps_counter_policy.h"
enum { SPIDER_FPS_WIDTH=104, SPIDER_FPS_HEIGHT=28 };
static int spider_fps_show;
static SpiderFPSCounter spider_fps_counter;
static IDirectDrawSurface7 *spider_fps_surface,*spider_fps_back;
static unsigned spider_fps_drawn;
static int spider_fps_system_memory,spider_fps_disabled;
static void spider_fps_release_surface(void){
  if(spider_fps_surface)IDirectDrawSurface7_Release(spider_fps_surface);
  spider_fps_surface=NULL;spider_fps_back=NULL;spider_fps_drawn=0;
}
static int spider_fps_create_surface(IDirectDrawSurface7 *back,int system_memory){
  IDirectDraw7 *dd=NULL;DDSURFACEDESC2 d;HRESULT hr;
  if(FAILED(IDirectDrawSurface7_GetDDInterface(back,(void**)&dd))||!dd)return 0;
  memset(&d,0,sizeof(d));d.dwSize=sizeof(d);
  d.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT;
  d.dwWidth=SPIDER_FPS_WIDTH;d.dwHeight=SPIDER_FPS_HEIGHT;
  d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|(system_memory?DDSCAPS_SYSTEMMEMORY:DDSCAPS_VIDEOMEMORY);
  hr=IDirectDraw7_CreateSurface(dd,&d,&spider_fps_surface,NULL);
  IDirectDraw7_Release(dd);
  if(FAILED(hr)||!spider_fps_surface){spider_fps_release_surface();return 0;}
  spider_fps_back=back;return 1;
}
static int spider_fps_paint(unsigned fps){
  HDC dc=NULL;HFONT font=NULL;HGDIOBJ old=NULL;RECT r={0,0,SPIDER_FPS_WIDTH,SPIDER_FPS_HEIGHT};
  char label[16];int ok;
  if(FAILED(IDirectDrawSurface7_GetDC(spider_fps_surface,&dc))||!dc)return 0;
  font=CreateFontA(-18,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
    CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH|FF_SWISS,"Segoe UI");
  if(font)old=SelectObject(dc,font);
  FillRect(dc,&r,(HBRUSH)GetStockObject(BLACK_BRUSH));
  SetTextColor(dc,RGB(255,255,255));SetBkMode(dc,TRANSPARENT);
  snprintf(label,sizeof(label),"%u FPS",fps);
  ok=DrawTextA(dc,label,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX)>0;
  if(old && old!=HGDI_ERROR)SelectObject(dc,old);
  if(font)DeleteObject(font);
  if(FAILED(IDirectDrawSurface7_ReleaseDC(spider_fps_surface,dc)))ok=0;
  if(ok)spider_fps_drawn=fps;
  return ok;
}
static void spider_fps_display(IDirectDrawSurface7 *back,unsigned w,unsigned h){
  unsigned fps=spider_fps_counter.fps;
  if(!spider_fps_show || spider_fps_disabled || !fps || !back || !original_blt || w<200u || h<150u)return;
  if(spider_fps_back!=back || (spider_fps_surface && IDirectDrawSurface7_IsLost(spider_fps_surface)!=DD_OK)){
    spider_fps_release_surface();
  }
  if(!spider_fps_surface && !spider_fps_create_surface(back,spider_fps_system_memory)){
    if(spider_fps_system_memory || !spider_fps_create_surface(back,1))goto fail;
    spider_fps_system_memory=1;
  }
  if(fps!=spider_fps_drawn && !spider_fps_paint(fps)){
    if(spider_fps_system_memory)goto fail;
    spider_fps_release_surface();
    spider_fps_system_memory=1;
    if(!spider_fps_create_surface(back,1) || !spider_fps_paint(fps))goto fail;
  }
  /* Counter is outside the HUD, anchored to the physical top-right. */
  unsigned scale=h>=2160u?2u:1u,margin=12u*scale;
  RECT src={0,0,SPIDER_FPS_WIDTH,SPIDER_FPS_HEIGHT};
  RECT dst={(LONG)(w-margin-SPIDER_FPS_WIDTH*scale),(LONG)margin,
            (LONG)(w-margin),(LONG)(margin+SPIDER_FPS_HEIGHT*scale)};
  if(FAILED(original_blt(back,&dst,spider_fps_surface,&src,DDBLT_WAIT,NULL)))goto fail;
  return;
fail:
  spider_fps_release_surface();spider_fps_disabled=1;
  log_line("SHOW-FPS: small overlay surface unavailable; disabled for session, game presentation unchanged");
}
