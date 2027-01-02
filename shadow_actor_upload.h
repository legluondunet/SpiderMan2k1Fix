#ifndef SPIDER_SHADOW_ACTOR_UPLOAD_H
#define SPIDER_SHADOW_ACTOR_UPLOAD_H
#include "shadow_actor_projection.h"
#include <stddef.h>
/* An alpha texture belongs to one slot and has constant RGB. Use a
 * conservative, four-texel-aligned rectangle covering every changed
 * alpha, including texels that must be cleared. End coordinates are
 * exclusive, just as a Win32 RECT. */
typedef struct {unsigned x0,y0,x1,y1;} SAUploadRect;
enum { SA_UPLOAD_NONE, SA_UPLOAD_FULL, SA_UPLOAD_PARTIAL };
static inline unsigned sa_upload_area(SAUploadRect r){
  return (r.x1-r.x0)*(r.y1-r.y0);
}
static inline unsigned sa_upload_plan(const uint8_t *old,const uint8_t *next,
    unsigned valid,unsigned same_rgb,unsigned allow_partial,SAUploadRect *out){
  *out=(SAUploadRect){0,0,SA_MASK_SIZE,SA_MASK_SIZE};
  if(!valid || !same_rgb)return SA_UPLOAD_FULL;
  if(!memcmp(old,next,SA_MASK_SIZE*SA_MASK_SIZE))return SA_UPLOAD_NONE;
  if(!allow_partial)return SA_UPLOAD_FULL;
  SAUploadRect r={SA_MASK_SIZE,SA_MASK_SIZE,0,0};
  for(unsigned y=0;y<SA_MASK_SIZE;++y){
    const uint8_t *a=old+y*SA_MASK_SIZE,*b=next+y*SA_MASK_SIZE;
    if(!memcmp(a,b,SA_MASK_SIZE))continue;
    if(y<r.y0)r.y0=y;
    r.y1=y+1;
    for(unsigned x=0;x<r.x0;++x)if(a[x]!=b[x]){r.x0=x;break;}
    for(unsigned x=SA_MASK_SIZE;x>r.x1;--x)if(a[x-1]!=b[x-1]){r.x1=x;break;}
  }
  /* A match was ruled out above. Align conservatively for drivers and
   * avoid the partial-lock path when savings would be relatively small. */
  r.x0&=~3u;r.y0&=~3u;r.x1=(r.x1+3u)&~3u;r.y1=(r.y1+3u)&~3u;
  if(r.x0>=r.x1 || r.y0>=r.y1 || r.x1>SA_MASK_SIZE || r.y1>SA_MASK_SIZE ||
     sa_upload_area(r)>SA_MASK_SIZE*SA_MASK_SIZE*3u/4u)return SA_UPLOAD_FULL;
  *out=r;return SA_UPLOAD_PARTIAL;
}
/* dst is the start of the locked rectangle, not necessarily the start
 * of the entire texture. Pitch may include padding. No writes outside
 * the supplied rect. Match the old full A8R8G8B8 byte-for-byte. */
static inline void sa_upload_write(void *dst,size_t pitch,const uint8_t *alpha,
    uint32_t rgb,SAUploadRect r){
  uint8_t *base=dst;
  for(unsigned y=r.y0;y<r.y1;++y){
    uint8_t *row=base+(size_t)(y-r.y0)*pitch;
    for(unsigned x=r.x0;x<r.x1;++x){
      uint32_t pixel=((uint32_t)alpha[y*SA_MASK_SIZE+x]<<24)|rgb;
      memcpy(row+(size_t)(x-r.x0)*4,&pixel,4);
    }
  }
}
#endif
