#include "../../shadow_actor_projection.h"
#include <assert.h>
#include <stdio.h>
static void vertex(unsigned char *p,float x,float y,float z,uint32_t flags){
  float a[3]={x,y,z};memcpy(p,a,sizeof(a));memcpy(p+12,&flags,4);
}
static void face(unsigned char *p,uint16_t a,uint16_t b,uint16_t c,uint16_t d){
  uint16_t q[4]={a,b,c,d};memcpy(p+12,q,8);
}
static void reference_feather(const uint8_t *mask,uint8_t *alpha,int radius,unsigned peak){
  const unsigned w=radius+1,den=w*w*w*w;
  unsigned short tmp[SA_MASK_SIZE*SA_MASK_SIZE];
  for(int y=0;y<SA_MASK_SIZE;++y)for(int x=0;x<SA_MASK_SIZE;++x){
    unsigned sum=0;
    for(int k=-radius;k<=radius;++k)if(x+k>=0&&x+k<SA_MASK_SIZE)
      sum+=(unsigned)(w-(k<0?-k:k))*(mask[y*SA_MASK_SIZE+x+k]!=0);
    tmp[y*SA_MASK_SIZE+x]=(unsigned short)sum;
  }
  for(int y=0;y<SA_MASK_SIZE;++y)for(int x=0;x<SA_MASK_SIZE;++x){
    unsigned sum=0;
    for(int k=-radius;k<=radius;++k)if(y+k>=0&&y+k<SA_MASK_SIZE)
      sum+=(unsigned)(w-(k<0?-k:k))*tmp[(y+k)*SA_MASK_SIZE+x];
    alpha[y*SA_MASK_SIZE+x]=(uint8_t)((peak*sum+den/2u)/den);
  }
}
static void check_feather(void){
  static uint8_t mask[SA_MASK_SIZE*SA_MASK_SIZE],a[sizeof(mask)],b[sizeof(mask)];
  uint32_t rng=7;
  for(unsigned test=0;test<16;test++){
    for(unsigned i=0;i<sizeof(mask);++i){
      rng=rng*1664525u+1013904223u;
      mask[i]=(uint8_t)(test==0?0:test==1?255:(rng>>24)>test*16u?255:0);
    }
    reference_feather(mask,a,4,96);sa_feather(mask,b);assert(!memcmp(a,b,sizeof(a)));
    reference_feather(mask,a,5,80);sa_feather_pickup(mask,b);assert(!memcmp(a,b,sizeof(a)));
  }
}
static void check_density(void){
  static uint8_t mask[SA_MASK_SIZE*SA_MASK_SIZE],old[sizeof(mask)],light[sizeof(mask)],ref[sizeof(mask)];
  assert(sa_density_percent(NULL,0)==100u);
  assert(sa_density_percent("75",2)==75u);
  assert(sa_density_percent("100",3)==100u);
  assert(sa_density_percent("25",2)==25u);
  assert(sa_density_percent("0",1)==100u);
  assert(sa_density_percent("101",3)==100u);
  assert(sa_density_percent("oops",4)==100u);
  assert(sa_density_percent("7x",2)==100u);
  assert(sa_density_peak(0,100)==96 && sa_density_peak(1,100)==80);
  assert(sa_density_peak(0,75)==72 && sa_density_peak(1,75)==60);
  assert(sa_density_peak(0,0)==96);
  for(unsigned y=24;y<72;++y)for(unsigned x=24;x<72;++x)
    mask[y*SA_MASK_SIZE+x]=255;
  for(unsigned pickup=0;pickup<=1;++pickup){
    int radius=pickup?5:4,peak=sa_density_peak(pickup,75);
    sa_feather_cropped(mask,old,radius,sa_density_peak(pickup,100));
    sa_feather_cropped(mask,light,radius,peak);
    reference_feather(mask,ref,radius,(unsigned)peak);
    assert(!memcmp(light,ref,sizeof(light)));
    assert(light[48*SA_MASK_SIZE+48]==peak && light[0]==0);
    for(unsigned i=0;i<sizeof(mask);++i)assert(light[i]<=old[i]);
  }
}
static void check_cropped_feather(void){
  static uint8_t mask[SA_MASK_SIZE*SA_MASK_SIZE],a[sizeof(mask)],b[sizeof(mask)];
  uint32_t rng=516;
  for(unsigned test=0;test<160;++test){
    unsigned x0=(test%5u==0)?0u:(test*23u)%SA_MASK_SIZE;
    unsigned y0=(test%7u==0)?0u:(test*37u)%SA_MASK_SIZE;
    unsigned x1=x0+1u+(test*11u)%(SA_MASK_SIZE-x0);
    unsigned y1=y0+1u+(test*13u)%(SA_MASK_SIZE-y0);
    memset(mask,0,sizeof(mask));
    for(unsigned y=y0;y<y1;++y)for(unsigned x=x0;x<x1;++x){
      rng=rng*1664525u+1013904223u;
      mask[y*SA_MASK_SIZE+x]=test!=0&&(rng>>24)>55u?255:0;
    }
    for(int r=4;r<=5;++r){
      int peak=r==4?96:80;
      sa_feather_style(mask,a,r,peak);
      sa_feather_cropped(mask,b,r,peak);
      assert(!memcmp(a,b,sizeof(a)));
    }
  }
  memset(mask,255,sizeof(mask));sa_feather(mask,a);sa_feather_cropped(mask,b,4,96);
  assert(!memcmp(a,b,sizeof(a)));
  /* Opposing slopes in the four adjacent columns exercise lane isolation,
   * the zero padding on all four edges and rounding at reduced density. */
  for(unsigned y=0;y<SA_MASK_SIZE;++y)for(unsigned x=0;x<SA_MASK_SIZE;++x)
    mask[y*SA_MASK_SIZE+x]=((y+(x%4u)*6u)%24u)<12u?255:0;
  for(int radius=4;radius<=5;++radius){
    for(unsigned density=25;density<=100;density+=5){
      int peak=sa_density_peak(radius==5,density);
      sa_feather_style(mask,a,radius,peak);
      assert(!sa_feather_cropped(mask,b,radius,peak));
      assert(!memcmp(a,b,sizeof(a)));
    }
  }
}
static void reference_tri(uint8_t *mask,SA2 a,SA2 b,SA2 c){
  float area=sa_edge(a,b,c);
  if(fabsf(area)<1e-8f)return;
  if(area<0){SA2 t=b;b=c;c=t;}
  for(int y=0;y<SA_MASK_SIZE;++y)for(int x=0;x<SA_MASK_SIZE;++x){
    SA2 p={(x+.5f)/SA_MASK_SIZE,(y+.5f)/SA_MASK_SIZE};
    if(sa_edge(a,b,p)>=-1e-8f&&sa_edge(b,c,p)>=-1e-8f&&sa_edge(c,a,p)>=-1e-8f)
      mask[y*SA_MASK_SIZE+x]=255;
  }
}
static void check_raster(void){
  static uint8_t a[SA_MASK_SIZE*SA_MASK_SIZE],b[sizeof(a)];
  uint32_t rng=49;
  for(unsigned test=0;test<2048;++test){
    SA2 p[3];
    for(unsigned i=0;i<3;i++){
      rng=rng*1664525u+1013904223u;p[i].u=2.f*(rng>>16)/65536.f-.5f;
      rng=rng*1664525u+1013904223u;p[i].v=2.f*(rng>>16)/65536.f-.5f;
    }
    if(test%8u==0)p[1].v=p[0].v;
    unsigned work=SA_MASK_WORK_CAP;
    memset(a,0,sizeof(a));memset(b,0,sizeof(b));
    reference_tri(a,p[0],p[1],p[2]);
    assert(sa_raster_tri(b,p[0],p[1],p[2],&work)>=0);
    assert(!memcmp(a,b,sizeof(a)));
  }
}
static void check_small_pair(SA2 a,SA2 b,SA2 c,unsigned budget){
  static uint8_t ref[SA_MASK_SIZE*SA_MASK_SIZE],s7[sizeof(ref)],s8[sizeof(ref)];
  memset(ref,0,sizeof(ref));
  if(budget&1u)for(unsigned j=0;j<sizeof(ref);j+=7)ref[j]=255;
  memcpy(s7,ref,sizeof(ref));memcpy(s8,ref,sizeof(ref));
  SARasterBounds u=sa_vertex_bounds(a),v=sa_vertex_bounds(b),w=sa_vertex_bounds(c);
  unsigned left=budget,left8=budget;
  int old=sa_raster_fitted_opt(ref,a,b,c,&budget,u,v,w,1);
  int now=sa_raster_fitted_opt(s7,a,b,c,&left,u,v,w,2);
  int next=sa_raster_fitted_opt(s8,a,b,c,&left8,u,v,w,3);
  assert(old==now && budget==left && !memcmp(ref,s7,sizeof(ref)));
  assert(old==next && budget==left8 && !memcmp(ref,s8,sizeof(ref)));
}
static void check_small_raster(void){
  const int n=SA_MASK_SIZE;
  uint32_t rng=123;
  assert(sa_small_coord(-0.f)==0 && sa_small_coord(0.f)==0);
  assert(sa_small_coord(1.f)==n*SA_SMALL_SCALE);
  assert(sa_small_coord(0x1p-20f)==0 && sa_small_coord(0x1p-19f)==1);
  /* Full-width extremes of the integer kernel, then one texel beyond it.
   * Exercise every winding and an insufficient budget. */
  for(int w=1;w<=SA_MEDIUM_CAP+1;w++)for(int h=1;h<=(SA_MEDIUM_CAP+1)/w;h++){
    SA2 a={1.f-(float)w/n,1.f-(float)h/n},b={1.f,a.v},c={a.u,1.f};
    check_small_pair(a,b,c,w*h);
    check_small_pair(a,c,b,w*h);
    check_small_pair(c,a,b,w*h-1);
  }
  /* Center samples on a diagonal force a restart after interior pixels
   * have already been written. A clear interior must take the shortcut. */
  static uint8_t mask[SA_MASK_SIZE*SA_MASK_SIZE];
  SA2 a={0,0},b={4.f/n,0},c={0,4.f/n};
  assert(!sa_raster_small(mask,a,b,c,0,4,0,4) && mask[0]==255);
  check_small_pair(a,b,c,16);
  c.v=3.75f/n;
  assert(sa_raster_small(mask,a,b,c,0,4,0,4));
  /* At exactly 96 texels move the horizontal edge onto pixel centers.
   * Retry the original scanline solver, including on partial masks. */
  b.u=12.f/n;c.v=8.f/n;
  memset(mask,0,sizeof(mask));
  assert(sa_raster_medium(mask,a,b,c,0,12,0,8));
  a.v=b.v=.5f/n;
  assert(!sa_raster_medium(mask,a,b,c,0,12,0,8));
  check_small_pair(a,b,c,96);
  check_small_pair(a,b,c,95);
  for(unsigned test=0;test<4096;++test){
    SA2 p[3];
    int x=(int)(test%112),y=(int)((test*37)%112);
    for(unsigned k=0;k<3;k++){
      rng=rng*1664525u+1013904223u;p[k].u=(x+(rng>>16)/16384.f)/n;
      rng=rng*1664525u+1013904223u;p[k].v=(y+(rng>>16)/8192.f)/n;
      if(test>=2048u){
        p[k].u=x/(float)n+3.f*(p[k].u-x/(float)n);
        p[k].v=y/(float)n+2.f*(p[k].v-y/(float)n);
      }
      assert(sa_small_coord(p[k].v)==(int)(p[k].v*n*SA_SMALL_SCALE));
    }
    float center=(x+.5f)/n;
    switch(test%8u){
      case 0:p[0].u=p[1].u=center;break;
      case 1:p[0].u=p[1].u=nextafterf(center,0.f);break;
      case 2:p[0].u=p[1].u=nextafterf(center,1.f);break;
      case 3:p[0].v=p[1].v=(y+.5f)/n;break;
      case 4:p[2]=p[0];break;
      case 5:p[2].u=p[1].u;p[0].u=nextafterf(p[1].u,1.f);break;
      default:break;
    }
    check_small_pair(p[0],p[1],p[2],SA_MASK_WORK_CAP);
    check_small_pair(p[0],p[2],p[1],SA_MASK_WORK_CAP-1);
  }
}
static void check_s7_projection(void){
  static SAGeometry g;
  static uint8_t ref[SA_MASK_SIZE*SA_MASK_SIZE],s7[sizeof(ref)];
  const int32_t floor[4][3]={{0,0,0},{409600,0,0},{0,0,409600},{409600,0,409600}};
  g.nv=4;
  g.vertices[0]=(SA3){-1.f,-4.f,.2f};g.vertices[1]=(SA3){1.f,-4.f,.1f};
  g.vertices[2]=(SA3){.5f,-3.f,2.f};g.vertices[3]=(SA3){95.f,-1.f,92.f};
  assert(sa_triangle(&g,0,1,2) && sa_triangle(&g,2,1,3));
  for(unsigned test=0;test<4;++test){
    if(test==1)g.vertices[g.nv++]=(SA3){-800.f,0.f,-500.f}; /* unused outlier */
    if(test==2){
      --g.nv;
      for(unsigned j=0;j<128u;++j)assert(sa_triangle(&g,2,1,3));
    }
    if(test==3)g.triangles[1].a=(uint16_t)g.nv; /* invalid index */
    for(unsigned pickup=0;pickup<2;++pickup){
      SAProjection p,q;
      SAReceiverFit f={0},h={0};
      int old=pickup?sa_project_pickup_fast(&g,floor,ref,&p,&f):
                     sa_project_expanded_fast(&g,floor,ref,&p,&f);
      int now=pickup?sa_project_pickup_s7(&g,floor,s7,&q,&h):
                     sa_project_expanded_s7(&g,floor,s7,&q,&h);
      assert(old==now && !memcmp(ref,s7,sizeof(ref)));
      assert(!memcmp(&p,&q,sizeof(p)) && !memcmp(&f,&h,sizeof(f)));
      memset(&h,0,sizeof(h));
      assert(sa_project_s8(&g,floor,s7,&q,&h,pickup)==old);
      assert(!memcmp(ref,s7,sizeof(ref)));
      assert(!memcmp(&p,&q,sizeof(p)) && !memcmp(&f,&h,sizeof(f)));
      assert((test<2)==old && p.budget==(test==2));
    }
  }
}
static void check_pickup(void){
  static SAGeometry g;
  uint8_t mask[SA_MASK_SIZE*SA_MASK_SIZE],alpha[sizeof(mask)];
  SAProjection p;
  SAReceiverFit fit;
  const int32_t floor[4][3]={{0,0,0},{100*4096,0,0},{0,0,100*4096},{100*4096,0,100*4096}};
  const int32_t reversed[4][3]={{0,0,100*4096},{0,0,0},{100*4096,0,100*4096},{100*4096,0,0}};
  const int32_t wall[4][3]={{0,-100*4096,0},{100*4096,-100*4096,0},{0,0,0},{100*4096,0,0}};
  /* A floating, upright mesh has no area in a vertical projection. */
  g.nv=4;g.nt=2;
  g.vertices[0]=(SA3){30,-60,40};g.vertices[1]=(SA3){50,-60,40};
  g.vertices[2]=(SA3){30,-20,40};g.vertices[3]=(SA3){50,-20,40};
  g.triangles[0]=(SATri){0,1,2};g.triangles[1]=(SATri){2,1,3};
  assert(!sa_project_expanded(&g,floor,mask,&p,&fit));
  assert(sa_project_pickup(&g,floor,mask,&p,&fit)&&p.oblique&&p.covered>0&&!p.border);
  assert(fabsf(p.umin-(30+20*.32973f)/100)<1e-5f);
  assert(fabsf(p.umax-(50+60*.32973f)/100)<1e-5f);
  assert(fabsf(p.vmin-(40+20*.32973f)/100)<1e-5f);
  assert(fabsf(p.vmax-(40+60*.32973f)/100)<1e-5f);
  sa_feather_pickup(mask,alpha);
  unsigned max=0;for(unsigned i=0;i<sizeof(alpha);++i)if(alpha[i]>max)max=alpha[i];
  assert(max==80u && alpha[0]==0u);
  /* Changing receiver orientation/winding changes UV, not the world light. */
  float min_u=p.umin,max_u=p.umax,min_v=p.vmin,max_v=p.vmax;
  assert(sa_project_pickup(&g,reversed,mask,&p,&fit)&&p.oblique);
  assert(fabsf(p.umin-(1-max_v))<1e-5f&&fabsf(p.umax-(1-min_v))<1e-5f);
  assert(fabsf(p.vmin-min_u)<1e-5f&&fabsf(p.vmax-max_u)<1e-5f);
  assert(sa_project_pickup(&g,wall,mask,&p,&fit)&&!p.oblique);
  assert(fabsf(p.umin-.3f)<1e-5f&&fabsf(p.umax-.5f)<1e-5f);
  /* No extrapolation beyond the bounded receiver fit. */
  g.vertices[0].y=-1600.f;
  assert(!sa_project_pickup(&g,floor,mask,&p,&fit));
}
static void check_receiver_steep(void){
  const int32_t floor[4][3]={{0,0,0},{409600,0,0},{0,0,409600},{409600,0,409600}};
  const int32_t wall[4][3]={{0,-409600,0},{409600,-409600,0},{0,0,0},{409600,0,0}};
  const int32_t reverse[4][3]={{409600,0,0},{0,0,0},{409600,-409600,0},{0,-409600,0}};
  const int32_t slope[4][3]={{0,-409600,0},{409600,-409600,0},{0,0,409600},{409600,0,409600}};
  const int32_t degenerate[4][3]={{0}};
  assert(!sa_receiver_steep(floor));
  assert(sa_receiver_steep(wall) && sa_receiver_steep(reverse));
  assert(!sa_receiver_steep(slope) && !sa_receiver_steep(degenerate));
  assert(sa_receiver_top(wall)==-409600 && sa_receiver_top(reverse)==-409600);
  assert(sa_receiver_top(floor)==0);
}
static void check_receiver_surfaces(void){
  /* Same player receiver during the descent and just after landing.
   * Relative coordinates in world units, including native rounding. */
  const int32_t origin[3]={0};
  const int32_t ceiling[4][3]={{17,-95,-16},{-68,-95,-23},{14,-95,17},{-71,-95,9}};
  const int32_t floor[4][3]={{-57,95,-38},{49,96,-37},{-58,95,25},{48,96,26}};
  int32_t c[4][3];
  for(unsigned landing=0;landing<2;++landing)for(unsigned reverse=0;reverse<2;++reverse){
    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<3;++j)
      c[i][j]=(landing?floor:ceiling)[i^reverse][j]*4096;
    SASurface s=sa_receiver_surface(c,origin,1);
    assert(s.kind==(landing?SA_SURFACE_FLOOR:SA_SURFACE_CEILING));
    assert(s.distance>94.f && s.distance<97.f && sa_surface_visible(s.kind)==(int)landing);
    assert(sa_receiver_surface(c,origin,0).kind==s.kind);
  }
  /* Keep a distant floor through a high jump. A reversed sloping plane
   * is still a floor when the origin is above the plane at its X/Z. */
  const int32_t jump[3]={0,-1368*4096,0};
  assert(sa_receiver_surface(c,jump,1).kind==SA_SURFACE_FLOOR);
  const int32_t slope[4][3]={{0,-409600,0},{409600,-409600,0},{0,0,409600},{409600,0,409600}};
  const int32_t upper[3]={0,-409600,204800};
  assert(sa_receiver_surface(slope,upper,1).kind==SA_SURFACE_FLOOR);
  assert(sa_receiver_surface(slope,origin,1).kind==SA_SURFACE_CEILING);
  /* A wall's center may be higher than the root. */
  const int32_t wall[4][3]={{0,-610000,0},{0,-610000,409600},{0,0,0},{0,0,409600}};
  const int32_t climbing[3]={93*4096,0,0},away[3]={190*4096,0,0};
  assert(sa_receiver_surface(wall,climbing,1).kind==SA_SURFACE_WALL);
  assert(sa_receiver_surface(wall,away,1).kind==SA_SURFACE_DETACHED);
  assert(!sa_surface_visible(SA_SURFACE_DETACHED) && sa_surface_visible(SA_SURFACE_WALL));
  memset(c,0,sizeof(c));
  assert(sa_receiver_surface(c,origin,0).kind==SA_SURFACE_INVALID);
  memcpy(c,wall,sizeof(c));c[3][0]=200000;
  assert(sa_receiver_surface(c,origin,1).kind==SA_SURFACE_INVALID);
  assert(!sa_surface_visible(SA_SURFACE_INVALID));
  const int32_t wide[4][3]={{INT32_MIN,1,INT32_MIN},{INT32_MAX,1,INT32_MIN},
                            {INT32_MIN,1,INT32_MAX},{INT32_MAX,1,INT32_MAX}};
  assert(sa_receiver_surface(wide,origin,1).kind==SA_SURFACE_FLOOR);
}
static void check_wall_top_clip(void){
  static uint8_t alpha[SA_MASK_SIZE*SA_MASK_SIZE];
  SAReceiverFit fit={0};
  uint32_t rng=37;
  /* Compare optimized row clipping to independent full-mask reference
     including reversed, axis-aligned and rotated receiver bases. */
  for(unsigned test=0;test<384;++test){
    int32_t y0,du,dv,top;
    rng=rng*1664525u+1013904223u;y0=(int32_t)(rng%1000000u)-500000;
    rng=rng*1664525u+1013904223u;du=(int32_t)(rng%1000000u)-500000;
    rng=rng*1664525u+1013904223u;dv=(int32_t)(rng%1000000u)-500000;
    rng=rng*1664525u+1013904223u;top=(int32_t)(rng%1000000u)-500000;
    if(test%3==0)du=0;
    if(test%7==0)dv=0;
    fit.corners[0][1]=y0;fit.corners[1][1]=y0+du;
    fit.corners[2][1]=y0+dv;fit.corners[3][1]=y0+du+dv;
    memset(alpha,96,sizeof(alpha));
    unsigned removed=sa_clip_wall_top(alpha,&fit,top),expected=0;
    for(int y=0;y<SA_MASK_SIZE;++y)for(int x=0;x<SA_MASK_SIZE;++x){
      double minimum=y0+((x+.5)*du+(y+.5)*dv-fabs((double)du)-fabs((double)dv))/SA_MASK_SIZE;
      int clipped=minimum<(double)top+2.;
      assert(alpha[y*SA_MASK_SIZE+x]==(clipped?0:96));
      expected+=clipped;
    }
    assert(removed==expected);
    assert(sa_clip_wall_top(alpha,&fit,top)==0);
  }
  /* A complete shadow wholly below the native bound stays intact. */
  fit.corners[0][1]=409600;fit.corners[1][1]=409600;
  fit.corners[2][1]=819200;fit.corners[3][1]=819200;
  memset(alpha,80,sizeof(alpha));assert(!sa_clip_wall_top(alpha,&fit,0));
}
int main(void){
  check_receiver_surfaces();
  check_small_raster();check_s7_projection();
  check_receiver_steep();check_wall_top_clip();check_feather();check_density();check_cropped_feather();check_raster();check_pickup();
  static SAGeometry g;
  uint8_t mask[SA_MASK_SIZE*SA_MASK_SIZE],alpha[SA_MASK_SIZE*SA_MASK_SIZE];
  SAProjection p;
  float m[16]={1,0,0,0,0,1,0,0,0,0,1,0,10,20,30,1};
  unsigned char v[4*16]={0},f[56]={0};
  int32_t corners[4][3]={{10*4096,0,30*4096},{14*4096,0,30*4096},{10*4096,0,34*4096},{14*4096,0,34*4096}};
  vertex(v,1,0,1,1);vertex(v+16,3,0,1,0);
  vertex(v+32,1,0,3,0);vertex(v+48,3,0,3,0);
  face(f,0,1,2,4);f[7]=3; /* UV-seam alias of vertex 3 */
  assert(sa_decode_part(&g,m,v,4,f,1,5));
  assert(g.nt==2&&g.nv==4&&g.ne==1&&g.vertices[0].x==11.f);
  assert(sa_project(&g,corners,mask,&p));
  assert(p.covered==4096u && p.border==0 && p.clipped==0 && !p.budget);
  sa_feather(mask,alpha);assert(alpha[64*SA_MASK_SIZE+64]==96u && alpha[0]==0u);
  assert(alpha[32*SA_MASK_SIZE+31]>0u && alpha[32*SA_MASK_SIZE+31]<96u);
  assert(fabsf(p.umin-.25f)<1e-5f && fabsf(p.umax-.75f)<1e-5f);
  vertex(v,0,0,0,2);vertex(v+16,3,0,1,0);
  vertex(v+32,1,0,3,0);vertex(v+48,3,0,3,0);
  face(f,0,1,2,3);
  assert(sa_decode_part(&g,m,v,4,f,1,4));
  assert(g.refs==1&&g.vertices[4].x==11.f&&g.vertices[4].z==31.f);
  assert(sa_project(&g,corners,mask,&p) && p.covered==4096u);
  /* Same quad geometry on a vertical wall; project by its own basis. */
  int32_t wall[4][3]={{10*4096,18*4096,30*4096},{14*4096,18*4096,30*4096},
    {10*4096,22*4096,30*4096},{14*4096,22*4096,30*4096}};
  assert(!sa_project(&g,wall,mask,&p)); /* perfectly edge on */
  vertex(v,0,0,0,0);vertex(v+16,4,0,0,0);
  vertex(v+32,0,4,0,0);vertex(v+48,4,4,0,0);
  memset(&g,0,sizeof(g));m[13]=18.f;
  assert(sa_decode_part(&g,m,v,4,f,1,4));assert(sa_project(&g,wall,mask,&p));
  assert(p.covered==SA_MASK_SIZE*SA_MASK_SIZE&&p.border>0);
  SAReceiverFit fit;
  /* Expansion maintains world size and creates a transparent feather margin. */
  g.vertices[0].x=8.f;g.vertices[2].x=8.f;g.vertices[1].x=15.f;g.vertices[3].x=15.f;
  assert(sa_project(&g,wall,mask,&p)&&p.clipped>0);
  assert(sa_project_expanded(&g,wall,mask,&p,&fit));
  assert(p.clipped==0 && p.border==0 && fit.u0<-.5f && fit.u1>1.25f);
  assert(fit.corners[0][0]<8*4096 && fit.corners[1][0]>15*4096);
  assert(fit.corners[0][2]==30*4096 && fit.corners[3][2]==30*4096);
  sa_feather(mask,alpha);assert(alpha[0]==0&&alpha[64*SA_MASK_SIZE+64]==96);
  g.vertices[0].x=-100.f;assert(!sa_project_expanded(&g,wall,mask,&p,&fit));
  /* Explicitly reject unresolved refs rather than inventing a vertex. */
  memset(&g,0,sizeof(g));vertex(v,0,0,0,2);
  assert(!sa_decode_part(&g,m,v,4,f,1,4)&&g.failed&&g.flags_refused);
  assert(!sa_project(&g,corners,mask,&p));
  puts("actor shadow: transforms, shared vertices, UV aliases, floor/wall mask and fallback OK");
}
