/* Standalone regression test for overlapping silhouette triangles.
 * gcc -O2 -Wall -Wextra -Werror test_shadow_actor_overdraw.c -lm -o overdraw */
#include "../../shadow_actor_projection.h"
#include <assert.h>

static void check_union(SA2 a,SA2 b,SA2 c){
  enum { N=SA_MASK_SIZE };
  uint8_t expected[N*N],actual[N*N];
  if(sa_edge(a,b,c)<0.f){SA2 t=b;b=c;c=t;}
  int x0=(int)floorf(N*sa_max(0.f,sa_min(a.u,sa_min(b.u,c.u))));
  int y0=(int)floorf(N*sa_max(0.f,sa_min(a.v,sa_min(b.v,c.v))));
  int x1=(int)ceilf(N*sa_min(1.f,sa_max(a.u,sa_max(b.u,c.u))));
  int y1=(int)ceilf(N*sa_min(1.f,sa_max(a.v,sa_max(b.v,c.v))));
  unsigned work=(unsigned)(x1-x0)*(unsigned)(y1-y0);
  assert(work>0);
  for(unsigned test=0;test<4;++test){
    for(int y=0;y<N;++y)for(int x=0;x<N;++x){
      /* Test complete rows, holes between opaque endpoints and a full mask. */
      int covered=test==1 ? y%2 : test==2 ? x!=(x0+x1)/2 : test==3;
      SA2 p={(x+.5f)/N,(y+.5f)/N};
      actual[y*N+x]=covered?255:0;
      expected[y*N+x]=covered || (sa_edge(a,b,p)>=-1e-8f &&
        sa_edge(b,c,p)>=-1e-8f && sa_edge(c,a,p)>=-1e-8f) ? 255 : 0;
    }
    unsigned remaining=work;
    assert(sa_raster_tri(actual,a,b,c,&remaining)==1 && remaining==0);
    assert(!memcmp(expected,actual,sizeof(actual)));
    /* Even an already opaque triangle consumes its full bounding-box cost. */
    remaining=work-1;
    assert(sa_raster_tri(actual,a,c,b,&remaining)==-1 && remaining==work-1);
    assert(!memcmp(expected,actual,sizeof(actual)));
    remaining=work;
    assert(sa_raster_tri(actual,a,c,b,&remaining)==1 && remaining==0);
    assert(!memcmp(expected,actual,sizeof(actual)));
  }
}

int main(void){
  check_union((SA2){.25f,.25f},(SA2){36.f/128,.25f},(SA2){.25f,40.f/128});
  check_union((SA2){-.1f,.75f},(SA2){1.2f,.25f},(SA2){.25f,-.5f});
  check_union((SA2){.7f,.6f},(SA2){.3f,.6f},(SA2){.5f,1.1f});
  static SAGeometry g;
  const int32_t floor[4][3]={{0,0,0},{8192,0,0},{0,0,8192},{8192,0,8192}};
  uint8_t mask[SA_MASK_SIZE*SA_MASK_SIZE];
  SAProjection p;
  g.nv=4;
  for(unsigned i=0;i<4;i++)g.vertices[i]=(SA3){(i&1u)*2.f,0.f,(i&2u)*1.f};
  for(unsigned i=0;i<2;++i){
    assert(sa_triangle(&g,0,1,2) && sa_triangle(&g,2,1,3));
    assert(sa_project(&g,floor,mask,&p));
    assert(p.covered==sizeof(mask) && p.border==4u*(SA_MASK_SIZE-1u));
    assert(p.work==g.nt*sizeof(mask));
  }
  return 0;
}
