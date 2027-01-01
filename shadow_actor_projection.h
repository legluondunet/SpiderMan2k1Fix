#ifndef SPIDER_SHADOW_ACTOR_PROJECTION_H
#define SPIDER_SHADOW_ACTOR_PROJECTION_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
/* Runtime geometry only: never load or distribute game assets. Bounds are
 * deliberately small; a single unsupported part invalidates that owner. */
enum { SA_VERT_CAP=4096, SA_TRI_CAP=8192, SA_EXPORT_CAP=256, SA_PART_VERT_CAP=1024, SA_MASK_SIZE=128, SA_MASK_WORK_CAP=1048576 };
typedef struct {float x,y,z;} SA3;
typedef struct {float u,v;} SA2;
typedef struct {uint16_t a,b,c;} SATri;
typedef struct {
  SA3 vertices[SA_VERT_CAP],exports[SA_EXPORT_CAP];
  SATri triangles[SA_TRI_CAP];
  unsigned nv,nt,ne,parts,failed,refs,flags_refused,face_refused,degenerate,disabled;
} SAGeometry;
typedef struct {
  unsigned triangles,clipped,degenerate,covered,border,work,budget,oblique;
  float umin,vmin,umax,vmax,plane_error;
} SAProjection;
typedef struct {float u0,v0,u1,v1;int32_t corners[4][3];} SAReceiverFit;
static inline uint16_t sa_u16(const unsigned char *p){uint16_t n;memcpy(&n,p,2);return n;}
static inline uint32_t sa_u32(const unsigned char *p){uint32_t n;memcpy(&n,p,4);return n;}
static inline SA3 sa_sub(SA3 a,SA3 b){return (SA3){a.x-b.x,a.y-b.y,a.z-b.z};}
static inline float sa_dot(SA3 a,SA3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
/* World Y points down. Only authenticated, nondegenerate steep
 * receiver quads qualify for the targeted native-wall A/B diagnostic.
 * This is a plane classification, NOT a world polygon/edge test. */
static inline int sa_receiver_steep(const int32_t corners[4][3]){
  SA3 u,v,n;
  u=(SA3){(float)((double)corners[1][0]-corners[0][0]),
          (float)((double)corners[1][1]-corners[0][1]),
          (float)((double)corners[1][2]-corners[0][2])};
  v=(SA3){(float)((double)corners[2][0]-corners[0][0]),
          (float)((double)corners[2][1]-corners[0][1]),
          (float)((double)corners[2][2]-corners[0][2])};
  /* Normalize fixed-point coordinates before squaring cross products. */
  u.x/=4096.f;u.y/=4096.f;u.z/=4096.f;
  v.x/=4096.f;v.y/=4096.f;v.z/=4096.f;
  n=(SA3){u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
  float nn=sa_dot(n,n);
  return isfinite(nn)&&nn>1.f&&n.y*n.y<=.25f*nn;
}
static inline int32_t sa_receiver_top(const int32_t corners[4][3]){
  int32_t y=corners[0][1];
  for(unsigned i=1;i<4u;++i)if(corners[i][1]<y)y=corners[i][1];
  return y;
}
/* Experimental upper-edge guard: the native receiver top is a proxy,
 * not the top of the actual collision/render polygon. Retain the
 * expanded silhouette everywhere else. Clip AFTER feathering, including
 * one texel of bilinear support and fixed-point corner rounding.
 * Integer row spans make the cost proportional to the removed area. */
static inline unsigned sa_clip_wall_top(uint8_t *alpha,const SAReceiverFit *fit,int32_t top){
  const int64_t n=SA_MASK_SIZE;
  const int64_t du=(int64_t)fit->corners[1][1]-fit->corners[0][1];
  const int64_t dv=(int64_t)fit->corners[2][1]-fit->corners[0][1];
  const int64_t threshold=2*n*((int64_t)top+2)+2*((du<0?-du:du)+(dv<0?-dv:dv));
  const int64_t step=2*du;
  unsigned removed=0;
  for(int y=0;y<SA_MASK_SIZE;++y){
    int64_t first=2*n*(int64_t)fit->corners[0][1]+du+(2*y+1)*dv;
    int64_t last=first+(n-1)*step;
    int lo=0,hi=SA_MASK_SIZE;
    if(first>=threshold && last>=threshold)continue;
    if(first<threshold && last<threshold){/* entire row */}
    else if(step>0)hi=(int)((threshold-first+step-1)/step);
    else if(step<0)lo=(int)((first-threshold)/(-step)+1);
    /* Crossing rows have a proven in-range cut; equality is retained. */
    for(int x=lo;x<hi;++x)if(alpha[y*SA_MASK_SIZE+x]){
      alpha[y*SA_MASK_SIZE+x]=0;++removed;
    }
  }
  return removed;
}
static inline int sa_finite(SA3 a){return isfinite(a.x)&&isfinite(a.y)&&isfinite(a.z)&&
  fabsf(a.x)<1000000.f&&fabsf(a.y)<1000000.f&&fabsf(a.z)<1000000.f;}
static inline int sa_matrix_valid(const float m[16]){
  for(unsigned i=0;i<16;++i)if(!isfinite(m[i]))return 0;
  if(fabsf(m[3])>0.001f || fabsf(m[7])>0.001f || fabsf(m[11])>0.001f ||
    fabsf(m[15]-1.f)>0.001f)return 0;
  return 1;
}
static inline int sa_transform_validated(const float m[16],const unsigned char *src,SA3 *out){
  float p[3];memcpy(p,src,12);
  *out=(SA3){p[0]*m[0]+p[1]*m[4]+p[2]*m[8]+m[12],
              p[0]*m[1]+p[1]*m[5]+p[2]*m[9]+m[13],
              p[0]*m[2]+p[1]*m[6]+p[2]*m[10]+m[14]};
  return sa_finite(*out);
}
static inline int sa_triangle(SAGeometry *g,unsigned a,unsigned b,unsigned c){
  if(a==b||b==c||a==c){++g->degenerate;return 1;}
  if(g->nt>=SA_TRI_CAP || a>=g->nv || b>=g->nv || c>=g->nv)return 0;
  g->triangles[g->nt++]=(SATri){(uint16_t)a,(uint16_t)b,(uint16_t)c};return 1;
}
/* Prepared path only: 16-byte vertex records, 56-byte face records.
 * Native exported vertices start at slot 999 and descend; the ref byte
 * selects that export ordinal. Four face indices are a two-triangle strip.
 * Extra UV-seam indices may alias one of the source vertices. */
static inline int sa_decode_part(SAGeometry *g,const float m[16],const unsigned char *verts,
    unsigned nv,const unsigned char *faces,unsigned nf,unsigned prepared_nv){
  uint16_t alias[SA_PART_VERT_CAP*2u];
  unsigned base=g->nv,i,j,k;
  if(g->failed)return 0;
  if(!sa_matrix_valid(m)||!nv||nv>SA_PART_VERT_CAP || prepared_nv<nv||prepared_nv>SA_PART_VERT_CAP*2u ||
     nv>SA_VERT_CAP-base || !nf||nf>SA_TRI_CAP/2u)goto fail;
  for(i=0;i<prepared_nv;++i)alias[i]=i<nv?(uint16_t)i:UINT16_MAX;
  for(i=0;i<nv;++i){
    const unsigned char *p=verts+16u*i;uint32_t f=sa_u32(p+12);
    SA3 v;
    if(f&2u){
      k=(f>>16)&255u;
      if(k>=g->ne){++g->flags_refused;goto fail;}
      v=g->exports[k];++g->refs;
    }else{
      if(f&16u || !sa_transform_validated(m,p,&v)){++g->flags_refused;goto fail;}
      if(f&1u){if(g->ne>=SA_EXPORT_CAP)goto fail;g->exports[g->ne++]=v;}
    }
    g->vertices[g->nv++]=v;
  }
  for(i=0;i<nf;++i){
    const unsigned char *p=faces+56u*i;
    unsigned q[4];
    /* Authenticated native disable bit. Keep both windings for shadows;
     * lighting/material flags are not silhouette opacity flags. */
    if(p[52]&2u){++g->disabled;continue;}
    for(j=0;j<4u;++j){
      unsigned raw=sa_u16(p+12u+2u*j),idx=raw&0x7fffu;
      if(idx>=prepared_nv){++g->face_refused;goto fail;}
      if(idx>=nv && !(raw&0x8000u)){
        unsigned src=p[4u+j];
        if(src>=nv || (alias[idx]!=UINT16_MAX && alias[idx]!=src)){++g->face_refused;goto fail;}
        alias[idx]=(uint16_t)src;
      }
      if(alias[idx]==UINT16_MAX){++g->face_refused;goto fail;}
      q[j]=base+alias[idx];
    }
    if(!sa_triangle(g,q[0],q[1],q[2]) || !sa_triangle(g,q[2],q[1],q[3]))goto fail;
  }
  ++g->parts;return 1;
fail:
  ++g->failed;return 0;
}
static inline float sa_min(float a,float b){return a<b?a:b;}
static inline float sa_max(float a,float b){return a>b?a:b;}
static inline float sa_edge(SA2 a,SA2 b,SA2 p){return (b.u-a.u)*(p.v-a.v)-(b.v-a.v)*(p.u-a.u);}
static inline int sa_raster_tri(uint8_t *mask,SA2 a,SA2 b,SA2 c,unsigned *remaining){
  const float n=(float)SA_MASK_SIZE;
  float area=sa_edge(a,b,c);
  int x0,y0,x1,y1;
  if(fabsf(area)<1e-8f)return 0;
  if(area<0.f){SA2 t=b;b=c;c=t;}
  float u0=sa_min(a.u,sa_min(b.u,c.u)),u1=sa_max(a.u,sa_max(b.u,c.u));
  float v0=sa_min(a.v,sa_min(b.v,c.v)),v1=sa_max(a.v,sa_max(b.v,c.v));
  if(u1<0.f||v1<0.f||u0>1.f||v0>1.f)return 1;
  /* All four limits are nonnegative here. Truncation gives floor,
   * and the discarded fraction distinguishes a nonintegral upper edge.
   * Keep the original bounds for the work budget even on filled rows. */
  x0=(int)sa_max(0.f,u0*n);y0=(int)sa_max(0.f,v0*n);
  float right=sa_min(n,u1*n),bottom=sa_min(n,v1*n);
  x1=(int)right; y1=(int)bottom;
  x1+=(x1<right); y1+=(y1<bottom);
  unsigned work=(unsigned)(x1-x0)*(unsigned)(y1-y0);
  if(work>*remaining)return -1;
  *remaining-=work;
  /* Tiny projected faces: avoid three double divisions and interval setup.
   * For at most 32 texels the original center-sample predicate is cheaper. */
  if(work<=32u){
    for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x){
      if(mask[y*SA_MASK_SIZE+x]==255)continue;
      SA2 p={(x+.5f)/n,(y+.5f)/n};
      if(sa_edge(a,b,p)>=-1e-8f && sa_edge(b,c,p)>=-1e-8f && sa_edge(c,a,p)>=-1e-8f)
        mask[y*SA_MASK_SIZE+x]=255;
    }
    return 1;
  }
  /* Convex triangles occupy one contiguous span per scanline. Convert
   * the three native center-sample edge constraints into x limits.
   * Endpoints are verified with the original float predicate, so the
   * conservative numerical margin never adds texels. */
  SA2 e0[3]={a,b,c},e1[3]={b,c,a};
  double slope[3],intercept[3];int side[3];
  for(unsigned k=0;k<3;++k){
    double dx=(double)e1[k].u-e0[k].u,dy=(double)e1[k].v-e0[k].v;
    if(fabs(dy)<1e-9){side[k]=0;slope[k]=intercept[k]=0.;}
    else{
      side[k]=dy>0.?1:-1;slope[k]=dx/dy;
      intercept[k]=n*((double)e0[k].u-slope[k]*e0[k].v+1e-8/dy)-.5;
    }
  }
  for(int y=y0;y<y1;++y){
    float py=(y+.5f)/n;int lo=x0,hi=x1-1;
    /* The mask is a union. Only skip a scanline when every candidate
     * texel is already opaque, preserving both original edge tests. */
    const uint8_t *row=mask+y*SA_MASK_SIZE;
    int first=x0;
    while(first<x1&&row[first]==255)++first;
    if(first==x1)continue;
    double L=(double)lo,H=(double)hi;
    for(unsigned k=0;k<3;++k){
      if(!side[k]){
        /* A near-horizontal edge is conservatively handled by the
         * exact endpoint predicate below; exact parallel-outside rows
         * can be rejected immediately. */
        if(e1[k].v==e0[k].v && sa_edge(e0[k],e1[k],(SA2){0.f,py})< -1e-8f){L=1;H=0;break;}
        continue;
      }
      double x=slope[k]*(y+.5)+intercept[k];
      if(side[k]>0){if(x+.002<H)H=x+.002;}
      else if(x-.002>L)L=x-.002;
    }
    if(L>H)continue;
    if(L>lo){lo=(int)L;if((double)lo<L)++lo;}
    if(H<hi)hi=(int)H;
    while(lo<=hi){
      SA2 p={(lo+.5f)/n,py};
      if(sa_edge(a,b,p)>=-1e-8f&&sa_edge(b,c,p)>=-1e-8f&&sa_edge(c,a,p)>=-1e-8f)break;
      ++lo;
    }
    while(hi>lo){
      SA2 p={(hi+.5f)/n,py};
      if(sa_edge(a,b,p)>=-1e-8f&&sa_edge(b,c,p)>=-1e-8f&&sa_edge(c,a,p)>=-1e-8f)break;
      --hi;
    }
    if(lo<=hi)memset(mask+y*SA_MASK_SIZE+lo,255,(size_t)(hi-lo+1));
  }
  return 1;
}
/* Native receiver corners are in 20.12 fixed point. Solve the two-axis
 * Gram system (no axis-alignment assumption), projecting orthogonally
 * onto the exact receiver plane. Retain the native quad, report clipping. */
static inline int sa_project_internal(const SAGeometry *g,const int32_t corners[4][3],
    uint8_t mask[SA_MASK_SIZE*SA_MASK_SIZE],SAProjection *o,SAReceiverFit *fit,unsigned pickup){
  SA3 c[4],u,v,d,normal={0.f,0.f,0.f};
  float light_u=0.f,light_v=0.f;
  SA2 uv[SA_VERT_CAP];
  float uu,uv0,vv,den;
  unsigned remaining=SA_MASK_WORK_CAP;
  memset(o,0,sizeof(*o));memset(mask,0,SA_MASK_SIZE*SA_MASK_SIZE);
  if(g->failed || !g->nt || !g->nv || g->nv>SA_VERT_CAP || g->nt>SA_TRI_CAP)return 0;
  for(unsigned i=0;i<4;i++)c[i]=(SA3){corners[i][0]/4096.f,corners[i][1]/4096.f,corners[i][2]/4096.f};
  u=sa_sub(c[1],c[0]);v=sa_sub(c[2],c[0]);
  d=sa_sub(sa_sub(c[3],c[1]),v);
  uu=sa_dot(u,u);vv=sa_dot(v,v);uv0=sa_dot(u,v);den=uu*vv-uv0*uv0;
  o->plane_error=sqrtf(sa_dot(d,d));
  if(uu<1.f||vv<1.f||den<uu*vv*.01f||!isfinite(den)||
     o->plane_error>sa_max(2.f,.03f*sqrtf(sa_max(uu,vv))))return 0;
  /* Only floating pickups use a world-space light tilted 25 degrees
   * from game-down (+Y), with equal X/Z components. Restrict the ray
   * projection to near-horizontal receivers, independent of winding.
   * Walls and steep slopes retain the orthogonal projection. */
  if(pickup){
    const SA3 light={.32973f,1.f,.32973f};
    normal=(SA3){u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
    float nn=sa_dot(normal,normal),nl=sa_dot(normal,light);
    if(isfinite(nn)&&isfinite(nl)&&nn>0.f&&normal.y*normal.y>=.7225f*nn&&nl*nl>.25f*nn){
      light_u=sa_dot(light,u)/nl;light_v=sa_dot(light,v)/nl;
      o->oblique=1;
    }
  }
  for(unsigned i=0;i<g->nv;++i){
    float du,dv;
    d=sa_sub(g->vertices[i],c[0]);du=sa_dot(d,u);dv=sa_dot(d,v);
    if(o->oblique){
      float depth=sa_dot(d,normal);
      du-=depth*light_u;dv-=depth*light_v;
    }
    uv[i]=(SA2){(du*vv-dv*uv0)/den,(dv*uu-du*uv0)/den};
    if(!isfinite(uv[i].u)||!isfinite(uv[i].v)||fabsf(uv[i].u)>1000.f||fabsf(uv[i].v)>1000.f)return 0;
  }
  /* Measure the actual used triangles before rasterizing. In the visual
   * trial, expand an independent receiver copy and rasterize in its basis. */
  for(unsigned i=0;i<g->nt;++i){
    SATri t=g->triangles[i];SA2 p[3];
    if(t.a>=g->nv||t.b>=g->nv||t.c>=g->nv)return 0;
    p[0]=uv[t.a];p[1]=uv[t.b];p[2]=uv[t.c];
    if(!i){o->umin=o->umax=p[0].u;o->vmin=o->vmax=p[0].v;}
    for(unsigned j=0;j<3;++j){
      o->umin=sa_min(o->umin,p[j].u);o->vmin=sa_min(o->vmin,p[j].v);
      o->umax=sa_max(o->umax,p[j].u);o->vmax=sa_max(o->vmax,p[j].v);
    }
  }
  if(fit){
    float u0=sa_min(0.f,o->umin),u1=sa_max(1.f,o->umax);
    float v0=sa_min(0.f,o->vmin),v1=sa_max(1.f,o->vmax);
    float pad=pickup?.08f:.06f;
    float upad=(u1-u0)*pad,vpad=(v1-v0)*pad;
    u0-=upad;u1+=upad;v0-=vpad;v1+=vpad;
    if(u1-u0>4.f||v1-v0>4.f)return 0;
    fit->u0=u0;fit->v0=v0;fit->u1=u1;fit->v1=v1;
    for(unsigned i=0;i<4u;++i){
      double U=(i&1u)?u1:u0,V=(i&2u)?v1:v0;
      for(unsigned j=0;j<3u;++j){
        double x=corners[0][j]+U*((double)corners[1][j]-corners[0][j])
            +V*((double)corners[2][j]-corners[0][j]);
        if(!isfinite(x)||x<INT32_MIN+1.||x>INT32_MAX-1.)return 0;
        fit->corners[i][j]=(int32_t)round(x);
      }
    }
    for(unsigned i=0;i<g->nv;++i){
      uv[i].u=(uv[i].u-u0)/(u1-u0);
      uv[i].v=(uv[i].v-v0)/(v1-v0);
    }
  }
  for(unsigned i=0;i<g->nt;++i){
    SATri t=g->triangles[i];SA2 p[3]={uv[t.a],uv[t.b],uv[t.c]};
    unsigned outside=0;
    for(unsigned j=0;j<3;++j)outside|=p[j].u<0.f||p[j].u>1.f||p[j].v<0.f||p[j].v>1.f;
    o->clipped+=outside;
    int raster=sa_raster_tri(mask,p[0],p[1],p[2],&remaining);
    o->work=SA_MASK_WORK_CAP-remaining;
    if(raster<0){o->budget=1;memset(mask,0,SA_MASK_SIZE*SA_MASK_SIZE);return 0;}
    if(raster)++o->triangles;else ++o->degenerate;
  }
  /* The rasterizer writes 0/255 only. Sum the full mask without a
   * per-texel branch, then count the perimeter, each corner once. */
  unsigned total=0,border=0;
  for(unsigned i=0;i<SA_MASK_SIZE*SA_MASK_SIZE;++i)total+=mask[i];
  for(unsigned x=0;x<SA_MASK_SIZE;++x)border+=mask[x]+mask[x+SA_MASK_SIZE*(SA_MASK_SIZE-1)];
  for(unsigned y=1;y<SA_MASK_SIZE-1;++y)border+=mask[y*SA_MASK_SIZE]+mask[y*SA_MASK_SIZE+SA_MASK_SIZE-1];
  o->covered=total/255u; o->border=border/255u;
  return o->covered>0u;
}
static inline int sa_project(const SAGeometry *g,const int32_t corners[4][3],
    uint8_t mask[SA_MASK_SIZE*SA_MASK_SIZE],SAProjection *o){
  return sa_project_internal(g,corners,mask,o,NULL,0);
}
static inline int sa_project_expanded(const SAGeometry *g,const int32_t corners[4][3],
    uint8_t mask[SA_MASK_SIZE*SA_MASK_SIZE],SAProjection *o,SAReceiverFit *fit){
  return fit && sa_project_internal(g,corners,mask,o,fit,0) && !o->clipped && !o->border;
}
static inline int sa_project_pickup(const SAGeometry *g,const int32_t corners[4][3],
    uint8_t mask[SA_MASK_SIZE*SA_MASK_SIZE],SAProjection *o,SAReceiverFit *fit){
  return fit && sa_project_internal(g,corners,mask,o,fit,1) && !o->clipped && !o->border;
}
/* The original intensity is 100% of these established alpha peaks.
 * Trial density is parsed once; adjust just the feather amplitude. Keep
 * a moderate minimum to avoid inadvertently making the shadows invisible. */
enum { SA_ACTOR_ALPHA=96, SA_PICKUP_ALPHA=80, SA_DENSITY_MIN=25, SA_DENSITY_DEFAULT=100 };
static inline unsigned sa_density_percent(const char *s,size_t n){
  unsigned value=0;
  if(!s || !n || n>3u)return SA_DENSITY_DEFAULT;
  for(size_t i=0;i<n;++i){
    if(s[i]<'0' || s[i]>'9')return SA_DENSITY_DEFAULT;
    value=value*10u+(unsigned)(s[i]-'0');
  }
  return value>=SA_DENSITY_MIN && value<=SA_DENSITY_DEFAULT?value:SA_DENSITY_DEFAULT;
}
static inline int sa_density_peak(unsigned pickup,unsigned percent){
  if(percent<SA_DENSITY_MIN || percent>SA_DENSITY_DEFAULT)percent=SA_DENSITY_DEFAULT;
  return (int)(((pickup?SA_PICKUP_ALPHA:SA_ACTOR_ALPHA)*percent+50u)/100u);
}
/* Same triangular feather as the maintained 2002 fix. Separable,
 * coverage union first; no opacity accumulation. */
/* A triangular nine-tap filter can be evaluated via rolling sums, exactly
 * (integer arithmetic, same zero padding and rounding as phase D). */
static inline void sa_feather_style(const uint8_t *mask,uint8_t *alpha,int radius,int peak){
  const int w=radius+1,den=w*w*w*w;
  unsigned short temp[SA_MASK_SIZE*SA_MASK_SIZE];
  for(int y=0;y<SA_MASK_SIZE;++y){
    const uint8_t *row=mask+y*SA_MASK_SIZE;
    int left=row[0]!=0,right=0,sum=w*left;
    for(int k=1;k<=w;++k){int v=row[k]!=0;right+=v;sum+=(w-k)*v;}
    for(int x=0;x<SA_MASK_SIZE;++x){
      temp[y*SA_MASK_SIZE+x]=(unsigned short)sum;
      sum+=right-left;
      int next=x+1<SA_MASK_SIZE && row[x+1]!=0;
      left+=next-(x>=radius && row[x-radius]!=0);
      right+=(x+w+1<SA_MASK_SIZE && row[x+w+1]!=0)-next;
    }
  }
  for(int x=0;x<SA_MASK_SIZE;++x){
    int left=temp[x],right=0,sum=w*left;
    for(int k=1;k<=w;++k){int v=temp[k*SA_MASK_SIZE+x];right+=v;sum+=(w-k)*v;}
    for(int y=0;y<SA_MASK_SIZE;++y){
      alpha[y*SA_MASK_SIZE+x]=(uint8_t)((peak*sum+den/2)/den);
      sum+=right-left;
      int next=y+1<SA_MASK_SIZE?temp[(y+1)*SA_MASK_SIZE+x]:0;
      left+=next-(y>=radius?temp[(y-radius)*SA_MASK_SIZE+x]:0);
      right+=(y+w+1<SA_MASK_SIZE?temp[(y+w+1)*SA_MASK_SIZE+x]:0)-next;
    }
  }
}
/* Visual masks are unions of binary 0/255 texels. Limit the exact
 * separable filter to the nonzero bounding rectangle plus its radius.
 * Outside the rectangle both passes are identically zero. */
static inline unsigned sa_feather_cropped(const uint8_t *mask,uint8_t *alpha,int radius,int peak){
  const int w=radius+1,den=w*w*w*w;
  int minx=SA_MASK_SIZE,miny=SA_MASK_SIZE,maxx=0,maxy=0;
  for(int y=0;y<SA_MASK_SIZE;++y){
    const uint8_t *row=mask+y*SA_MASK_SIZE,*first=memchr(row,255,SA_MASK_SIZE);
    if(!first)continue;
    int x=(int)(first-row);
    if(x<minx)minx=x;
    if(miny==SA_MASK_SIZE)miny=y;
    maxy=y+1;
    if(maxx<SA_MASK_SIZE && memchr(row+maxx,255,(size_t)(SA_MASK_SIZE-maxx))){
      int end=SA_MASK_SIZE;
      while(!row[end-1])--end;
      maxx=end;
    }
  }
  if(miny==SA_MASK_SIZE){memset(alpha,0,SA_MASK_SIZE*SA_MASK_SIZE);return 1;}
  int x0=minx>=radius?minx-radius:0,y0=miny>=radius?miny-radius:0;
  int x1=maxx+radius<SA_MASK_SIZE?maxx+radius:SA_MASK_SIZE;
  int y1=maxy+radius<SA_MASK_SIZE?maxy+radius:SA_MASK_SIZE;
  /* Dense masks take the existing full path rather than paying for crop
   * bookkeeping. No change in alpha or quality for either case. */
  if((x1-x0)*(y1-y0)>SA_MASK_SIZE*SA_MASK_SIZE*5/8){
    sa_feather_style(mask,alpha,radius,peak);return 0;
  }
  unsigned short temp[SA_MASK_SIZE*SA_MASK_SIZE];
  memset(alpha,0,SA_MASK_SIZE*SA_MASK_SIZE);
  for(int y=miny;y<maxy;++y){
    const uint8_t *row=mask+y*SA_MASK_SIZE;
    int left=0,right=0,sum=0;
    for(int k=-radius;k<=w;++k){
      int x=x0+k,v=x>=0&&x<SA_MASK_SIZE&&row[x]!=0;
      if(k<=0)left+=v;else right+=v;
      sum+=(w-(k<0?-k:k))*v;
    }
    for(int x=x0;x<x1;++x){
      temp[y*SA_MASK_SIZE+x]=(unsigned short)sum;
      sum+=right-left;
      int next=x+1<SA_MASK_SIZE && row[x+1]!=0;
      left+=next-(x>=radius && row[x-radius]!=0);
      right+=(x+w+1<SA_MASK_SIZE && row[x+w+1]!=0)-next;
    }
  }
  for(int x=x0;x<x1;++x){
    int left=0,right=0,sum=0;
    for(int k=-radius;k<=w;++k){
      int y=y0+k,v=y>=miny&&y<maxy?temp[y*SA_MASK_SIZE+x]:0;
      if(k<=0)left+=v;else right+=v;
      sum+=(w-(k<0?-k:k))*v;
    }
    for(int y=y0;y<y1;++y){
      alpha[y*SA_MASK_SIZE+x]=(uint8_t)((peak*sum+den/2)/den);
      sum+=right-left;
      int next=y+1>=miny&&y+1<maxy?temp[(y+1)*SA_MASK_SIZE+x]:0;
      left+=next-(y-radius>=miny&&y-radius<maxy?temp[(y-radius)*SA_MASK_SIZE+x]:0);
      right+=(y+w+1>=miny&&y+w+1<maxy?temp[(y+w+1)*SA_MASK_SIZE+x]:0)-next;
    }
  }
  return 1;
}
static inline void sa_feather(const uint8_t *mask,uint8_t *alpha){
  sa_feather_style(mask,alpha,4,SA_ACTOR_ALPHA);
}
static inline void sa_feather_pickup(const uint8_t *mask,uint8_t *alpha){
  sa_feather_style(mask,alpha,5,SA_PICKUP_ALPHA);
}
#endif
