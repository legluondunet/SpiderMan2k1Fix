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
  shadow_atlas_written=shadow_atlas_resident=0;
  if(shadow_atlas_surface)IDirectDrawSurface7_Release(shadow_atlas_surface);
  shadow_atlas_surface=NULL;
}
static void shadow_atlas_stop(void){
  shadow_atlas_written=shadow_atlas_resident=0;
  if(!shadow_atlas_failed)
    log_line("SHADOW-ATLAS: driver refused shared texture, using individual surfaces");
  shadow_atlas_failed=1;
}
static int shadow_atlas_write_all(IDirectDrawSurface7 *source,unsigned live,LONG flip){
  static const uint8_t empty[SA_MASK_SIZE*SA_MASK_SIZE]={0};
  DDSURFACEDESC2 desc;
  if(!shadow_atlas_surface && !shadow_visual_create_texture(source,SA_ATLAS_W,SA_ATLAS_H,&shadow_atlas_surface))return 0;
  const SAUploadRect full={0,0,SA_ATLAS_W,SA_ATLAS_H};
  SAUploadRect r=full;
  const uint8_t *tiles[SA_ATLAS_TILES];
  for(unsigned i=0;i<SA_VISUAL_CAP;++i)
    tiles[i]=(live&(1u<<i))?shadow_visual_slots[i].staged:empty;
  if(shadow_atlas_s3 && !shadow_atlas_retry && shadow_atlas_rgb==shadow_hd_rgb8)
    r=sa_atlas_region(shadow_atlas_written,shadow_atlas_resident,live);
  for(;;){
    RECT rect={(LONG)r.x0,(LONG)r.y0,(LONG)r.x1,(LONG)r.y1};
    RECT *region=sa_upload_area(r)<sa_upload_area(full)?&rect:NULL;
    unsigned width=r.x1-r.x0,height=r.y1-r.y0;
    memset(&desc,0,sizeof(desc));desc.dwSize=sizeof(desc);
    uint64_t begin=shadow_visual_clock(flip);
    if(!FAILED(IDirectDrawSurface7_Lock(shadow_atlas_surface,region,&desc,DDLOCK_WAIT|DDLOCK_WRITEONLY,NULL))){
      uint64_t locked=begin?shadow_visual_clock(flip):0;
      int ok=shadow_visual_lock_valid(&desc,width) &&
        ((desc.dwWidth==SA_ATLAS_W && desc.dwHeight==SA_ATLAS_H) ||
         (desc.dwWidth==width && desc.dwHeight==height));
      if(ok){
        if(shadow_atlas_s3)
          sa_atlas_write_region(desc.lpSurface,(size_t)desc.lPitch,tiles,shadow_hd_rgb8,r);
        else for(unsigned i=0;i<SA_VISUAL_CAP;++i)
          sa_atlas_write(desc.lpSurface,(size_t)desc.lPitch,tiles[i],shadow_hd_rgb8,i);
      }
      uint64_t filled=begin?shadow_visual_clock(flip):0;
      /* Never attempt a second lock if the first might still be held. */
      if(FAILED(IDirectDrawSurface7_Unlock(shadow_atlas_surface,region)))return 0;
      if(ok){
        uint64_t end=begin?shadow_visual_clock(flip):0;
        if(begin && begin<=locked && locked<=filled && filled<=end){
          shadow_atlas_ticks[0]+=locked-begin;
          shadow_atlas_ticks[1]+=filled-locked;
          shadow_atlas_ticks[2]+=end-filled;
          ++shadow_atlas_samples;
        }
        shadow_atlas_texels+=sa_upload_area(r);
        if(region)++shadow_atlas_partial;
        shadow_atlas_written=live;
        return 1;
      }
    }
    if(!region)return 0;
    ++shadow_atlas_retry;
    log_line("SHADOW-ATLAS: partial lock refused, retrying with full atlas");
    r=full;
  }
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
  /* Count only safe masks that actually need a write on either path.
   * S6 trades a second texture lock for a larger contiguous upload.
   * The same count is collected for the individual comparison path. */
  if(dirty==2u){
    ++shadow_s6_pair_opportunities;
    shadow_s6_pair_flip=flip;
    if(!shadow_s6_pairs)return;
  }else if(dirty<2u)return;
  uint64_t t=shadow_visual_clock(flip);
  int ok=shadow_atlas_write_all(source,live,flip);
  shadow_visual_time(2,t,flip);
  if(!ok){shadow_atlas_stop();return;}
  shadow_atlas_resident=live;
  shadow_atlas_rgb=shadow_hd_rgb8;
  ++shadow_atlas_uploads;
  if(dirty==2u)++shadow_s6_pair_uploads;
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
