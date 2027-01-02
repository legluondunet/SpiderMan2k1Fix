#include "../../shadow_actor_projection.h"
#include <assert.h>
#include <stdio.h>
typedef int32_t LONG;
enum { SA_VISUAL_CAP=8, DD_OK=0 };
typedef struct {
  uintptr_t cached_quad,cached_owner,quad;
  LONG flip;
  unsigned cache_valid,cached_pickup,cached_clip,staged_valid,alpha_valid,alpha_rgb,nv,nt;
  int *texture;
  int32_t corners[4][3];
  SA3 vertices[4];
  SATri triangles[2];
} SAVisualSlot;
typedef struct {uintptr_t owner,receivers[2];} ShadowMeshActor;
static ShadowMeshActor shadow_mesh_actors[SA_VISUAL_CAP];
static unsigned shadow_mesh_count,shadow_s8_reuse,shadow_s8_preserved,shadow_s8_vertical;
static unsigned shadow_atlas_mode=1,shadow_hd_rgb8;
static LONG shadow_mesh_flip;
static SAVisualSlot shadow_visual_slots[SA_VISUAL_CAP];
#define IDirectDrawSurface7_IsLost(s) (*(s))
#include "../../shadow_actor_reuse.inc"

static void check_slots(void){
  assert(shadow_visual_slot(42,1));
  for(unsigned i=0;i<SA_VISUAL_CAP;i++){
    SAVisualSlot *s=shadow_visual_slots+i;
    s->flip=10;s->cache_valid=1;s->cached_quad=s->quad=100+i;s->cached_owner=20+i;
    shadow_mesh_actors[i]=(ShadowMeshActor){20+i,{0,100+i}};
  }
  shadow_mesh_count=SA_VISUAL_CAP;shadow_mesh_flip=11;
  assert(!shadow_visual_slot(100,10));
  shadow_mesh_actors[2].receivers[1]=42;
  assert(shadow_visual_slot(42,11)==shadow_visual_slots); /* S7 */
  shadow_s8_reuse=1;
  assert(shadow_visual_slot(100,11)==shadow_visual_slots);
  assert(shadow_visual_slot(42,11)==shadow_visual_slots+2 && shadow_s8_preserved==1);
  shadow_visual_slots[2].flip=11;
  assert(shadow_visual_slot(42,11)==shadow_visual_slots); /* never overwrite a live tile */
  shadow_mesh_actors[7].owner++;
  assert(shadow_visual_slot(42,11)==shadow_visual_slots+7);
  assert(shadow_visual_slot(42,12)==shadow_visual_slots); /* stale capture */
  shadow_visual_slots[1].cache_valid=0;
  assert(shadow_visual_slot(42,11)==shadow_visual_slots+1);
}
static void check_masks(void){
  const int32_t floor[4][3]={{0,0,0},{409600,0,0},{0,0,409600},{409600,0,409600}};
  SAVisualSlot s={.cached_owner=1,.cached_quad=2,.cache_valid=1,.staged_valid=1,.nv=4,.nt=2};
  static SAGeometry g;
  g.nv=4;
  g.vertices[0]=(SA3){32,-1,18};g.vertices[1]=(SA3){80,-1,14};
  g.vertices[2]=(SA3){23,-1,61};g.vertices[3]=(SA3){70,-1,84};
  assert(sa_triangle(&g,0,1,2) && sa_triangle(&g,2,1,3));
  memcpy(s.vertices,g.vertices,sizeof(s.vertices));memcpy(s.triangles,g.triangles,sizeof(s.triangles));
  memcpy(s.corners,floor,sizeof(s.corners));
  assert(shadow_visual_same(&s,2,1,&g,floor,0,0) && !shadow_s8_vertical);
  SAProjection a,b;
  SAReceiverFit f,h;
  static uint8_t before[SA_MASK_SIZE*SA_MASK_SIZE],after[sizeof(before)];
  assert(sa_project_expanded_s7(&g,floor,before,&a,&f));
  for(unsigned n=0;n<64;n++){
    for(unsigned i=0;i<4;i++)g.vertices[i].y=-(float)(1u+(n+1)*(i+1));
    assert(shadow_visual_same(&s,2,1,&g,floor,0,0));
    assert(sa_project_expanded_s7(&g,floor,after,&b,&h));
    assert(!memcmp(before,after,sizeof(before)) && !memcmp(&f,&h,sizeof(f)));
    assert(a.work==b.work);
  }
  assert(shadow_s8_vertical==64);
  shadow_s8_reuse=0;assert(!shadow_visual_same(&s,2,1,&g,floor,0,0));shadow_s8_reuse=1;
  s.cached_pickup=1;assert(!shadow_visual_same(&s,2,1,&g,floor,1,0));s.cached_pickup=0;
  s.corners[3][1]=1;assert(!shadow_visual_same(&s,2,1,&g,s.corners,0,0));
  s.corners[3][1]=0;s.corners[1][1]=409600;
  assert(!shadow_visual_same(&s,2,1,&g,s.corners,0,0));s.corners[1][1]=0;
  assert(!shadow_visual_same(&s,2,2,&g,floor,0,0));
  assert(!shadow_visual_same(&s,3,1,&g,floor,0,0));
  assert(!shadow_visual_same(&s,2,1,&g,floor,0,1));
  g.vertices[3].x=nextafterf(70,0);
  assert(!shadow_visual_same(&s,2,1,&g,floor,0,0));g.vertices[3].x=70;
  g.vertices[1].z=nextafterf(14,32);
  assert(!shadow_visual_same(&s,2,1,&g,floor,0,0));g.vertices[1].z=14;
  g.triangles[1].a=0;assert(!shadow_visual_same(&s,2,1,&g,floor,0,0));g.triangles[1].a=2;
  s.staged_valid=0;assert(!shadow_visual_same(&s,2,1,&g,floor,0,0));
  shadow_atlas_mode=0;
  int lost=1;s.texture=&lost;s.alpha_valid=1;
  assert(!shadow_visual_same(&s,2,1,&g,floor,0,0));
  lost=0;assert(shadow_visual_same(&s,2,1,&g,floor,0,0));
}
int main(void){
  check_slots();check_masks();
  puts("shadow actor reuse: OK");
}
