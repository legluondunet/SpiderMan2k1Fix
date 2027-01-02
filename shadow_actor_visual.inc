/* Phase D: optional visual trial. Native renderer consumes a private quad
 * copy; each texture belongs to one exact quad and render epoch. No game
 * object, collision plane, model resource, or original texture is modified. */
#if defined(__i386__)
#include "shadow_actor_atlas.h"
enum { SA_VISUAL_CAP=8, SA_VISUAL_PICKUP_CAP=3, SA_VISUAL_FRAME_WORK=1600000 };
typedef struct {
  IDirectDrawSurface7 *texture;
  uintptr_t quad;
  LONG flip;
  unsigned draws,cache_valid,alpha_valid;
  uintptr_t cached_owner,cached_quad;
  unsigned nv,nt,cached_pickup,cached_clip;
  uint32_t alpha_rgb;
  int32_t corners[4][3];
  SAReceiverFit fit;
  SA3 vertices[SA_VERT_CAP];
  SATri triangles[SA_TRI_CAP];
  uint8_t alpha[SA_MASK_SIZE*SA_MASK_SIZE]; /* last individual upload */
  uint8_t staged[SA_MASK_SIZE*SA_MASK_SIZE]; /* final CPU mask for atlas mode */
  unsigned staged_valid,staged_safe,individual_ready;
} SAVisualSlot;
static SAVisualSlot shadow_visual_slots[SA_VISUAL_CAP];
static IDirectDrawSurface7 *shadow_visual_source;
static LONG shadow_visual_flip=-1;
static unsigned shadow_visual_used,shadow_visual_pickups,shadow_visual_work,shadow_visual_disabled;
static unsigned shadow_visual_frames,shadow_visual_prepared,shadow_visual_draws;
static unsigned shadow_visual_refused,shadow_visual_failed,shadow_visual_unused,shadow_visual_budget,shadow_visual_pickup_budget;
enum { SA_LIMIT_SLOTS, SA_LIMIT_BEFORE, SA_LIMIT_POOL, SA_LIMIT_AFTER, SA_LIMIT_COUNT };
static unsigned shadow_visual_limits[SA_LIMIT_COUNT],shadow_visual_limited_casters[3];
static unsigned shadow_visual_mask_budget;
static void shadow_visual_limit(unsigned index,unsigned reason){
  uint32_t cls=shadow_mesh_actors[index].vtable;
  ++shadow_visual_budget;
  ++shadow_visual_limits[reason];
  ++shadow_visual_limited_casters[cls==0x53c464u?0:cls==0x53bc5cu?2:1];
}
static unsigned shadow_visual_cache_hits,shadow_visual_upload_hits,shadow_visual_uploads;
static unsigned shadow_visual_partial_uploads,shadow_visual_full_uploads,shadow_visual_partial_refused;
static unsigned shadow_visual_force_full;
_Static_assert((int)SA_VISUAL_CAP==(int)SA_ATLAS_TILES,"one tile per visual slot");
static unsigned shadow_atlas_s3,shadow_atlas_written,shadow_atlas_partial,shadow_atlas_retry;
static uint64_t shadow_atlas_texels,shadow_atlas_ticks[3];
static unsigned shadow_atlas_samples;
static unsigned shadow_s6_pairs,shadow_s6_pair_opportunities,shadow_s6_pair_uploads;
static LONG shadow_s6_pair_flip=-1,shadow_s6_sample_flip=-1;
static uint64_t shadow_s6_pair_ticks;
static unsigned shadow_s6_pair_samples,shadow_s6_pair_calls;
static unsigned shadow_s7_project,shadow_s7_projections;
static unsigned shadow_s8_reuse,shadow_s8_preserved,shadow_s8_vertical,shadow_s8_raster;
static unsigned shadow_atlas_skips;
static unsigned shadow_atlas_mode,shadow_atlas_failed,shadow_atlas_resident;
static unsigned shadow_atlas_uploads,shadow_atlas_grouped,shadow_atlas_draws,shadow_atlas_singles,shadow_atlas_bad_uv;
static LONG shadow_atlas_flip=-1;
static uint32_t shadow_atlas_rgb;
static IDirectDrawSurface7 *shadow_atlas_surface;
static void shadow_atlas_drop(void);
/* Read once at installation; cache identity remains valid throughout
 * the runtime. Density never changes geometry or upload scheduling. */
static int shadow_visual_actor_peak=SA_ACTOR_ALPHA,shadow_visual_pickup_peak=SA_PICKUP_ALPHA;
/* Targeted player-wall comparison only. Native fallback is opt-in;
 * counts and max upward extent do not assert actual receiver bounds. */
static unsigned shadow_visual_wall_native,shadow_visual_wall_seen,shadow_visual_wall_fallback,shadow_visual_wall_expanded;
static uint64_t shadow_visual_wall_top_max;
static unsigned shadow_visual_wall_clip,shadow_visual_wall_clipped_masks;
static uint64_t shadow_visual_wall_clipped_texels;
static unsigned shadow_surface_filter,shadow_surface_counts[SA_SURFACE_COUNT];
static unsigned shadow_surface_player_hidden,shadow_surface_events;
static unsigned shadow_surface_last=SA_SURFACE_COUNT;
static uintptr_t shadow_surface_last_quad;
static void shadow_surface_report(LONG flip,uintptr_t quad,unsigned player,SASurface s){
  if(!debug_log_enabled)return;
  ++shadow_surface_counts[s.kind];
  if(!player)return;
  if(!sa_surface_visible(s.kind))++shadow_surface_player_hidden;
  if(shadow_surface_last==s.kind && shadow_surface_last_quad==quad)return;
  shadow_surface_last=s.kind;shadow_surface_last_quad=quad;
  if(shadow_surface_events<256u){
    static const char *names[SA_SURFACE_COUNT]={"invalid","floor","wall","ceiling","detached"};
    char msg[180];++shadow_surface_events;
    snprintf(msg,sizeof(msg),"SHADOW-S5-PLAYER: flip=%ld surface=%s normal-y=%.4f distance=%.2f hidden=%u",
      (long)flip,names[s.kind],(double)s.normal_y,(double)s.distance,(unsigned)!sa_surface_visible(s.kind));
    log_line(msg);
  }
}

