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
/* S3. Keep the physical contents of the *last successful upload* separate
 * from the resident bits. Staging a change invalidates residency, but the
 * old pixels still need clearing if their tile goes inactive. Use a single
 * rectangular lock. Entire tiles inside the rectangle are always written. */
static inline SAUploadRect sa_atlas_region(unsigned written,unsigned resident,unsigned live){
  unsigned changes=(live&~resident)|(written&~live);
  SAUploadRect r={SA_ATLAS_W,SA_ATLAS_H,0,0};
  for(unsigned i=0;i<SA_ATLAS_TILES;++i)if(changes&(1u<<i)){
    unsigned x=i%SA_ATLAS_COLS*SA_MASK_SIZE,y=i/SA_ATLAS_COLS*SA_MASK_SIZE;
    if(x<r.x0)r.x0=x;
    if(y<r.y0)r.y0=y;
    if(x+SA_MASK_SIZE>r.x1)r.x1=x+SA_MASK_SIZE;
    if(y+SA_MASK_SIZE>r.y1)r.y1=y+SA_MASK_SIZE;
  }
  if(!written || r.x0>=r.x1 || r.y0>=r.y1)return (SAUploadRect){0,0,SA_ATLAS_W,SA_ATLAS_H};
  return r;
}
static inline void sa_atlas_pixel(uint8_t *dst,uint32_t value){
  memcpy(dst,&value,4);
}
/* Visit the locked memory in scanline order. Four transparent texels
 * share the RGB fill. Keep unaligned pitches and the x86 scalar build. */
static inline void sa_atlas_write_region(void *dst,size_t pitch,const uint8_t *tiles[SA_ATLAS_TILES],
    uint32_t rgb,SAUploadRect r){
  for(unsigned y=r.y0;y<r.y1;++y){
    uint8_t *row=(uint8_t*)dst+(y-r.y0)*pitch;
    unsigned first=y/SA_MASK_SIZE*SA_ATLAS_COLS;
    for(unsigned x=r.x0;x<r.x1;x+=SA_MASK_SIZE){
      uint8_t *out=row+(x-r.x0)*4u;
      const uint8_t *src=tiles[first+x/SA_MASK_SIZE]+(y%SA_MASK_SIZE)*SA_MASK_SIZE;
      for(unsigned j=0;j<SA_MASK_SIZE;j+=4){
        uint32_t a=sa_u32(src+j);
        uint8_t *d=out+4*j;
        if(!a){
          sa_atlas_pixel(d,rgb);sa_atlas_pixel(d+4,rgb);
          sa_atlas_pixel(d+8,rgb);sa_atlas_pixel(d+12,rgb);
        }
        else{
          sa_atlas_pixel(d,rgb|((uint32_t)src[j]<<24));
          sa_atlas_pixel(d+4,rgb|((uint32_t)src[j+1]<<24));
          sa_atlas_pixel(d+8,rgb|((uint32_t)src[j+2]<<24));
          sa_atlas_pixel(d+12,rgb|((uint32_t)src[j+3]<<24));
        }
      }
    }
  }
}
#endif
