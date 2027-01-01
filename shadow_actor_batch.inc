/* Opt-in presentation-local batching. Shadow geometry and masks are final at
 * preparation time. Delay only the texture transfer until the first eligible
 * draw, so we can write several already prepared masks with a single lock.
 * No D3D state or locked surface is carried across calls. */
static void shadow_atlas_stage(SAVisualSlot *slot,const uint8_t *alpha){
  unsigned bit=1u<<(unsigned)(slot-shadow_visual_slots);
  if(!slot->staged_valid || memcmp(slot->staged,alpha,sizeof(slot->staged))){
    memcpy(slot->staged,alpha,sizeof(slot->staged));
    slot->staged_safe=sa_atlas_safe(alpha);
    slot->staged_valid=1;
    shadow_atlas_resident&=~bit;
  }
}
static void shadow_atlas_drop(void){
  shadow_atlas_resident=0;
  if(shadow_atlas_surface)IDirectDrawSurface7_Release(shadow_atlas_surface);
  shadow_atlas_surface=NULL;
}
static void shadow_atlas_stop(void){
  shadow_atlas_resident=0;
  if(!shadow_atlas_failed)
    log_line("SHADOW-ATLAS: driver refused shared texture, using individual surfaces");
  shadow_atlas_failed=1;
}
static int shadow_atlas_write_all(IDirectDrawSurface7 *source,unsigned live){
  static const uint8_t empty[SA_MASK_SIZE*SA_MASK_SIZE]={0};
  DDSURFACEDESC2 desc;
  if(!shadow_atlas_surface && !shadow_visual_create_texture(source,SA_ATLAS_W,SA_ATLAS_H,&shadow_atlas_surface))return 0;
  memset(&desc,0,sizeof(desc));desc.dwSize=sizeof(desc);
  if(FAILED(IDirectDrawSurface7_Lock(shadow_atlas_surface,NULL,&desc,DDLOCK_WAIT|DDLOCK_WRITEONLY,NULL)))return 0;
  int ok=shadow_visual_lock_valid(&desc,SA_ATLAS_W) &&
         desc.dwWidth==SA_ATLAS_W && desc.dwHeight==SA_ATLAS_H;
  /* Populate every tile, even after surface loss or a change of source.
   * Inactive slots have zero alpha, including the outermost texels. */
  if(ok)for(unsigned i=0;i<SA_VISUAL_CAP;++i)
    sa_atlas_write(desc.lpSurface,(size_t)desc.lPitch,
      (live&(1u<<i))?shadow_visual_slots[i].staged:empty,shadow_hd_rgb8,i);
  if(FAILED(IDirectDrawSurface7_Unlock(shadow_atlas_surface,NULL)))return 0;
  return ok;
}
static void shadow_atlas_flush(LONG flip,IDirectDrawSurface7 *source){
  unsigned live=0,dirty=0;
  if(shadow_atlas_failed || shadow_atlas_flip==flip)return;
  shadow_atlas_flip=flip;
  if(shadow_atlas_surface && IDirectDrawSurface7_IsLost(shadow_atlas_surface)!=DD_OK)
    shadow_atlas_drop();
  if(shadow_atlas_rgb!=shadow_hd_rgb8)shadow_atlas_resident=0;
  for(unsigned i=0;i<SA_VISUAL_CAP;++i){
    const SAVisualSlot *s=&shadow_visual_slots[i];
    if(!s->quad || s->flip!=flip || !s->staged_valid || !s->staged_safe)continue;
    live|=1u<<i;
    if(!(shadow_atlas_resident&(1u<<i)) &&
       (!s->alpha_valid || s->alpha_rgb!=shadow_hd_rgb8 ||
        memcmp(s->alpha,s->staged,sizeof(s->alpha))))++dirty;
  }
  /* Reuse unchanged resident tiles. One or two outstanding changes are
   * cheaper to handle with the existing dedicated dirty rectangles. */
  if(dirty<3u)return;
  uint64_t t=shadow_visual_clock(flip);
  int ok=shadow_atlas_write_all(source,live);
  shadow_visual_time(2,t,flip);
  if(!ok){shadow_atlas_stop();return;}
  shadow_atlas_resident=live;
  shadow_atlas_rgb=shadow_hd_rgb8;
  ++shadow_atlas_uploads;
  shadow_atlas_grouped+=dirty;
}
static int shadow_atlas_single(SAVisualSlot *s,IDirectDrawSurface7 *source,LONG flip){
  /* A fan can have several queue records. Materialize its individual
   * texture at most once per presentation, including late arrivals. */
  if(s->individual_ready)return 1;
  uint64_t t=shadow_visual_clock(flip);
  int ok=shadow_visual_upload(s,source,s->staged);
  shadow_visual_time(2,t,flip);
  if(ok)s->individual_ready=1;
  return ok;
}