static uint64_t shadow_visual_uploaded_texels;
static unsigned shadow_visual_pickup_oblique,shadow_visual_pickup_ortho,shadow_visual_pickup_fallback;
static unsigned shadow_visual_feather_crop,shadow_visual_feather_full;
static unsigned shadow_visual_reason[5]; /* no owner, incomplete, packed/decoder, fit, alias */
static uint64_t shadow_visual_stage_ticks[3]; /* project, feather, upload; sampled */
static unsigned shadow_visual_stage_n[3];
static LARGE_INTEGER shadow_visual_qpc_frequency;
static uint64_t shadow_visual_clock(LONG flip){
  LARGE_INTEGER q;
  if(!debug_log_enabled || flip%120!=119)return 0;
  if(!shadow_visual_qpc_frequency.QuadPart && !QueryPerformanceFrequency(&shadow_visual_qpc_frequency))return 0;
  return QueryPerformanceCounter(&q)?(uint64_t)q.QuadPart:0;
}
static void shadow_visual_time(unsigned stage,uint64_t start,LONG flip){
  if(start){uint64_t end=shadow_visual_clock(flip);if(end>=start){
    shadow_visual_stage_ticks[stage]+=end-start;++shadow_visual_stage_n[stage];
    /* Reuse the S2 timestamps. Count all transfers in the same sampled
     * pair frame, including late arrivals and individual fallbacks. */
    if(stage==2u && shadow_s6_pair_flip==flip){
      shadow_s6_pair_ticks+=end-start;++shadow_s6_pair_calls;
      if(shadow_s6_sample_flip!=flip){
        shadow_s6_sample_flip=flip;++shadow_s6_pair_samples;
      }
    }
  }}
}
static unsigned shadow_visual_us(unsigned stage){
  return shadow_visual_stage_n[stage]&&shadow_visual_qpc_frequency.QuadPart?
    (unsigned)(1000000.0*(double)shadow_visual_stage_ticks[stage]/
      (double)shadow_visual_qpc_frequency.QuadPart/shadow_visual_stage_n[stage]):0;
}
/* Keep the S1 sampling cadence and expose totals before the integer
 * per-call average is rounded. Only sampled work contributes here. */
