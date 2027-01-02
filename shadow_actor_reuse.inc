/* A captured owner is only an eviction hint. The normal live checks in
 * shadow_visual_owner and the exact slot key still govern every draw. */
static int shadow_visual_pending(const SAVisualSlot *slot){
  for(unsigned i=0;i<shadow_mesh_count;++i){
    const ShadowMeshActor *a=&shadow_mesh_actors[i];
    if(a->owner==slot->cached_owner && (a->receivers[0]==slot->cached_quad ||
       a->receivers[1]==slot->cached_quad))return 1;
  }
  return 0;
}
static SAVisualSlot *shadow_visual_slot(uintptr_t quad,LONG flip){
  SAVisualSlot *old=NULL;
  for(unsigned i=0;i<SA_VISUAL_CAP;++i){
    SAVisualSlot *s=&shadow_visual_slots[i];
    if(s->quad && s->flip==flip)continue;
    if(s->cached_quad==quad)return s;
    if(!old || !s->cache_valid || s->flip<old->flip)old=s;
  }
  /* A newcomer can otherwise evict a still-visible caster, which evicts
   * the next one in turn. Never move a slot or steal a tile in use. */
  if(!shadow_s8_reuse || !old || !old->cache_valid ||
     shadow_mesh_flip!=flip || !shadow_visual_pending(old))return old;
  SAVisualSlot *unused=NULL;
  for(unsigned i=0;i<SA_VISUAL_CAP;++i){
    SAVisualSlot *s=&shadow_visual_slots[i];
    if(s==old || (s->quad && s->flip==flip))continue;
    if(!s->cache_valid){unused=s;break;}
    if((!unused || s->flip<unused->flip) && !shadow_visual_pending(s))unused=s;
  }
  if(unused){++shadow_s8_preserved;return unused;}
  return old;
}
/* With horizontal receiver axes, neither dot product in an orthogonal
 * projection depends on vertex Y. Only validated finite geometry reaches
 * here. The receiver itself must still match in all three coordinates.
 * Pickups use an oblique light and must retain the full comparison. */
static int shadow_visual_same(const SAVisualSlot *s,uintptr_t quad,uintptr_t owner,
    const SAGeometry *g,const int32_t corners[4][3],unsigned pickup,unsigned clip){
  if(!s->cache_valid || s->cached_pickup!=pickup || s->cached_clip!=clip ||
     s->cached_quad!=quad || s->cached_owner!=owner || s->nv!=g->nv || s->nt!=g->nt ||
     (shadow_atlas_mode?!s->staged_valid:(!s->alpha_valid || s->alpha_rgb!=shadow_hd_rgb8 || !s->texture)) ||
     memcmp(s->corners,corners,sizeof(s->corners)))return 0;
  unsigned vertical=memcmp(s->vertices,g->vertices,g->nv*sizeof(g->vertices[0]))!=0;
  if(vertical){
    if(!shadow_s8_reuse || pickup || clip || corners[0][1]!=corners[1][1] ||
       corners[0][1]!=corners[2][1] || corners[0][1]!=corners[3][1])return 0;
    for(unsigned i=0;i<g->nv;++i){
      const SA3 *a=s->vertices+i,*b=g->vertices+i;
      if(memcmp(&a->x,&b->x,sizeof(float)) || memcmp(&a->z,&b->z,sizeof(float)))return 0;
    }
  }
  if(memcmp(s->triangles,g->triangles,g->nt*sizeof(g->triangles[0])) ||
     (!shadow_atlas_mode && IDirectDrawSurface7_IsLost(s->texture)!=DD_OK))return 0;
  shadow_s8_vertical+=vertical;
  return 1;
}
