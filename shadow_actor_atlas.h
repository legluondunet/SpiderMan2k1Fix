#ifndef SPIDER_SHADOW_ACTOR_ATLAS_H
#define SPIDER_SHADOW_ACTOR_ATLAS_H
#include "shadow_actor_upload.h"

/* One 128x128 tile per existing shadow slot. Filtering stays linear.
 * Empty borders on BOTH sides of every tile boundary make a sample
 * exactly on a seam transparent even with wrap addressing. */
enum { SA_ATLAS_COLS=4, SA_ATLAS_ROWS=2,
       SA_ATLAS_W=SA_ATLAS_COLS*SA_MASK_SIZE, SA_ATLAS_H=SA_ATLAS_ROWS*SA_MASK_SIZE,
       SA_ATLAS_TILES=SA_ATLAS_COLS*SA_ATLAS_ROWS, SA_ATLAS_STRIDE=28 };
static inline int sa_atlas_safe(const uint8_t *alpha){
  if(!alpha)return 0;
  for(unsigned i=0;i<SA_MASK_SIZE;++i){
    if(alpha[i] || alpha[(SA_MASK_SIZE-1u)*SA_MASK_SIZE+i] ||
       alpha[i*SA_MASK_SIZE] || alpha[i*SA_MASK_SIZE+SA_MASK_SIZE-1u])return 0;
  }
  return 1;
}
/* Private copy of a verified FVF 0x144 fan: XYZRHW, diffuse, one UV pair.
 * Reject unbounded or nonfinite UVs before touching the destination. */
static inline int sa_atlas_vertices(void *out,const void *in,unsigned count,unsigned tile){
  const uint8_t *src=(const uint8_t*)in;
  uint8_t *dst=(uint8_t*)out;
  float uv[8][2];
  if(!out || !in || count<3u || count>8u || tile>=SA_ATLAS_TILES)return 0;
  for(unsigned i=0;i<count;++i){
    memcpy(uv[i],src+i*SA_ATLAS_STRIDE+20u,8u);
    if(!(uv[i][0]>=0.f && uv[i][0]<=1.f && uv[i][1]>=0.f && uv[i][1]<=1.f))return 0;
  }
  for(unsigned i=0;i<count;++i){
    uv[i][0]=(uv[i][0]+(float)(tile%SA_ATLAS_COLS))/SA_ATLAS_COLS;
    uv[i][1]=(uv[i][1]+(float)(tile/SA_ATLAS_COLS))/SA_ATLAS_ROWS;
    memcpy(dst+i*SA_ATLAS_STRIDE,src+i*SA_ATLAS_STRIDE,20u);
    memcpy(dst+i*SA_ATLAS_STRIDE+20u,uv[i],8u);
  }
  return 1;
}
static inline void sa_atlas_write(void *dst,size_t pitch,const uint8_t *alpha,uint32_t rgb,unsigned tile){
  const SAUploadRect full={0,0,SA_MASK_SIZE,SA_MASK_SIZE};
  if(!dst || !alpha || tile>=SA_ATLAS_TILES || pitch<SA_ATLAS_W*4u)return;
  uint8_t *base=(uint8_t*)dst+(tile/SA_ATLAS_COLS)*SA_MASK_SIZE*pitch+
                 (tile%SA_ATLAS_COLS)*SA_MASK_SIZE*4u;
  sa_upload_write(base,pitch,alpha,rgb,full);
}
#endif