static unsigned long long shadow_visual_total_us(uint64_t ticks,LARGE_INTEGER hz){
  return hz.QuadPart>0?(unsigned long long)(1000000.0*(double)ticks/(double)hz.QuadPart):0;
}
static void shadow_visual_finish_frame(LONG next_flip){
  if(shadow_projection_mode!=2u)return;
  if(!SpiderFOV_GameplayReady()){
    shadow_visual_reset_pool(NULL);return;
  }
  if(!debug_log_enabled || shadow_visual_flip!=next_flip-1)return;
  for(unsigned i=0;i<SA_VISUAL_CAP;++i)if(shadow_visual_slots[i].flip==next_flip-1 && shadow_visual_slots[i].quad && !shadow_visual_slots[i].draws)++shadow_visual_unused;
  ++shadow_visual_frames;
  if(shadow_visual_frames<=8u || shadow_visual_frames%120u==0u){
    char line[520];
    snprintf(line,sizeof(line),"SHADOW-VISUAL: flip=%ld actors=%u pickups=%u pickup-budget=%u raster-work=%u frames=%u prepared=%u draws=%u no-draw=%u refused=%u budget=%u failure=%u disabled=%u",
      (long)(next_flip-1),shadow_visual_used,shadow_visual_pickups,shadow_visual_pickup_budget,shadow_visual_work,shadow_visual_frames,
      shadow_visual_prepared,shadow_visual_draws,shadow_visual_unused,shadow_visual_refused,
      shadow_visual_budget,shadow_visual_failed,shadow_visual_disabled);log_line(line);
    snprintf(line,sizeof(line),"SHADOW-VISUAL-PERF: flip=%ld cache-project=%u cache-upload=%u uploads=%u reject(no-owner/incomplete/decode/fit/alias)=%u/%u/%u/%u/%u sampled-us(capture-call/project/feather/upload)=%u/%u/%u/%u n=%u/%u/%u/%u feather(crop/full)=%u/%u",
      (long)(next_flip-1),shadow_visual_cache_hits,shadow_visual_upload_hits,shadow_visual_uploads,
      shadow_visual_reason[0],shadow_visual_reason[1],shadow_visual_reason[2],shadow_visual_reason[3],shadow_visual_reason[4],
      shadow_mesh_capture_us(),shadow_visual_us(0),shadow_visual_us(1),shadow_visual_us(2),shadow_mesh_capture_samples,shadow_visual_stage_n[0],shadow_visual_stage_n[1],shadow_visual_stage_n[2],shadow_visual_feather_crop,shadow_visual_feather_full);log_line(line);
    snprintf(line,sizeof(line),"SHADOW-S2: flip=%ld joined-reads=%u sampled-total-us(capture/project/feather/upload)=%llu/%llu/%llu/%llu",
      (long)(next_flip-1),shadow_projection_joined_reads,
      shadow_visual_total_us(shadow_mesh_capture_ticks,shadow_mesh_capture_frequency),
      shadow_visual_total_us(shadow_visual_stage_ticks[0],shadow_visual_qpc_frequency),
      shadow_visual_total_us(shadow_visual_stage_ticks[1],shadow_visual_qpc_frequency),
      shadow_visual_total_us(shadow_visual_stage_ticks[2],shadow_visual_qpc_frequency));log_line(line);
    snprintf(line,sizeof(line),"SHADOW-TEXTURE-UPLOAD: flip=%ld mode=%s partial=%u full=%u refused=%u texels=%llu",
      (long)(next_flip-1),shadow_visual_force_full?"full":"dirty",shadow_visual_partial_uploads,
      shadow_visual_full_uploads,shadow_visual_partial_refused,(unsigned long long)shadow_visual_uploaded_texels);log_line(line);
    if(shadow_atlas_mode){
      snprintf(line,sizeof(line),"SHADOW-ATLAS: flip=%ld uploads=%u grouped=%u atlas-draws=%u individual-draws=%u uv-refused=%u disabled=%u",
        (long)(next_flip-1),shadow_atlas_uploads,shadow_atlas_grouped,shadow_atlas_draws,
        shadow_atlas_singles,shadow_atlas_bad_uv,shadow_atlas_failed);
      log_line(line);
      snprintf(line,sizeof(line),"SHADOW-S3: flip=%ld mode=%s partial=%u full=%u retry=%u texels=%llu unrelated=%u sampled-total-us(lock/fill/unlock)=%llu/%llu/%llu n=%u",
        (long)(next_flip-1),shadow_atlas_s3?"region":"s2",shadow_atlas_partial,
        shadow_atlas_uploads-shadow_atlas_partial,shadow_atlas_retry,
        (unsigned long long)shadow_atlas_texels,shadow_atlas_skips,
        shadow_visual_total_us(shadow_atlas_ticks[0],shadow_visual_qpc_frequency),
        shadow_visual_total_us(shadow_atlas_ticks[1],shadow_visual_qpc_frequency),
        shadow_visual_total_us(shadow_atlas_ticks[2],shadow_visual_qpc_frequency),shadow_atlas_samples);
      log_line(line);
    }
    snprintf(line,sizeof(line),"SHADOW-S4: flip=%ld active=%u topology(hit/miss/bypass)=%u/%u/%u reused-faces=%llu changed=%u evictions=%u budget(slots/work-before/no-slot/work-after)=%u/%u/%u/%u budget(player/npc/pickup)=%u/%u/%u mask-budget=%u",
      (long)(next_flip-1),shadow_s4,shadow_topology_hits,shadow_topology_misses,shadow_topology_bypass,
      (unsigned long long)shadow_topology_faces,shadow_topology_changes,shadow_topology_evictions,
      shadow_visual_limits[SA_LIMIT_SLOTS],shadow_visual_limits[SA_LIMIT_BEFORE],
      shadow_visual_limits[SA_LIMIT_POOL],shadow_visual_limits[SA_LIMIT_AFTER],
      shadow_visual_limited_casters[0],shadow_visual_limited_casters[1],shadow_visual_limited_casters[2],
      shadow_visual_mask_budget);log_line(line);
    if(shadow_surface_filter){
      snprintf(line,sizeof(line),"SHADOW-S5: flip=%ld allowed(floor/wall)=%u/%u hidden(ceiling/detached/invalid)=%u/%u/%u player-hidden=%u",
        (long)(next_flip-1),shadow_surface_counts[SA_SURFACE_FLOOR],shadow_surface_counts[SA_SURFACE_WALL],
        shadow_surface_counts[SA_SURFACE_CEILING],shadow_surface_counts[SA_SURFACE_DETACHED],
        shadow_surface_counts[SA_SURFACE_INVALID],shadow_surface_player_hidden);
      log_line(line);
    }
    if(shadow_s4){
      snprintf(line,sizeof(line),"SHADOW-S6: flip=%ld headers(split/direct/checked)=%u/%u/%u pairs(eligible/grouped)=%u/%u sampled-pair-us=%llu calls=%u frames=%u",
        (long)(next_flip-1),shadow_s6_header_reads[0],shadow_s6_header_reads[1],shadow_s6_header_reads[2],
        shadow_s6_pair_opportunities,shadow_s6_pair_uploads,
        shadow_visual_total_us(shadow_s6_pair_ticks,shadow_visual_qpc_frequency),
        shadow_s6_pair_calls,shadow_s6_pair_samples);
      log_line(line);
      snprintf(line,sizeof(line),"SHADOW-S7: flip=%ld pause-frames=%u parts(reused/decoded)=%u/%u refreshes=%u sampled-pause-us=%llu calls=%u projections=%u",
        (long)(next_flip-1),shadow_pause_frames,shadow_pause_hits,shadow_pause_decodes,
        shadow_pause_refreshes,shadow_visual_total_us(shadow_pause_sample_ticks,shadow_mesh_capture_frequency),
        shadow_pause_sample_calls,shadow_s7_projections);
      log_line(line);
      snprintf(line,sizeof(line),"SHADOW-S8: flip=%ld mesh(local/checked)=%u/%u preserved=%u vertical=%u",
        (long)(next_flip-1),shadow_s8_local,shadow_s8_checked,shadow_s8_preserved,shadow_s8_vertical);
      log_line(line);
    }
    snprintf(line,sizeof(line),"SHADOW-WALL-RECEIVER: flip=%ld mode=%s steep-player=%u native=%u expanded=%u max-quad-upward-extra-fixed=%llu; extent of receiver copies only, not wall polygon bounds",
      (long)(next_flip-1),shadow_visual_wall_native?"native":shadow_visual_wall_clip?"top-guard":"expanded",shadow_visual_wall_seen,
      shadow_visual_wall_fallback,shadow_visual_wall_expanded,(unsigned long long)shadow_visual_wall_top_max);log_line(line);
    if(shadow_visual_wall_clip && !shadow_visual_wall_native){
      snprintf(line,sizeof(line),"SHADOW-WALL-CLIP: proxy=native-quad-top masks-changed=%u texels-removed=%llu (new masks only; not polygon geometry)",
        shadow_visual_wall_clipped_masks,(unsigned long long)shadow_visual_wall_clipped_texels);log_line(line);
    }
    snprintf(line,sizeof(line),"SHADOW-PICKUP-STYLE: flip=%ld oblique25=%u orthogonal=%u native-fallback=%u",
      (long)(next_flip-1),shadow_visual_pickup_oblique,shadow_visual_pickup_ortho,shadow_visual_pickup_fallback);log_line(line);
  }
}
static void shadow_visual_reset_pool(IDirectDrawSurface7 *source){
  if(source==shadow_visual_source)return;
  shadow_atlas_drop();shadow_atlas_flip=-1;
  for(unsigned i=0;i<SA_VISUAL_CAP;++i){
    if(shadow_visual_slots[i].texture)IDirectDrawSurface7_Release(shadow_visual_slots[i].texture);
    memset(&shadow_visual_slots[i],0,sizeof(shadow_visual_slots[i]));
  }
  if(shadow_visual_source)IDirectDrawSurface7_Release(shadow_visual_source);
  shadow_visual_source=source;
  if(source)IDirectDrawSurface7_AddRef(source);
}
static int shadow_visual_create_texture(IDirectDrawSurface7 *source,DWORD width,DWORD height,
    IDirectDrawSurface7 **out){
    IDirectDraw7 *dd=NULL;
    IUnknown *owner=NULL;
    DDSURFACEDESC2 desc;
    HRESULT hr;
    *out=NULL;
    if(FAILED(IDirectDrawSurface7_GetDDInterface(source,(void**)&owner)) || !owner){
      if(owner)owner->lpVtbl->Release(owner);
      return 0;
    }
    hr=owner->lpVtbl->QueryInterface(owner,&IID_IDirectDraw7,(void**)&dd);
    owner->lpVtbl->Release(owner);
    if(FAILED(hr)||!dd){if(dd)IDirectDraw7_Release(dd);return 0;}
    memset(&desc,0,sizeof(desc));desc.dwSize=sizeof(desc);
    desc.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT|DDSD_PIXELFORMAT;
    desc.dwWidth=width;desc.dwHeight=height;desc.ddsCaps.dwCaps=DDSCAPS_TEXTURE;
    desc.ddpfPixelFormat.dwSize=sizeof(desc.ddpfPixelFormat);
    desc.ddpfPixelFormat.dwFlags=DDPF_RGB|DDPF_ALPHAPIXELS;
    desc.ddpfPixelFormat.dwRGBBitCount=32;
    desc.ddpfPixelFormat.dwRBitMask=0x00ff0000u;
    desc.ddpfPixelFormat.dwGBitMask=0x0000ff00u;
    desc.ddpfPixelFormat.dwBBitMask=0x000000ffu;
    desc.ddpfPixelFormat.dwRGBAlphaBitMask=0xff000000u;
    hr=IDirectDraw7_CreateSurface(dd,&desc,out,NULL);
    IDirectDraw7_Release(dd);
    if(FAILED(hr)||!*out){
      if(*out)IDirectDrawSurface7_Release((*out));
      *out=NULL;return 0;
    }
    return 1;
}
static int shadow_visual_lock_valid(const DDSURFACEDESC2 *desc,unsigned width){
  return desc->lpSurface && desc->lPitch>=(LONG)(width*4u) && desc->lPitch<=65536 &&
        desc->ddpfPixelFormat.dwRGBBitCount==32u && desc->ddpfPixelFormat.dwRGBAlphaBitMask==0xff000000u &&
        desc->ddpfPixelFormat.dwRBitMask==0x00ff0000u && desc->ddpfPixelFormat.dwGBitMask==0x0000ff00u &&
        desc->ddpfPixelFormat.dwBBitMask==0xffu;
}
static int shadow_visual_upload(SAVisualSlot *slot,IDirectDrawSurface7 *source,const uint8_t *alpha){
  DDSURFACEDESC2 desc;
  HRESULT hr;int ok;
  SAUploadRect dirty;
  unsigned plan;
  if(slot->texture && IDirectDrawSurface7_IsLost(slot->texture)!=DD_OK){
    IDirectDrawSurface7_Release(slot->texture);slot->texture=NULL;slot->alpha_valid=0;
  }
  plan=sa_upload_plan(slot->alpha,alpha,slot->texture && slot->alpha_valid,
    slot->alpha_rgb==shadow_hd_rgb8,!shadow_visual_force_full && !shadow_visual_partial_refused,&dirty);
  if(plan==SA_UPLOAD_NONE){
    ++shadow_visual_upload_hits;return 1;
  }
  if(!slot->texture && !shadow_visual_create_texture(source,SA_MASK_SIZE,SA_MASK_SIZE,&slot->texture))return 0;
  /* Partial locks are optional. A driver's refusal (or invalid lock
   * descriptor) only disables this optimization; retry the full mask.
   * Never reuse cached texels after a failed upload or on a new surface. */
  slot->alpha_valid=0;
  for(;;){
    RECT rect={(LONG)dirty.x0,(LONG)dirty.y0,(LONG)dirty.x1,(LONG)dirty.y1};
    RECT *region=plan==SA_UPLOAD_PARTIAL?&rect:NULL;
    memset(&desc,0,sizeof(desc));desc.dwSize=sizeof(desc);
    hr=IDirectDrawSurface7_Lock(slot->texture,region,&desc,DDLOCK_WAIT|DDLOCK_WRITEONLY,NULL);
    if(SUCCEEDED(hr)){
      ok=shadow_visual_lock_valid(&desc,dirty.x1-dirty.x0);
      if(ok)sa_upload_write(desc.lpSurface,(size_t)desc.lPitch,alpha,shadow_hd_rgb8,dirty);
      /* Unlock the exact same rectangle. An unlock failure invalidates
       * this texture; do not retry an uncertain outstanding lock. */
      if(FAILED(IDirectDrawSurface7_Unlock(slot->texture,region)))return 0;
      if(ok){
        slot->alpha_valid=1;slot->alpha_rgb=shadow_hd_rgb8;
        memcpy(slot->alpha,alpha,sizeof(slot->alpha));++shadow_visual_uploads;
        shadow_visual_uploaded_texels+=sa_upload_area(dirty);
        if(plan==SA_UPLOAD_PARTIAL)++shadow_visual_partial_uploads;else ++shadow_visual_full_uploads;
        return 1;
      }
    }
    if(plan!=SA_UPLOAD_PARTIAL)return 0;
    ++shadow_visual_partial_refused;
    log_line("SHADOW-TEXTURE-UPLOAD: partial lock refused; retrying full texture updates");
    plan=SA_UPLOAD_FULL;dirty=(SAUploadRect){0,0,SA_MASK_SIZE,SA_MASK_SIZE};
  }
}
#include "shadow_actor_batch.inc"
/* Resolve from the live captured actor, not a texture/size heuristic. The
 * exact owner fields were authenticated by the inventory and queue tests.
 * Reject aliases, incomplete parts and alternate materials. */
