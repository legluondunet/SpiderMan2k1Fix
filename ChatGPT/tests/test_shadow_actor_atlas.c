#include "../../shadow_actor_atlas.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>

enum { N=128, STRIDE=28, PITCH=512*4+13 };
_Static_assert(SA_MASK_SIZE==128 && SA_ATLAS_COLS==4 && SA_ATLAS_ROWS==2 &&
               SA_ATLAS_W==512 && SA_ATLAS_H==256,"unexpected shadow atlas layout");
static uint8_t masks[8][N*N],atlas[1+256*PITCH+1],expected[sizeof(atlas)];

static void check_edges(void){
  uint8_t a[N*N]={0};
  assert(!sa_atlas_safe(NULL) && sa_atlas_safe(a));
  for(unsigned i=0;i<N;++i){
    unsigned edges[]={i,(N-1)*N+i,i*N,i*N+N-1};
    for(unsigned j=0;j<4;++j){
      a[edges[j]]=1;
      assert(!sa_atlas_safe(a));
      a[edges[j]]=0;
    }
  }
}

static void check_vertices(void){
  const float uv[8][2]={{0,0},{1,0},{1,1},{0,1},{.2f,.7f},{.9f,.1f},{.5f,.5f},{0,.8f}};
  uint8_t in[1+8*STRIDE],before[sizeof(in)],out[sizeof(in)+1],want[sizeof(out)];
  for(unsigned i=0;i<sizeof(in);++i)in[i]=(uint8_t)(i*19);
  for(unsigned i=0;i<8;++i)memcpy(in+1+i*STRIDE+20,uv[i],8);
  memcpy(before,in,sizeof(in));
  for(unsigned tile=0;tile<8;++tile)for(unsigned n=3;n<=8;++n){
    memset(out,0xa5,sizeof(out));
    memcpy(want,out,sizeof(out));
    for(unsigned i=0;i<n;++i){
      float mapped[]={(uv[i][0]+tile%4)*.25f,(uv[i][1]+tile/4)*.5f};
      memcpy(want+1+i*STRIDE,before+1+i*STRIDE,20);
      memcpy(want+1+i*STRIDE+20,mapped,8);
    }
    assert(sa_atlas_vertices(out+1,in+1,n,tile));
    assert(!memcmp(before,in,sizeof(in)) && !memcmp(want,out,sizeof(out)));
  }
  /* Even an invalid last vertex must leave the entire destination alone. */
  memset(out,0xa5,sizeof(out));
  memcpy(want,out,sizeof(out));
  assert(!sa_atlas_vertices(NULL,in+1,3,0));
  assert(!sa_atlas_vertices(out+1,NULL,3,0));
  assert(!sa_atlas_vertices(out+1,in+1,3,8));
  assert(!sa_atlas_vertices(out+1,in+1,3,UINT_MAX));
  const unsigned counts[]={0,1,2,9,UINT_MAX};
  for(unsigned i=0;i<sizeof(counts)/sizeof(*counts);++i)
    assert(!sa_atlas_vertices(out+1,in+1,counts[i],0));
  const float bad[]={-0.001f,1.0001f,NAN,INFINITY,-INFINITY};
  for(unsigned i=0;i<sizeof(bad)/sizeof(*bad);++i)for(unsigned k=0;k<2;++k){
    memcpy(in,before,sizeof(in));
    memcpy(in+1+7*STRIDE+20+k*4,&bad[i],4);
    assert(!sa_atlas_vertices(out+1,in+1,8,7));
  }
  assert(!memcmp(want,out,sizeof(out)));
}

static void write_tile(unsigned tile,const uint8_t *alpha,uint32_t rgb){
  for(unsigned y=0;y<N;++y)for(unsigned x=0;x<N;++x){
    uint32_t pixel=((uint32_t)alpha[y*N+x]<<24)|rgb;
    memcpy(expected+1+(tile/4*N+y)*PITCH+(tile%4*N+x)*4,&pixel,4);
  }
  sa_atlas_write(atlas+1,PITCH,alpha,rgb,tile);
  assert(!memcmp(atlas,expected,sizeof(atlas)));
}

/* Reference standalone alpha with CLAMP versus the actual atlas with WRAP.
 * The half-texel offset lets the sampler cross a seam at either endpoint. */
static double sample(const uint8_t *standalone,double u,double v){
  double x=u*(standalone?N:512)-.5,y=v*(standalone?N:256)-.5;
  int x0=(int)floor(x),y0=(int)floor(y);
  double fx=x-x0,fy=y-y0,sum=0;
  for(int j=0;j<2;++j)for(int i=0;i<2;++i){
    int sx=x0+i,sy=y0+j;
    unsigned alpha;
    if(standalone){
      sx=sx<0?0:sx>=N?N-1:sx;
      sy=sy<0?0:sy>=N?N-1:sy;
      alpha=standalone[sy*N+sx];
    }else{
      uint32_t pixel;
      memcpy(&pixel,atlas+1+((sy+256)%256)*PITCH+((sx+512)%512)*4,4);
      alpha=pixel>>24;
    }
    sum+=alpha*(i?fx:1-fx)*(j?fy:1-fy);
  }
  return sum;
}

