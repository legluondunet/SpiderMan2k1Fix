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

/* Compare fitted spans to the floating solver, including a nonempty
 * mask, edges near texel centers, both windings and budget refusal. */
static uint32_t seq=34123u;
static float coord(void){
  seq=seq*1664525u+1013904223u;
  return (seq>>8)/16777216.f;
}
static void check_fitted(void){
  enum { N=SA_MASK_SIZE };
  uint8_t expected[N*N],actual[N*N],fast[N*N];
  for(unsigned i=0;i<16384u;++i){
    if(i%4u==0){
      memset(expected,0,sizeof(expected));
      if(i%8u==0)for(unsigned j=0;j<N*N;j+=7)expected[j]=255;
      memcpy(actual,expected,sizeof(actual));
      memcpy(fast,expected,sizeof(fast));
    }
    SA2 a={coord(),coord()},b={coord(),coord()},c={coord(),coord()};
    switch(i%13u){
      case 0:a.u=0.f;b.v=1.f;break;
      case 1:a.v=b.v;break;
      case 2:b.v=a.v*.5f+.25f;a.v=b.v+1.f/4096.f;break;
      case 3:b.v=1.f/8.f;c.v=b.v+1.f/8192.f;break;
      case 4:b.u=a.u=((int)(N*b.u)+.5f)/N;break;
      case 5:a.u=0.f;a.v=0.f;c.u=1.f;c.v=1.f;break;
      case 6:a.u=.25f;b.u=.75f;a.v=.25f;b.v=.28125f;break;
      case 7:a.u=.5f;b.u=.5f+1.f/512.f;c.u=.5f-1.f/512.f;break;
      case 8:c=a;break;
      case 9:a.u=b.u=((int)(N*b.u)+.5f+1.f/32.f)/N;break;
      case 10:a.u=b.u=((int)(N*b.u)+.5f-1.f/32.f)/N;break;
      case 11:b.u=1.f;b.v=1.f;c.v=0.f;break;
      default:break;
    }
    /* Regression cases for x87 precision differences at the exact
     * boundary. Run on clear masks so adjacent triangles cannot hide it. */
    if(i==4u){
      a=(SA2){0x1.8cp-2f,0x1.a29a98p-1f};
      b=(SA2){0x1.8beda6p-2f,0x1.7101fp-4f};
      c=(SA2){0x1.c9a932p-1f,0x1.072492p-1f};
    }
    if(i==12u){
      a=(SA2){0.f,0.f};b=(SA2){1.f,1.f};
      c=(SA2){0x1.1108d6p-1f,0x1.aa0dccp-2f};
    }
    unsigned r0=i%17u?SA_MASK_WORK_CAP:64u,r1=r0,r2=r0;
    int ref=sa_raster_tri(expected,a,b,c,&r0);
    int got=sa_raster_fitted(actual,a,b,c,&r1,
        sa_vertex_bounds(a),sa_vertex_bounds(b),sa_vertex_bounds(c));
    assert(got==ref && r0==r1 && !memcmp(expected,actual,sizeof(actual)));
    got=sa_raster_fitted_opt(fast,a,b,c,&r2,
        sa_vertex_bounds(a),sa_vertex_bounds(b),sa_vertex_bounds(c),1);
    assert(got==ref && r0==r2 && !memcmp(expected,fast,sizeof(fast)));
  }
}

static void check_opaque(void){
  enum { N=SA_MASK_SIZE };
  uint8_t mask[N*N];
  memset(mask,255,sizeof(mask));
  for(int x0=0;x0<N;++x0){
    assert(sa_box_opaque(mask,x0,N,N-3,N));
    for(int x=x0;x<N;++x){
      /* Every possible interior hole, with opaque opposite corners. */
      mask[(N-2)*N+x]=0;
      assert(!sa_box_opaque(mask,x0,N,N-3,N));
      mask[(N-2)*N+x]=255;
    }
  }
}

static void compare_projection(const SAGeometry *g,const int32_t corners[4][3]){
  uint8_t ref[SA_MASK_SIZE*SA_MASK_SIZE],fast[sizeof(ref)];
  for(unsigned pickup=0;pickup<=1;++pickup){
    SAProjection p0,p1;
    SAReceiverFit f0={0},f1={0};
    int a=pickup?sa_project_pickup(g,corners,ref,&p0,&f0):
        sa_project_expanded(g,corners,ref,&p0,&f0);
    int b=pickup?sa_project_pickup_fast(g,corners,fast,&p1,&f1):
        sa_project_expanded_fast(g,corners,fast,&p1,&f1);
    assert(a==b && !memcmp(ref,fast,sizeof(ref)));
    assert(!memcmp(&p0,&p1,sizeof(p0)) && !memcmp(&f0,&f1,sizeof(f0)));
  }
}

int main(void){
  check_fitted();check_opaque();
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
  /* A far unused vertex must change neither the receiver fit nor
   * the mask, even though it disqualifies the fitted fast path. */
  SAReceiverFit f0,f1;
  SAProjection p0;
  uint8_t ref[sizeof(mask)];
  assert(sa_project_expanded(&g,floor,ref,&p0,&f0));
  compare_projection(&g,floor);
  g.vertices[g.nv++]=(SA3){500.f,0.f,-100.f};
  assert(sa_project_expanded(&g,floor,mask,&p,&f1));
  assert(!memcmp(ref,mask,sizeof(ref)) && !memcmp(&p0,&p,sizeof(p)) &&
         !memcmp(&f0,&f1,sizeof(f0)));
  compare_projection(&g,floor);
  --g.nv;
  for(unsigned i=0;i<64u;++i){
    assert(sa_triangle(&g,0,1,2) && sa_triangle(&g,2,1,3));
  }
  /* Fully covered boxes must still exhaust the original mask budget. */
  assert(!sa_project_expanded_fast(&g,floor,mask,&p,&f1) && p.budget);
  compare_projection(&g,floor);
  g.triangles[g.nt-1].c=(uint16_t)g.nv;
  compare_projection(&g,floor);
  const int32_t slope[4][3]={{-64,9,10},{9000,123,20},{-21,645,8000},{9043,759,8010}};
  g.nv=40;g.nt=0;
  for(unsigned i=2;i<g.nv;++i)assert(sa_triangle(&g,i-2,i-1,i));
  for(unsigned i=0;i<128;++i){
    for(unsigned j=0;j<g.nv;++j)
      g.vertices[j]=(SA3){2.f*coord(),coord()-.5f,2.f*coord()};
    compare_projection(&g,slope);
  }
  return 0;
}