static unsigned shadow_visual_owner(uintptr_t quad,LONG flip,int32_t position[3],uint32_t *cls){
  unsigned match=SHADOW_MESH_ACTORS,player_seen=0;
  unsigned count=shadow_mesh_flip==flip?shadow_mesh_count:0;
  for(unsigned i=0;i<count;++i){
    const ShadowMeshActor *a=&shadow_mesh_actors[i];
    player_seen|=a->vtable==0x53c464u;
    if(a->receivers[0]!=quad && a->receivers[1]!=quad)continue;
    if(match!=SHADOW_MESH_ACTORS){++shadow_visual_reason[4];return SHADOW_MESH_ACTORS;}
    match=i;
  }
  if(match==SHADOW_MESH_ACTORS){
    if(shadow_surface_filter && !player_seen &&
       spider_shadow_player_origin(shadow_mesh_read,(uint32_t)quad,position))*cls=0x53c464u;
    ++shadow_visual_reason[0];return match;
  }
  const ShadowMeshActor *a=&shadow_mesh_actors[match];
  unsigned char body[0xd0];
  uint32_t live[2]={0};
  /* Revalidate only the matching owner, rather than rereading every actor
   * for every quad. Preserve same-epoch ownership and resource identity. */
  if(!shadow_trace_read(a->owner,body,sizeof(body)) || body[0x1f]!=a->resource ||
     spider_shadow_u32(body)!=a->vtable){++shadow_visual_reason[1];return SHADOW_MESH_ACTORS;}
  if(!spider_shadow_resolve_receivers(shadow_mesh_read,a->owner,body,shadow_blackcat_native_verified,live)){
    ++shadow_visual_reason[1];return SHADOW_MESH_ACTORS;
  }
  if(live[0]!=quad && live[1]!=quad){++shadow_visual_reason[1];return SHADOW_MESH_ACTORS;}
  /* Ownership is verified even when a missing part later forces the
   * native texture fallback. The filter also applies to that fallback. */
  memcpy(position,body+8,3u*sizeof(*position));*cls=a->vtable;
  unsigned n=a->expected;
  if(!n || n>64u || a->excluded || a->refused || a->duplicate ||
     a->valid_stream!=n || a->finite_matrix!=n ||
     (a->direct && (body[4]&2u))){
    ++shadow_visual_reason[1];return SHADOW_MESH_ACTORS;
  }
  if(shadow_projection_mesh[match].failed || shadow_projection_mesh[match].parts!=n){
    ++shadow_visual_reason[2];return SHADOW_MESH_ACTORS;
  }
  return match;
}
#include "shadow_actor_reuse.inc"
static void shadow_visual_remember(SAVisualSlot *s,uintptr_t quad,uintptr_t owner,
    const SAGeometry *g,const int32_t corners[4][3],const SAReceiverFit *fit,unsigned pickup){
  s->cached_pickup=pickup;s->cache_valid=1;s->cached_quad=quad;s->cached_owner=owner;s->nv=g->nv;s->nt=g->nt;s->fit=*fit;
  memcpy(s->corners,corners,sizeof(s->corners));
  memcpy(s->vertices,g->vertices,g->nv*sizeof(g->vertices[0]));
  memcpy(s->triangles,g->triangles,g->nt*sizeof(g->triangles[0]));
}
static uintptr_t __cdecl shadow_visual_prepare(uintptr_t original)
    __asm__("shadow_visual_prepare") __attribute__((used,noinline));
