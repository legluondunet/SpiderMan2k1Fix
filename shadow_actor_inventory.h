#ifndef SPIDER_SHADOW_ACTOR_INVENTORY_H
#define SPIDER_SHADOW_ACTOR_INVENTORY_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
/* Passive inventory of the native receiver list; NOT proof of a draw.
 * Every read is bounded and provided by the caller. No native writes. */
enum { SPIDER_SHADOW_INVENTORY_CAP=128, SPIDER_SHADOW_SAMPLE_ACTORS=16 };
typedef int (*SpiderShadowInventoryRead)(uintptr_t,void*,size_t);
typedef struct {
  uint32_t quad,owner,vtable,descriptor;
  unsigned kind,resource,parts,color,named;
  int32_t corners[4][3],position[3];
} SpiderShadowReceiverSample;
typedef struct {
  SpiderShadowReceiverSample samples[SPIDER_SHADOW_SAMPLE_ACTORS];
  unsigned count,quads,named,player_direct,player_alt,generic,pickup,unmatched;
  unsigned aliases,quad_incomplete,body_incomplete;
} SpiderShadowInventory;
static inline uint32_t spider_shadow_u32(const unsigned char *p) {
  uint32_t v;memcpy(&v,p,4);return v;
}
static inline int spider_shadow_addr(uint32_t p,size_t bytes) {
  return p>=0x10000u && !(p&3u) && bytes<=UINT32_MAX-p;
}
/* One ownership rule shared by capture and draw-time revalidation.
 * Black Cat's class-specific native quad is exclusive, not additive. */
static inline int spider_shadow_resolve_receivers(SpiderShadowInventoryRead read,
    uint32_t owner,const unsigned char *body,unsigned blackcat_verified,uint32_t out[2]){
  uint32_t cls=spider_shadow_u32(body);
  out[0]=out[1]=0;
  if(cls==0x53c464u){
    return spider_shadow_addr(owner,0xac8u) && read(owner+0xac0u,out,8);
  }
  if(cls==0x53b448u){
    if(!blackcat_verified || body[0x38]!=0x3fu || body[0x39]!=1u)return 0;
    return spider_shadow_addr(owner,0x340u) && read(owner+0x33cu,out,4);
  }
  if(body[0x46]&8u)out[0]=spider_shadow_u32(body+0xcc);
  return 1;
}
/* A native player shadow can enter the view before the player mesh.
 * Only the live main receiver can supply an origin in that case.
 * This lookup never authorizes rendering a pose from a previous frame. */
