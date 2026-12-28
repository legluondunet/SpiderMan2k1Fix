#include "../../shadow_actor_upload.h"
#include <assert.h>
#include <stdio.h>
enum { PITCH=SA_MASK_SIZE*4+32 };
static uint8_t old[SA_MASK_SIZE*SA_MASK_SIZE],next[sizeof(old)];
static uint8_t expected[SA_MASK_SIZE*PITCH],actual[sizeof(expected)];
static const SAUploadRect full={0,0,SA_MASK_SIZE,SA_MASK_SIZE};
static void verify(unsigned wanted,unsigned valid,unsigned same_rgb,unsigned allow,unsigned old_rgb,unsigned rgb){
  SAUploadRect p;
  memset(expected,0x5c,sizeof(expected));memset(actual,0x5c,sizeof(actual));
  sa_upload_write(actual,PITCH,old,old_rgb,full);
  sa_upload_write(expected,PITCH,next,rgb,full);
  unsigned mode=sa_upload_plan(old,next,valid,same_rgb,allow,&p);
  assert(mode==wanted);
  if(mode!=SA_UPLOAD_NONE)
    sa_upload_write(actual+p.y0*PITCH+p.x0*4,PITCH,next,rgb,p);
  assert(!memcmp(expected,actual,sizeof(actual)));
}
int main(void){
  const unsigned rgb=0x18394au;
  verify(SA_UPLOAD_NONE,1,1,1,rgb,rgb);
  verify(SA_UPLOAD_FULL,0,1,1,rgb,rgb);
  verify(SA_UPLOAD_FULL,1,0,1,rgb,0x202020);
  /* A moving silhouette must erase the previous shape too, including
   * unaligned edges. The update covers old and new alpha, not only new. */
  for(unsigned y=29;y<53;++y)for(unsigned x=13;x<40;++x)old[y*SA_MASK_SIZE+x]=90;
  for(unsigned y=31;y<55;++y)for(unsigned x=18;x<44;++x)next[y*SA_MASK_SIZE+x]=75;
  SAUploadRect p;
  assert(sa_upload_plan(old,next,1,1,1,&p)==SA_UPLOAD_PARTIAL);
  assert(p.x0==12 && p.y0==28 && p.x1==44 && p.y1==56);
  verify(SA_UPLOAD_PARTIAL,1,1,1,rgb,rgb);
  verify(SA_UPLOAD_FULL,1,1,0,rgb,rgb);
  memset(next,255,sizeof(next));verify(SA_UPLOAD_FULL,1,1,1,rgb,rgb);
  memset(old,0,sizeof(old));memset(next,0,sizeof(next));
  next[sizeof(next)-1]=1;verify(SA_UPLOAD_PARTIAL,1,1,1,rgb,rgb);
  assert(sa_upload_plan(old,next,1,1,1,&p)==SA_UPLOAD_PARTIAL);
  assert(p.x0==124 && p.y0==124 && p.x1==128 && p.y1==128);
  /* Random changes of arbitrary alpha and small regions, testing
   * both corners, padded pitch, and all bytes outside the rectangle. */
  uint32_t rng=9567;
  for(unsigned test=0;test<240;++test){
    for(unsigned i=0;i<sizeof(old);++i){rng=rng*1664525u+1013904223u;old[i]=(uint8_t)(rng>>24);}
    memcpy(next,old,sizeof(next));
    unsigned x0=(test*7u)%SA_MASK_SIZE,y0=(test*19u)%SA_MASK_SIZE;
    unsigned x1=x0+1u+(test*11u)%(SA_MASK_SIZE-x0),y1=y0+1u+(test*13u)%(SA_MASK_SIZE-y0);
    for(unsigned y=y0;y<y1;++y)for(unsigned x=x0;x<x1;++x)next[y*SA_MASK_SIZE+x]^=0xff;
    unsigned mode=sa_upload_plan(old,next,1,1,1,&p);
    assert(mode==SA_UPLOAD_FULL || mode==SA_UPLOAD_PARTIAL);
    verify(mode,1,1,1,rgb,rgb);
  }
  puts("shadow upload: dirty rect, old-pixel clearing, RGB, padded pitch and full fallback OK");
  return 0;
}
