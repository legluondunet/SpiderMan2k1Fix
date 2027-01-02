/* S7. The native menu continues drawing the world while its gameplay
 * clock is stopped. Keep only a validated prefix of the preceding pose.
 * The existing frame reset clears the geometry counters but leaves the
 * vertex, export and triangle storage in place. No renderer pointers are
 * dereferenced from this cache. Ownership and the draw queue stay live. */
enum { SA_PAUSE_PARTS=64, SA_PAUSE_REFRESH=31 };
typedef struct {
  uint32_t part,mesh,material,header[5],matrix[16];
  unsigned vertices,faces,plain,derived,reference;
  unsigned char end[sizeof(SAGeometry)-offsetof(SAGeometry,nv)];
} SAPausePart;
typedef struct {
  uint32_t key[11];
  unsigned reuse,filled;
  SAPausePart parts[SA_PAUSE_PARTS];
} SAPausePose;
static SAPausePose shadow_pause_poses[SHADOW_MESH_ACTORS];
static unsigned shadow_s7_pause,shadow_pause_active,shadow_pause_age;
static uint32_t shadow_pause_tick,shadow_pause_resource;
static unsigned shadow_pause_frames,shadow_pause_hits,shadow_pause_decodes,shadow_pause_refreshes;

#if !defined(SA_PAUSE_TEST_INPUT)
static int shadow_pause_sample(LONG flip,uint32_t *resource,uint32_t *tick){
#if defined(__i386__)
  /* The ribbon can persist for a presentation after unpausing. The
   * native gate must still be closed. The third timer is gameplay time. */
  if(*(const volatile uint32_t *)(uintptr_t)0x5fae98u!=1u ||
     *(const volatile uint32_t *)(uintptr_t)0x60cfb0u ||
     *(const volatile uint32_t *)(uintptr_t)0x6151f8u ||
     !(native_pause_source_visible_near_flip(flip) || native_pause43_visible_near_flip(flip)))return 0;
  *resource=*(const volatile uint32_t *)(uintptr_t)0x6b4668u;
  *tick=*(const volatile uint32_t *)(uintptr_t)0x6b4ca8u;
  return *resource!=0;
#else
  (void)flip;(void)resource;(void)tick;return 0;
#endif
}
#endif

static void shadow_pause_begin(LONG flip){
  uint32_t resource=0,tick=0;
  if(!shadow_s7_pause || !shadow_s4 || shadow_projection_mode!=2u ||
     !shadow_pause_sample(flip,&resource,&tick) || !resource){
    shadow_pause_active=0;return;
  }
  unsigned same=shadow_pause_active && flip>0 && shadow_mesh_flip==flip-1 &&
    shadow_pause_tick==tick && shadow_pause_resource==resource && !shadow_mesh_overflow;
  /* Bound the lifetime of in-place resource data even on a motionless
   * screen. Use a period independent of the 120-frame timing samples. */
  if(same && shadow_pause_age>=SA_PAUSE_REFRESH){
    same=0;++shadow_pause_refreshes;
  }
  shadow_pause_age=same?shadow_pause_age+1u:1u;
  shadow_pause_active=1;shadow_pause_tick=tick;shadow_pause_resource=resource;
  ++shadow_pause_frames;
  for(unsigned i=0;i<SHADOW_MESH_ACTORS;++i){
    SAPausePose *p=&shadow_pause_poses[i];
    const ShadowMeshActor *a=&shadow_mesh_actors[i];
    const SAGeometry *g=&shadow_projection_mesh[i];
    p->reuse=same && i<shadow_mesh_count && !a->refused && !a->duplicate && !a->excluded &&
      a->expected && a->expected==p->filled && a->calls==p->filled &&
      a->valid_stream==p->filled && !g->failed && g->parts==p->filled;
    p->filled=0;
  }
}

static void shadow_pause_owner(unsigned i,const ShadowMeshActor *a,const unsigned char *body){
  SAPausePose *p=&shadow_pause_poses[i];
  const uint32_t key[]={a->owner,a->resource,a->vtable,a->type,a->direct,a->expected,
    a->receivers[0],a->receivers[1],spider_shadow_u32(body+8),
    spider_shadow_u32(body+12),spider_shadow_u32(body+16)};
  _Static_assert(sizeof(key)==sizeof(p->key),"pause identity");
  if(memcmp(key,p->key,sizeof(key)))p->reuse=0;
  memcpy(p->key,key,sizeof(key));
}

/* A change at part N invalidates N and the entire suffix. Parts may
 * reference a preceding part's exported vertices. Never splice in a
 * suffix after decoding has overwritten any of those arrays. */
static int shadow_pause_reuse(SAPausePose *p,ShadowMeshActor *a,unsigned i,uint32_t part,
    uint32_t mesh,uint32_t material,const uint32_t header[5],const uint32_t matrix[16],
    unsigned nv,unsigned nf){
  SAPausePart *b=&p->parts[p->filled];
  SAGeometry *g=&shadow_projection_mesh[i];
  if(p->reuse && b->part==part && b->mesh==mesh && b->material==material &&
     b->vertices==nv && b->faces==nf && !memcmp(b->header,header,sizeof(b->header)) &&
     !memcmp(b->matrix,matrix,sizeof(b->matrix))){
    memcpy((unsigned char*)g+offsetof(SAGeometry,nv),b->end,sizeof(b->end));
    a->plain+=b->plain;a->derived+=b->derived;a->reference+=b->reference;
    ++a->valid_stream;a->vertices+=nv;a->faces+=nf;
    shadow_projection_mesh_seq[i]=++shadow_projection_sequence;
    ++p->filled;++shadow_pause_hits;
    return 1;
  }
  p->reuse=0;
  b->part=part;b->mesh=mesh;b->material=material;b->vertices=nv;b->faces=nf;
  memcpy(b->matrix,matrix,sizeof(b->matrix));memcpy(b->header,header,sizeof(b->header));
  b->plain=a->plain;b->derived=a->derived;b->reference=a->reference;
  return 0;
}
static void shadow_pause_record(SAPausePose *p,const ShadowMeshActor *a,const SAGeometry *g){
  if(g->failed || g->parts!=p->filled+1u)return;
  SAPausePart *b=&p->parts[p->filled++];
  b->plain=a->plain-b->plain;b->derived=a->derived-b->derived;b->reference=a->reference-b->reference;
  memcpy(b->end,(const unsigned char*)g+offsetof(SAGeometry,nv),sizeof(b->end));
  ++shadow_pause_decodes;
}
