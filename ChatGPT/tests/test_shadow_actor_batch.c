/* Compile the real scheduling/transfer code against a small DirectDraw mock. */
#include "../../shadow_actor_atlas.h"
#include <assert.h>
#include <stdio.h>
typedef int32_t LONG;
typedef struct {LONG left,top,right,bottom;} RECT;
enum { SA_VISUAL_CAP=SA_ATLAS_TILES, DD_OK=0, DDLOCK_WAIT=1, DDLOCK_WRITEONLY=2 };
typedef struct {int lost;} IDirectDrawSurface7;
typedef struct {unsigned dwSize,dwWidth,dwHeight;int lPitch;void *lpSurface;} DDSURFACEDESC2;
typedef struct {
  uintptr_t quad; LONG flip;
  uint8_t alpha[SA_MASK_SIZE*SA_MASK_SIZE],staged[SA_MASK_SIZE*SA_MASK_SIZE];
  unsigned staged_safe,staged_valid,alpha_valid,alpha_rgb,individual_ready;
} SAVisualSlot;
static SAVisualSlot shadow_visual_slots[SA_VISUAL_CAP];
static unsigned shadow_atlas_s3,shadow_atlas_written,shadow_atlas_partial,shadow_atlas_retry;
static unsigned shadow_s6_pairs,shadow_s6_pair_opportunities,shadow_s6_pair_uploads;
static LONG shadow_s6_pair_flip=-1;
static uint64_t shadow_atlas_texels,shadow_atlas_ticks[3];
static unsigned shadow_atlas_samples;
static unsigned shadow_atlas_resident,shadow_atlas_uploads,shadow_atlas_grouped,shadow_atlas_failed;
static uint32_t shadow_atlas_rgb,shadow_hd_rgb8=0x203040;
static LONG shadow_atlas_flip=-1;
static IDirectDrawSurface7 storage,*shadow_atlas_surface;
static unsigned locks,unlocks,releases,individual,fail;
static uint32_t pixels[SA_ATLAS_H][SA_ATLAS_W];
static unsigned partial_locks,region_size;
static RECT locked_rect;
static int locked,partial;
#define FAILED(hr) ((hr)<0)
#define IDirectDrawSurface7_IsLost(s) ((s)->lost)
#define IDirectDrawSurface7_Release(s) ((void)(s),++releases)
static int IDirectDrawSurface7_Lock(IDirectDrawSurface7 *s,RECT *r,DDSURFACEDESC2 *d,unsigned flags,void *h){
  assert(s==&storage && !h && !locked && flags==(DDLOCK_WAIT|DDLOCK_WRITEONLY));
  ++locks;
  d->dwWidth=SA_ATLAS_W;d->dwHeight=SA_ATLAS_H;d->lpSurface=pixels;
  d->lPitch=fail==3?1:(int)sizeof(pixels[0]);
  partial=r!=NULL;
  if(r){
    ++partial_locks;
    assert(shadow_atlas_s3 && r->top>=0 && r->left>=0 && r->bottom<=SA_ATLAS_H && r->right<=SA_ATLAS_W);
    assert(r->top<r->bottom && r->left<r->right);
    locked_rect=*r;
    if(fail==5)return -1;
    if(fail==6)d->lPitch=1;
    d->lpSurface=&pixels[r->top][r->left];
    if(region_size){d->dwWidth=r->right-r->left;d->dwHeight=r->bottom-r->top;}
    if(fail==7)d->dwWidth=1;
  }
  if(fail==2)return -1;
  locked=1;return 0;
}
static int IDirectDrawSurface7_Unlock(IDirectDrawSurface7 *s,RECT *r){
  assert(s==&storage && locked && partial==(r!=NULL));
  assert(!r || !memcmp(&locked_rect,r,sizeof(*r)));
  locked=0;++unlocks;return fail==4?-1:0;
}
static int shadow_visual_lock_valid(const DDSURFACEDESC2 *d,unsigned width){
  return d->lpSurface && d->lPitch>=(int)width*4;
}
static int shadow_visual_create_texture(IDirectDrawSurface7 *source,unsigned w,unsigned h,IDirectDrawSurface7 **out){
  assert(!source && w==SA_ATLAS_W && h==SA_ATLAS_H);
  if(fail==1)return 0;
  storage.lost=0;*out=&storage;return 1;
}
static int shadow_visual_upload(SAVisualSlot *s,IDirectDrawSurface7 *source,const uint8_t *alpha){
  assert(!source && alpha==s->staged);++individual;
  memcpy(s->alpha,alpha,sizeof(s->alpha));s->alpha_valid=1;s->alpha_rgb=shadow_hd_rgb8;
  return 1;
}
static void log_line(const char *msg){(void)msg;}
static uint64_t shadow_visual_clock(LONG flip){return (unsigned)flip;}
static void shadow_visual_time(unsigned stage,uint64_t t,LONG flip){assert(stage==2 && t==(uint64_t)flip);}
#include "../../shadow_actor_batch.inc"
static void stage(unsigned i,LONG frame,unsigned data){
  uint8_t alpha[SA_MASK_SIZE*SA_MASK_SIZE]={0};
  SAVisualSlot *s=shadow_visual_slots+i;
  s->quad=i+1;s->flip=frame;s->individual_ready=0;
  alpha[SA_MASK_SIZE+5]=(uint8_t)data;
  shadow_atlas_stage(s,alpha);
}
static void stage_row(LONG f,unsigned base){
  for(unsigned i=4;i<8;i++)stage(i,f,base+i);
  shadow_atlas_flush(f,NULL);
}
static void test_regions(void){
  shadow_atlas_drop();shadow_atlas_s3=1;shadow_atlas_failed=0;fail=0;
  stage_row(200,40);
  assert(shadow_atlas_written==240 && !partial_locks && pixels[0][0]==shadow_hd_rgb8);
  uint64_t before=shadow_atlas_texels;
  for(unsigned i=5;i<8;i++)stage(i,201,60+i);
  stage(4,201,44);
  shadow_atlas_flush(201,NULL);
  assert(partial_locks==1 && locked_rect.left==128 && locked_rect.top==128);
  assert(shadow_atlas_texels-before==3*128*128 && shadow_atlas_partial==1);
  assert(pixels[129][5]==(shadow_hd_rgb8|44u<<24));
  assert(pixels[129][389]==(shadow_hd_rgb8|67u<<24));
  /* A late update removes residency but leaves old pixels on the surface.
   * The next flush must clear them, even though the tile is now inactive. */
  stage(4,201,99);shadow_atlas_flush(201,NULL);
  assert(shadow_atlas_resident==224 && shadow_atlas_written==240);
  region_size=1;
  for(unsigned i=5;i<8;i++)stage(i,202,70+i);
  shadow_atlas_flush(202,NULL);
  assert(shadow_atlas_written==224 && locked_rect.left==0 && locked_rect.top==128);
  assert(pixels[129][5]==shadow_hd_rgb8 && pixels[129][389]==(shadow_hd_rgb8|77u<<24));
  shadow_hd_rgb8=0x112233;
  stage_row(203,20);
  assert(partial_locks==2 && pixels[0][0]==shadow_hd_rgb8);
  storage.lost=1;memset(pixels,0xff,sizeof(pixels));
  stage_row(204,30);
  assert(partial_locks==2 && pixels[0][0]==shadow_hd_rgb8);
  for(fail=5;fail<=7;fail++){
    unsigned prev=locks,u=unlocks;
    shadow_atlas_retry=0;
    stage_row(210+2*fail,10*fail);
    assert(!shadow_atlas_failed && shadow_atlas_retry==1 && locks==prev+2);
    assert(unlocks==u+1+(fail!=5) && !locked && !partial);
    assert(pixels[129][5]==(shadow_hd_rgb8|((10*fail+4)<<24)));
    stage_row(211+2*fail,90);
    assert(locks==prev+3 && !partial);
  }
  unsigned prev=locks;
  fail=4;shadow_atlas_retry=0;
  stage_row(230,40);
  assert(locks==prev+1 && partial && shadow_atlas_failed && !shadow_atlas_resident && !shadow_atlas_written);
  assert(shadow_atlas_samples==shadow_atlas_uploads);
}
static void check_pixels(unsigned live){
  assert(shadow_atlas_written==live && shadow_atlas_resident==live);
  for(unsigned i=0;i<SA_VISUAL_CAP;i++){
    const uint8_t *src=shadow_visual_slots[i].staged;
    for(unsigned y=0;y<SA_MASK_SIZE;y++)for(unsigned x=0;x<SA_MASK_SIZE;x++){
      unsigned a=(live&(1u<<i))?src[y*SA_MASK_SIZE+x]:0;
      assert(pixels[(i/SA_ATLAS_COLS)*SA_MASK_SIZE+y][(i%SA_ATLAS_COLS)*SA_MASK_SIZE+x]
             ==(shadow_hd_rgb8|(a<<24)));
    }
  }
}
static void test_pairs(void){
  LONG f=300;
  unsigned before=locks,op=shadow_s6_pair_opportunities,up=shadow_s6_pair_uploads;
  shadow_atlas_drop();shadow_atlas_failed=shadow_atlas_retry=fail=0;
  shadow_atlas_s3=1;shadow_s6_pairs=0;
  memset(shadow_visual_slots,0,sizeof(shadow_visual_slots));
  /* The comparison mode observes a pair but still requires three changes. */
  stage(0,f,10);stage(1,f,11);shadow_atlas_flush(f,NULL);
  assert(shadow_s6_pair_flip==f && shadow_s6_pair_opportunities==op+1);
  assert(locks==before && shadow_s6_pair_uploads==up);
  ++f;
  stage(0,f,10);stage(1,f,11);stage(2,f,12);shadow_atlas_flush(f++,NULL);
  assert(locks==before+1 && shadow_s6_pair_opportunities==op+1 && shadow_s6_pair_uploads==up);
  shadow_s6_pairs=1;
  for(unsigned a=0;a<SA_VISUAL_CAP;a++)for(unsigned b=a+1;b<SA_VISUAL_CAP;b++){
    unsigned pair=(1u<<a)|(1u<<b);
    shadow_atlas_drop();
    for(unsigned j=0;j<2;j++,f++){
      unsigned u=unlocks;
      before=locks;op=shadow_s6_pair_opportunities;up=shadow_s6_pair_uploads;
      stage(a,f,20+j);stage(b,f,40+j);
      shadow_atlas_flush(f,NULL);shadow_atlas_flush(f,NULL);
      assert(locks==before+1 && unlocks==u+1 && !locked);
      assert(shadow_s6_pair_flip==f && shadow_s6_pair_opportunities==op+1);
      assert(shadow_s6_pair_uploads==up+1);
      check_pixels(pair);
    }
  }
  /* A single change invalidates only its tile. Even two nonresident
   * tiles need just one transfer if one individual texture is current. */
  stage(6,f,39);stage(7,f,40);shadow_atlas_flush(f++,NULL);
  check_pixels((1u<<6)|(1u<<7));
  before=locks;op=shadow_s6_pair_opportunities;up=shadow_s6_pair_uploads;
  stage(6,f,50);stage(7,f,40);shadow_atlas_flush(f,NULL);
  assert(shadow_atlas_resident==(1u<<7));
  assert(shadow_atlas_single(shadow_visual_slots+6,NULL,f));
  ++f;
  stage(6,f,50);stage(7,f,51);shadow_atlas_flush(f++,NULL);
  assert(!shadow_atlas_resident && locks==before && shadow_s6_pair_opportunities==op);
  /* Neither an unsafe tile nor a stale tile can force a pair upload. */
  uint8_t edge[SA_MASK_SIZE*SA_MASK_SIZE]={1};
  stage(1,f,12);stage(2,f,13);shadow_atlas_stage(shadow_visual_slots+2,edge);
  shadow_atlas_flush(f++,NULL);
  assert(locks==before && shadow_s6_pair_opportunities==op);
  stage(1,f,14);stage(2,f,15);shadow_atlas_flush(f++,NULL);
  assert(locks==before+1 && shadow_s6_pair_uploads==up+1);
  check_pixels(6u); /* previous nonresident tiles must also be erased */
  /* A failed full lock must leave both individual paths usable. */
  storage.lost=1;fail=2;
  stage(1,f,16);stage(2,f,17);shadow_atlas_flush(f,NULL);
  assert(shadow_atlas_failed && !shadow_atlas_resident && shadow_s6_pair_flip==f);
  assert(shadow_s6_pair_opportunities==op+2 && shadow_s6_pair_uploads==up+1);
  for(unsigned i=1;i<=2;++i){
    assert(shadow_atlas_single(shadow_visual_slots+i,NULL,f));
    assert(shadow_visual_slots[i].alpha[133]==15+i);
  }
}
int main(void){
  memset(pixels,255,sizeof(pixels));
  for(unsigned i=0;i<7;++i)stage(i,100,10+i);
  for(unsigned j=0;j<28;++j)shadow_atlas_flush(100,NULL);
  assert(locks==1 && unlocks==1 && shadow_atlas_resident==127 && shadow_atlas_grouped==7);
  for(unsigned i=0;i<8;++i)
    assert(pixels[(i/4)*128+1][(i%4)*128+5]==(shadow_hd_rgb8|((i==7?0u:10u+i)<<24)));
  for(unsigned i=0;i<7;++i)stage(i,101,10+i);
  shadow_atlas_flush(101,NULL);
  assert(locks==1 && shadow_atlas_resident==127);
  /* One late change must invalidate just its own tile. */
  stage(2,101,77);shadow_atlas_flush(101,NULL);
  assert(locks==1 && shadow_atlas_resident==123);
  for(unsigned i=0;i<4;++i)assert(shadow_atlas_single(shadow_visual_slots+2,NULL,101));
  assert(individual==1 && shadow_visual_slots[2].alpha[133]==77);
  for(unsigned i=0;i<7;++i)stage(i,102,10+i);
  shadow_atlas_flush(102,NULL);
  assert(locks==1 && shadow_atlas_resident==123);
  shadow_hd_rgb8=42;
  for(unsigned i=0;i<7;++i)stage(i,103,10+i);
  shadow_atlas_flush(103,NULL);
  assert(locks==2 && shadow_atlas_resident==127 && pixels[1][5]==(42u|10u<<24));
  /* Loss and a nontransparent border cannot leave a stale active tile. */
  storage.lost=1;
  for(unsigned i=0;i<7;++i)stage(i,104,10+i);
  uint8_t edge[SA_MASK_SIZE*SA_MASK_SIZE]={90};
  shadow_atlas_stage(shadow_visual_slots,edge);
  shadow_atlas_flush(104,NULL);
  assert(releases==1 && locks==3 && shadow_atlas_resident==126 && pixels[0][0]==42u);
  assert(shadow_atlas_uploads==3);
  for(fail=1;fail<=4;++fail){
    unsigned before=unlocks;
    LONG f=105+(LONG)fail;
    shadow_atlas_drop();shadow_atlas_failed=0;
    for(unsigned i=0;i<4;++i)stage(i,f,100+i);
    shadow_atlas_flush(f,NULL);
    assert(shadow_atlas_failed && !shadow_atlas_resident);
    assert(unlocks==before+(fail>2));
    assert(shadow_atlas_single(shadow_visual_slots,NULL,f));
    assert(shadow_visual_slots[0].alpha[133]==100);
  }
  test_regions();
  test_pairs();
  puts("shadow batch: one lock, reuse, late change, regions, pairs, loss, RGB and driver refusals OK");
}