static inline int spider_shadow_player_origin(SpiderShadowInventoryRead read,
    uint32_t quad,int32_t position[3]){
  uint32_t player,receivers[2];
  unsigned char body[0x14];
  if(!spider_shadow_addr(quad,0x84u) || !read(0x6a9038u,&player,4) ||
     !spider_shadow_addr(player,0xac8u) || !read(player,body,sizeof(body)) ||
     spider_shadow_u32(body)!=0x53c464u || !read(player+0xac0u,receivers,sizeof(receivers)) ||
     receivers[0]!=quad || receivers[1]==quad)return 0;
  memcpy(position,body+8,3u*sizeof(*position));return 1;
}
static inline unsigned spider_shadow_parts(SpiderShadowInventoryRead read, unsigned resource){
  uint16_t n=0;
  if(resource>255u || !read(0x6b2440u+68u*resource+0x38u,&n,2) || n>256u)return 0;
  return n;
}
static inline void spider_shadow_inventory_claim(
  SpiderShadowInventoryRead read,SpiderShadowInventory *r,
  SpiderShadowReceiverSample *q,unsigned nq, uint32_t owner,
  const unsigned char *body,uint32_t quad,unsigned kind) {
  unsigned i;
  if(!quad)return;
  for(i=0;i<nq;++i)if(q[i].quad==quad) {
    if(kind>=3 && !q[i].named)return;
    if(q[i].owner) {
      if(q[i].owner!=owner || q[i].kind!=kind)++r->aliases;
      return;
    }
    q[i].owner=owner;q[i].vtable=spider_shadow_u32(body);
    q[i].kind=kind;q[i].resource=body[0x1f];
    memcpy(q[i].position,body+8,12);
    q[i].parts=spider_shadow_parts(read,q[i].resource);
    return;
  }
}
static inline int spider_shadow_seen(const uint32_t *seen,unsigned n,uint32_t p){
  unsigned i;for(i=0;i<n;++i)if(seen[i]==p)return 1;return 0;
}
static inline void spider_shadow_inventory(SpiderShadowInventoryRead read,uint32_t descriptor,
                                          unsigned blackcat_verified,SpiderShadowInventory *r) {
  static const uint32_t heads[]={0x6a9038u,0x60fb94u,0x56efe4u,0x60dab8u,0x60daacu,
    0x56e89cu,0x56e990u,0x56e994u,0x60dab4u};
  static const unsigned offsets[]={0x10,0x3c,0x48,0x54};
  SpiderShadowReceiverSample q[SPIDER_SHADOW_INVENTORY_CAP]={0};
  uint32_t seen[SPIDER_SHADOW_INVENTORY_CAP],p=0,prev=0,player=0;
  unsigned i,j,nq=0,n=0;
  unsigned char data[0xd0];
  memset(r,0,sizeof(*r));
  if(!read || !descriptor || !read(0x56eb2cu,&p,4)) {r->quad_incomplete=1;return;}
  while(p) {
    if(n==SPIDER_SHADOW_INVENTORY_CAP || !spider_shadow_addr(p,0x84u) ||
       spider_shadow_seen(seen,n,p) || !read(p,data,0x84u) ||
       spider_shadow_u32(data+4)!=prev) {r->quad_incomplete=1;break;}
    seen[n++]=p;++r->quads;
    if(spider_shadow_u32(data)==0x53b35cu) {
      SpiderShadowReceiverSample *s=&q[nq++];
      s->quad=p;s->descriptor=spider_shadow_u32(data+0x60);
      s->named=s->descriptor==descriptor;r->named+=s->named;
      s->color=spider_shadow_u32(data+0x6c)&0xffffffu;
      for(j=0;j<4u;++j)memcpy(s->corners[j],data+offsets[j],12);
    }
    prev=p;p=spider_shadow_u32(data+8);
  }
  if(!nq)return;
  if(!read(heads[0],&player,4)){r->body_incomplete=1;player=0;}
  /* The exact player class has two specialized native receivers. */
  if(spider_shadow_addr(player,0xac8u) && read(player,data,0xd0u) &&
     spider_shadow_u32(data)==0x53c464u) {
    uint32_t special[2];
    if(spider_shadow_resolve_receivers(read,player,data,blackcat_verified,special)) {
      spider_shadow_inventory_claim(read,r,q,nq,player,data,special[0],1);
      spider_shadow_inventory_claim(read,r,q,nq,player,data,special[1],2);
    }else r->body_incomplete=1;
  }
  /* The update loop itself handles generic +0xcc shadows on these heads.
   * Flag bit 3 and exact named-quad membership are required. No guess by size. */
  for(i=0;i<sizeof(heads)/sizeof(heads[0]);++i){
    n=0;prev=0;
    if(!read(heads[i],&p,4)){r->body_incomplete=1;continue;}
    while(p){
      if(n==SPIDER_SHADOW_INVENTORY_CAP || !spider_shadow_addr(p,0xd0u) ||
         spider_shadow_seen(seen,n,p) || !read(p,data,sizeof(data)) ||
         spider_shadow_u32(data+0x34)!=prev){r->body_incomplete=1;break;}
      seen[n++]=p;
      uint32_t cls=spider_shadow_u32(data),receivers[2];
      if(cls!=0x53c464u && spider_shadow_resolve_receivers(read,p,data,blackcat_verified,receivers))
        spider_shadow_inventory_claim(read,r,q,nq,p,data,receivers[0],cls==0x53bc5cu?4:3);
      prev=p;p=spider_shadow_u32(data+0x20);
    }
  }
  /* Count and report player first, then generic actors and exact named pickups. */
  for(i=0;i<nq;++i)switch(q[i].kind){
    case 1:++r->player_direct;break;case 2:++r->player_alt;break;
    case 3:++r->generic;break;case 4:++r->pickup;break;default:r->unmatched+=q[i].named;break;
  }
  for(j=1;j<=4u;++j)for(i=0;i<nq;++i)
    if(q[i].kind==j && r->count<SPIDER_SHADOW_SAMPLE_ACTORS)
      r->samples[r->count++]=q[i];
}
#endif