static void check_atlas(void){
  memset(atlas,0x5c,sizeof(atlas));
  memcpy(expected,atlas,sizeof(atlas));
  sa_atlas_write(NULL,PITCH,masks[0],0,0);
  sa_atlas_write(atlas+1,PITCH,NULL,0,0);
  sa_atlas_write(atlas+1,PITCH,masks[0],0,8);
  sa_atlas_write(atlas+1,512*4-1,masks[0],0,0);
  assert(!memcmp(atlas,expected,sizeof(atlas)));
  for(unsigned t=0;t<8;++t){
    for(unsigned y=1;y<N-1;++y)for(unsigned x=1;x<N-1;++x)
      masks[t][y*N+x]=(uint8_t)(1+(x*13+y*23+t*31)%255);
    assert(sa_atlas_safe(masks[t]));
    write_tile(t,masks[t],0x123450+t);
  }
  const float offsets[]={0,.25f,.5f,.75f,1,1.5f,37.25f,64,126.5f,127,127.25f,127.5f,127.75f,128};
  const unsigned n=sizeof(offsets)/sizeof(*offsets);
  for(unsigned t=0;t<8;++t)for(unsigned i=0;i<n;++i)for(unsigned j=0;j<n;++j){
    uint8_t in[3*STRIDE]={0},out[sizeof(in)];
    float uv[]={offsets[i]/N,offsets[j]/N},mapped[2];
    memcpy(in+20,uv,8);
    assert(sa_atlas_vertices(out,in,3,t));
    memcpy(mapped,out+20,8);
    assert(sample(masks[t],uv[0],uv[1])==sample(NULL,mapped[0],mapped[1]));
  }
  memset(masks[5],0,sizeof(masks[5]));
  write_tile(5,masks[5],0x332211);
}

static void check_regions(void){
  /* Enumerate every previous atlas, every subset still resident after
   * staging, and every next set of live casters. Derive bounds from the
   * row and column bitsets independently of the production tile walk. */
  for(unsigned written=0;written<256;++written){
    for(unsigned resident=written;;resident=(resident-1u)&written){
      for(unsigned live=0;live<256;++live){
        unsigned changed=(written^live)|(written&live&~resident);
        if(!written || !changed)changed=255u;
        unsigned cols=(changed|(changed>>4))&15u;
        SAUploadRect r=sa_atlas_region(written,resident,live);
        assert(r.x0==N*((cols&1)?0u:(cols&2)?1u:(cols&4)?2u:3u));
        assert(r.x1==N*((cols&8)?4u:(cols&4)?3u:(cols&2)?2u:1u));
        assert(r.y0==((changed&15)?0u:N));
        assert(r.y1==((changed&240)?2u*N:N));
      }
      if(!resident)break;
    }
  }
}

static void check_update(unsigned written,unsigned resident,unsigned live,uint32_t rgb){
  static const uint8_t empty[N*N]={0};
  const uint8_t *tiles[8];
  SAUploadRect r=sa_atlas_region(written,resident,live);
  memset(atlas,0x5c,sizeof(atlas));
  memset(expected,0x5c,sizeof(expected));
  for(unsigned t=0;t<8;++t){
    unsigned bit=1u<<t;
    if(written)sa_atlas_write(atlas+1,PITCH,(written&bit)?masks[t]:empty,rgb,t);
    tiles[t]=!(live&bit)?empty:(resident&bit)?masks[t]:masks[(t+3)%8];
    sa_atlas_write(expected+1,PITCH,tiles[t],rgb,t);
  }
  /* A write-only lock can return garbage, including for unchanged tiles
   * between two updates. Its pointer already includes both offsets. */
  uint8_t *locked=atlas+1+r.y0*PITCH+r.x0*4;
  for(unsigned y=0;y<r.y1-r.y0;++y)
    memset(locked+y*PITCH,0xa5,(r.x1-r.x0)*4);
  sa_atlas_write_region(locked,PITCH,tiles,rgb,r);
  assert(!memcmp(atlas,expected,sizeof(atlas)));
}

static void check_region_pixels(void){
  /* Exercise all-zero runs, mixed four-pixel groups and full alpha. */
  for(unsigned t=0;t<8;++t)for(unsigned y=1;y<N-1;++y)for(unsigned x=1;x<N-1;++x)
    masks[t][y*N+x]=((x/4+y+t)%3)?(uint8_t)(x*17+y*13+t*47):0;
  for(unsigned changed=1;changed<256;++changed){
    unsigned same=255u^changed;
    check_update(255,same,255,0x123456);        /* replacement */
    check_update(255,same,same,0x102030);       /* stale, no longer resident */
    check_update(same,same,255,0);              /* newly occupied */
    check_update(0,0,changed,0xfedcba);         /* first lock or recreation */
  }
  check_update(0x73,0x21,0xad,0x091122);        /* mixed change and clearing */
}

int main(void){
  check_edges();
  check_vertices();
  check_atlas();
  check_regions();
  check_region_pixels();
  puts("shadow atlas: FVF, invalid inputs, tile isolation, clearing, bilinear seams and S3 regions OK");
  return 0;
}