static uintptr_t __cdecl shadow_visual_prepare(uintptr_t original){
  static const unsigned offsets[]={0x10,0x3c,0x48,0x54};
  LONG flip=InterlockedCompareExchange(&flip_count,0,0);
  uint32_t quad[0x84u/4u];
  int32_t corners[4][3];
  unsigned index;
  DWORD named;
  SAProjection p;
  SAReceiverFit fit;
  SAVisualSlot *slot;
  IDirectDrawSurface7 *source;
  /* The native loop only reads ESI fields and follows its +8 link. Each
   * iteration begins here, before any of the four corner transforms. */
  shadow_visual_original_quad=0;shadow_visual_quad_flip=-1;
  if(shadow_projection_mode!=2u || shadow_visual_disabled || !shadow_hd_enabled ||
     GetCurrentThreadId()!=shadow_mesh_thread || (shadow_mesh_flip!=flip && !shadow_surface_filter) ||
     !SpiderFOV_GameplayReady() || *(const volatile DWORD *)(uintptr_t)0x006151F8u ||
     *(const volatile DWORD *)(uintptr_t)0x00682950u ||
     !spider_shadow_addr((uint32_t)original,sizeof(quad)) ||
     !shadow_trace_read(original,quad,sizeof(quad)) || quad[0]!=0x53b35cu)return original;
  if(shadow_visual_flip!=flip){
    shadow_visual_flip=flip;shadow_visual_used=shadow_visual_pickups=shadow_visual_work=0;
  }
  /* Refresh the named registry once per presentation, but only
   * revalidate the live table for an exact matching caster. */
  if(shadow_hd_registry_flip!=flip)shadow_hd_registry_surface(flip);
  if(!shadow_hd_registry.descriptor || quad[0x60u/4u]!=shadow_hd_registry.descriptor)return original;
  int32_t position[3]={0};
  uint32_t cls=0;
  index=shadow_visual_owner(original,flip,position,&cls);
  if(index==SHADOW_MESH_ACTORS){
    ++shadow_visual_refused;
    if(!shadow_surface_filter || !cls)return original;
  }
  named=shadow_hd_registry_surface(flip);
  if(!named || quad[0x60u/4u]!=shadow_hd_registry.descriptor)return original;
  unsigned pickup=cls==0x53bc5cu,player=cls==0x53c464u;
  for(unsigned i=0;i<4u;++i)memcpy(corners[i],(const BYTE*)quad+offsets[i],12);
  unsigned steep=0;
  if(shadow_surface_filter){
    SASurface surface=sa_receiver_surface(corners,position,player);
    shadow_surface_report(flip,original,player,surface);
    /* A null result advances the native list without emitting this
     * verified shadow. No slot, texture, prior mask or HD oval is used. */
    if(!sa_surface_visible(surface.kind))return 0;
    steep=player && surface.kind==SA_SURFACE_WALL;
  }else if(player && (debug_log_enabled || shadow_visual_wall_native || shadow_visual_wall_clip))
    steep=sa_receiver_steep(corners);
  if(index==SHADOW_MESH_ACTORS)return original;
  /* At most three pickups. Characters still compete in submission order. */
  if(pickup && shadow_visual_pickups>=SA_VISUAL_PICKUP_CAP){++shadow_visual_pickup_budget;return original;}
  if(shadow_visual_used>=SA_VISUAL_CAP){shadow_visual_limit(index,SA_LIMIT_SLOTS);return original;}
  if(shadow_visual_work>=SA_VISUAL_FRAME_WORK){shadow_visual_limit(index,SA_LIMIT_BEFORE);return original;}
  if(steep){
    ++shadow_visual_wall_seen;
    if(shadow_visual_wall_native){
      ++shadow_visual_wall_fallback;
      return original; /* retain native receiver/material; other casters unchanged */
    }
  }
  source=(IDirectDrawSurface7*)(uintptr_t)named;
  if(shadow_visual_used && source!=shadow_visual_source)return original;
  if(!shadow_visual_used && !shadow_hd_make(source)){
    ++shadow_visual_failed;return original;
  }
  shadow_visual_reset_pool(source);
  slot=shadow_visual_slot(original,flip);
  if(!slot){shadow_visual_limit(index,SA_LIMIT_POOL);return original;}
  const SAGeometry *geometry=&shadow_projection_mesh[index];
  uintptr_t owner=shadow_mesh_actors[index].owner;
  unsigned clip=steep && shadow_visual_wall_clip;
  if(shadow_visual_same(slot,original,owner,geometry,corners,pickup,clip)){
    fit=slot->fit;++shadow_visual_cache_hits;
  }else{
    uint64_t t=shadow_visual_clock(flip);
    int ok;
    if(shadow_s7_project){
      ++shadow_s7_projections;
      if(shadow_s8_raster)
        ok=sa_project_s8(geometry,corners,shadow_projection_mask,&p,&fit,pickup);
      else ok=pickup?sa_project_pickup_s7(geometry,corners,shadow_projection_mask,&p,&fit):
          sa_project_expanded_s7(geometry,corners,shadow_projection_mask,&p,&fit);
    }else if(shadow_s4)
      ok=pickup?sa_project_pickup_fast(geometry,corners,shadow_projection_mask,&p,&fit):
        sa_project_expanded_fast(geometry,corners,shadow_projection_mask,&p,&fit);
    else
      ok=pickup?sa_project_pickup(geometry,corners,shadow_projection_mask,&p,&fit):
        sa_project_expanded(geometry,corners,shadow_projection_mask,&p,&fit);
    shadow_visual_time(0,t,flip);
    shadow_visual_work+=p.work;
    if(!ok){
      shadow_visual_mask_budget+=p.budget;shadow_visual_pickup_fallback+=pickup;
      ++shadow_visual_reason[3];++shadow_visual_refused;return original;
    }
    if(shadow_visual_work>SA_VISUAL_FRAME_WORK){shadow_visual_limit(index,SA_LIMIT_AFTER);return original;}
    t=shadow_visual_clock(flip);
    unsigned cropped=pickup?
      sa_feather_cropped(shadow_projection_mask,shadow_projection_alpha,5,shadow_visual_pickup_peak):
      sa_feather_cropped(shadow_projection_mask,shadow_projection_alpha,4,shadow_visual_actor_peak);
    if(clip){
      unsigned removed=sa_clip_wall_top(shadow_projection_alpha,&fit,sa_receiver_top(corners));
      shadow_visual_wall_clipped_masks+=(removed!=0);
      shadow_visual_wall_clipped_texels+=removed;
    }
    shadow_visual_feather_crop+=cropped;shadow_visual_feather_full+=!cropped;
    shadow_visual_time(1,t,flip);
    if(shadow_atlas_mode){
      shadow_atlas_stage(slot,shadow_projection_alpha);
    }else{
      t=shadow_visual_clock(flip);
      ok=shadow_visual_upload(slot,source,shadow_projection_alpha);
      shadow_visual_time(2,t,flip);
    }
    if(!ok){
      slot->cache_valid=0;++shadow_visual_failed;shadow_visual_disabled=1;
      log_line("SHADOW-VISUAL: mask upload failed; no further expanded quads");return original;
    }
    if(pickup){if(p.oblique)++shadow_visual_pickup_oblique;else ++shadow_visual_pickup_ortho;}
    shadow_visual_remember(slot,original,owner,geometry,corners,&fit,pickup);
    slot->cached_clip=clip;
  }
  if(steep){
    int64_t extra=(int64_t)sa_receiver_top(corners)-sa_receiver_top(fit.corners);
    ++shadow_visual_wall_expanded;
    if(extra>0 && (uint64_t)extra>shadow_visual_wall_top_max)shadow_visual_wall_top_max=(uint64_t)extra;
  }
  slot->quad=original;slot->flip=flip;slot->draws=0;slot->individual_ready=0;
  ++shadow_visual_used;shadow_visual_pickups+=pickup;++shadow_visual_prepared;
  memcpy(shadow_visual_quad_copy,quad,sizeof(quad));
  for(unsigned i=0;i<4u;++i)memcpy((BYTE*)shadow_visual_quad_copy+offsets[i],fit.corners[i],12);
  shadow_visual_original_quad=original;shadow_visual_quad_flip=flip;
  return (uintptr_t)shadow_visual_quad_copy;
}
static void __attribute__((naked,noinline,used)) shadow_visual_quad_entry(void){
  /* On omission restore the original ESI, follow its next link once
   * and resume at the verified TEST ESI. No submit arguments were
   * pushed, so the native ADD ESP,0x60 must be skipped as well. */
  __asm__ volatile("pushfl\n\tpushal\n\tpushl %esi\n\tcall shadow_visual_prepare\n\taddl $4,%esp\n\t"
    "testl %eax,%eax\n\tjz 1f\n\t"
    "movl %eax,4(%esp)\n\tpopal\n\tpopfl\n\t"
    "movl 0x10(%esi),%eax\n\tmovl 0x18(%esi),%edx\n\tmovl 0x14(%esi),%ecx\n\t"
    "pushl $0x4098b7\n\tret\n\t"
    "1: popal\n\tpopfl\n\tmovl 0x8(%esi),%esi\n\tpushl $0x40a372\n\tret");
}
static int shadow_visual_install(void){
  char upload[8],density_line[128];
  DWORD n=GetEnvironmentVariableA("SPIDERMAN2K1FIX_SHADOW_DENSITY",upload,sizeof(upload));
  unsigned density=sa_density_percent(upload,n<sizeof(upload)?(size_t)n:0u);
  shadow_visual_actor_peak=sa_density_peak(0,density);
  shadow_visual_pickup_peak=sa_density_peak(1,density);
  snprintf(density_line,sizeof(density_line),"SHADOW-DENSITY: percent=%u actor-alpha=%d pickup-alpha=%d; geometry and feather radii unchanged",
    density,shadow_visual_actor_peak,shadow_visual_pickup_peak);
  log_line(density_line);
  n=GetEnvironmentVariableA("SPIDERMAN2K1FIX_SHADOW_UPLOAD",upload,sizeof(upload));
  shadow_visual_force_full=n==4u && !memcmp(upload,"full",4);
  /* Silhouettes remain opt-in. Both previous atlas modes and individual
   * texture overrides retain the original decoder and projection. */
  shadow_s4=!n || (n==5u && !memcmp(upload,"atlas",5));
  shadow_atlas_s3=shadow_s4 || (n==2u && !memcmp(upload,"s3",2));
  shadow_atlas_mode=shadow_atlas_s3 || (n==2u && !memcmp(upload,"s2",2));
  if(shadow_s4)log_line("SHADOW-S4: topology cache and projection optimization enabled");
  if(shadow_s4){
    n=GetEnvironmentVariableA("SPIDERMAN2K1FIX_SHADOW_S6",upload,sizeof(upload));
    unsigned both=!n || (n==1u && upload[0]=='1');
    shadow_s6_pairs=both || (n==5u && !memcmp(upload,"pairs",5));
    if(both || (n==7u && !memcmp(upload,"headers",7)))shadow_s6_verify_headers();
    snprintf(density_line,sizeof(density_line),"SHADOW-S6: live headers split=%u direct=%u pair batching=%u",
      shadow_s6_verified&1u,(shadow_s6_verified>>1)&1u,shadow_s6_pairs);
    log_line(density_line);
    /* Preserve S6 comparison modes when only its own switch is set. */
    n=GetEnvironmentVariableA("SPIDERMAN2K1FIX_SHADOW_S7",upload,sizeof(upload));
    unsigned s7=!n?both:(n==1u && upload[0]=='1');
    shadow_s7_pause=s7 || (n==5u && !memcmp(upload,"pause",5));
    shadow_s7_project=s7 || (n==7u && !memcmp(upload,"project",7));
    snprintf(density_line,sizeof(density_line),"SHADOW-S7: paused pose reuse=%u optimized projection=%u",
      shadow_s7_pause,shadow_s7_project);
    log_line(density_line);
    n=GetEnvironmentVariableA("SPIDERMAN2K1FIX_SHADOW_S8",upload,sizeof(upload));
    unsigned s8=!n?(s7 && both):(n==1u && upload[0]=='1');
    if(s8 || (n==4u && !memcmp(upload,"mesh",4)))shadow_s8_headers=shadow_s8_verify_mesh();
    shadow_s8_reuse=s8 || (n==5u && !memcmp(upload,"reuse",5));
    shadow_s8_log=s8 || (n==3u && !memcmp(upload,"log",3));
    shadow_s8_raster=shadow_s7_project && (s8 || (n==6u && !memcmp(upload,"raster",6)));
    snprintf(density_line,sizeof(density_line),"SHADOW-S8: mesh=%u reuse=%u log=%u raster=%u",
      shadow_s8_headers,shadow_s8_reuse,shadow_s8_log,shadow_s8_raster);
    log_line(density_line);
  }
  if(shadow_atlas_mode)log_line(shadow_s6_pairs?
    "SHADOW-ATLAS: S6 enabled, bounded tile updates, 4x2 tiles, 128px, minimum 2 changed tiles":shadow_atlas_s3?
    "SHADOW-ATLAS: S3 enabled, bounded tile updates, 4x2 tiles, 128px, minimum 3 changed tiles":
    "SHADOW-ATLAS: S2 enabled, 4x2 tiles, 128px, minimum 3 changed tiles");
  n=GetEnvironmentVariableA("SPIDERMAN2K1FIX_SHADOW_WALL_NATIVE",upload,sizeof(upload));
  shadow_visual_wall_native=n==1u && upload[0]=='1';
  n=GetEnvironmentVariableA("SPIDERMAN2K1FIX_SHADOW_WALL_CLIP",upload,sizeof(upload));
  shadow_visual_wall_clip=n==1u && upload[0]=='1';
  if(shadow_visual_wall_clip && !shadow_visual_wall_native)
    log_line("SHADOW-WALL-CLIP: experimental native receiver top guard; silhouettes remain dynamic; actual polygon bounds not established");
  if(shadow_visual_wall_native)
    log_line("SHADOW-WALL-RECEIVER: use native shadows on eligible steep player receivers");
  n=GetEnvironmentVariableA("SPIDERMAN2K1FIX_SHADOW_SURFACES",upload,sizeof(upload));
  shadow_surface_filter=!(n==1u && upload[0]=='0');
  log_line(shadow_surface_filter?"SHADOW-S5: floor and wall filter enabled":"SHADOW-S5: filter off (S4 comparison)");

  static const BYTE entry[]={0x8b,0x46,0x10,0x8b,0x56,0x18,0x8b,0x4e,0x14};
  static const BYTE next[]={0x8b,0x76,0x08,0x83,0xc4,0x60,0x85,0xf6,0x0f,0x85,0x2c,0xf5,0xff,0xff};
  BYTE patch[sizeof(entry)]={0xe9,0,0,0,0,0x90,0x90,0x90,0x90};
  void *site=(void*)(uintptr_t)0x4098aeu;
  DWORD old,ignored;uint32_t rel=(uint32_t)((uintptr_t)shadow_visual_quad_entry-0x4098b3u);
  int ok;
  if(!shadow_trace_signature(0x4098aeu,entry,sizeof(entry)) ||
     !shadow_trace_signature(0x40a36cu,next,sizeof(next)))return 0;
  if(!VirtualProtect(site,sizeof(entry),PAGE_EXECUTE_READWRITE,&old))return 0;
  memcpy(patch+1,&rel,4);memcpy(site,patch,sizeof(patch));
  ok=FlushInstructionCache(GetCurrentProcess(),site,sizeof(entry))!=0;
  if(!ok){memcpy(site,entry,sizeof(entry));FlushInstructionCache(GetCurrentProcess(),site,sizeof(entry));}
  if(!VirtualProtect(site,sizeof(entry),old,&ignored))log_line("SHADOW-VISUAL: code protection restore warning");
  return ok;
}
static int shadow_visual_draw(LONG flip,uint32_t idx,uint32_t material,uint32_t record_count,
    IDirect3DDevice7 *device,IDirectDrawSurface7 *source,D3DPRIMITIVETYPE type,DWORD fvf,
    LPVOID vertices,DWORD count,DWORD flags,HRESULT *result){
  SAQueueEntry *e;
  SAVisualSlot *slot=NULL;
  DWORD blend=0,atest=0,mag=0,min=0;
  if(shadow_projection_mode!=2u || shadow_visual_flip!=flip || shadow_projection_queue_flip!=flip ||
     idx>=SA_QUEUE_CAP || source!=shadow_visual_source)return 0;
  e=&shadow_projection_queue[idx];
  if(e->flip!=flip || e->material!=material || e->count!=record_count)return 0;
  for(unsigned i=0;i<SA_VISUAL_CAP;++i)if(shadow_visual_slots[i].quad==e->quad &&
    shadow_visual_slots[i].flip==flip){slot=&shadow_visual_slots[i];break;}
  if(!slot || (shadow_atlas_mode?!slot->staged_valid:!slot->texture))return 0;
  e->flip=-1; /* this queue record cannot authorize a second substitution */
  if(FAILED(IDirect3DDevice7_GetRenderState(device,D3DRENDERSTATE_ALPHABLENDENABLE,&blend)) || !blend ||
     FAILED(IDirect3DDevice7_GetRenderState(device,D3DRENDERSTATE_ALPHATESTENABLE,&atest)) || atest ||
     FAILED(IDirect3DDevice7_GetTextureStageState(device,0,D3DTSS_MAGFILTER,&mag)) || mag!=D3DTFG_LINEAR ||
     FAILED(IDirect3DDevice7_GetTextureStageState(device,0,D3DTSS_MINFILTER,&min)) || min!=D3DTFN_LINEAR)
    goto refused;
  uint32_t private_fan[8u*SA_ATLAS_STRIDE/4u];
  unsigned shared=0;
  if(shadow_atlas_mode){
    unsigned tile=(unsigned)(slot-shadow_visual_slots);
    shadow_atlas_flush(flip,source);
    if((shadow_atlas_resident&(1u<<tile)) && fvf==0x144UL){
      if(sa_atlas_vertices(private_fan,vertices,count,tile)){
        if(SUCCEEDED(IDirect3DDevice7_SetTexture(device,0,shadow_atlas_surface))){
          vertices=private_fan;shared=1;++shadow_atlas_draws;
        }else shadow_atlas_stop();
      }else ++shadow_atlas_bad_uv;
    }
    if(!shared){
      if(!shadow_atlas_single(slot,source,flip))goto refused;
      ++shadow_atlas_singles;
    }
  }
  if(!shared && FAILED(IDirect3DDevice7_SetTexture(device,0,slot->texture)))goto refused;
  *result=original_draw_primitive(device,type,fvf,vertices,count,flags);
  ++slot->draws;++shadow_visual_draws;
  if(FAILED(*result)){++shadow_visual_failed;shadow_visual_disabled=1;}
  if(FAILED(IDirect3DDevice7_SetTexture(device,0,source))){
    ++shadow_visual_failed;shadow_visual_disabled=1;shadow_hd_enabled=0;
    log_line("SHADOW-VISUAL: original texture restoration failed; replacement disabled");
  }
  return 1;
refused:
  ++shadow_visual_failed;shadow_visual_disabled=1;
  log_line("SHADOW-VISUAL: texture/state refusal, disabling future expanded quads");return 0;
}
#endif
