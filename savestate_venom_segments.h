#ifndef SPIDER_SAVESTATE_VENOM_SEGMENTS_H
#define SPIDER_SAVESTATE_VENOM_SEGMENTS_H
#include "savestate_helper_geometry.h"

/* Native 0x4F9439 computes (rate * third_tick + phase) & 4095.
 * Only for that per-segment oscillator: preserve the phase at the
 * destination tick and for subsequent equal tick increments.
 * Other wave mode at 0x4F94D2 uses global tick directly; do not
 * claim to restore it. No texture, allocator or global list writes. */
static uint32_t spider_segment_angle(uint32_t rate,uint32_t phase,uint32_t tick){
    return (rate*tick+phase)&0xfffu;
}
static uint32_t spider_segment_rebase(uint32_t rate,uint32_t phase,uint32_t from,uint32_t to){
    return (spider_segment_angle(rate,phase,from)-rate*to)&0xfffu;
}
typedef struct SpiderSegmentPreview {
    uint32_t count,wave_enabled,owned_textures,missing_textures,rebased;
    uint32_t first_angle,last_angle,shared_slot4;
} SpiderSegmentPreview;
/* Rebuild independent logical records; never replay saved texture
 * addresses or record links. Return success for this scalar subset
 * only, even when resources are still unresolved. */
static int spider_segments_build(const SpiderVenomHelperState *s,uint32_t from,uint32_t to,
    SpiderVenomSegment out[SPIDER_VENOM_WEB_MAX],SpiderSegmentPreview *r){
    SpiderVenomSegment local[SPIDER_VENOM_WEB_MAX]={0};
    uint32_t i,j;
    memset(r,0,sizeof(*r));
    if(!spider_geometry_shape(s))return 0;
    for(i=0;i<s->count;++i){
        const SpiderVenomSegment *a=&s->segments[i];
        SpiderVenomSegment *b=&local[i];
        if(a->rate>255u || a->phase>65535u || a->amplitude>255u ||
           a->offset>255u || a->fraction>255u || a->effect_visible>255u ||
           a->effect_size[0]>65535u || a->effect_size[1]>65535u ||
           a->owns_texture>1u || a->texture_present>1u || a->shared_slot4>1u ||
           (a->shared_slot4 && (a->owns_texture || !a->texture_present)))return 0;
        *b=*a;
        b->phase=spider_segment_rebase(a->rate,a->phase,from,to);
        for(j=0;j<=6u;++j)
            if(spider_segment_angle(a->rate,a->phase,from+j)!=
               spider_segment_angle(b->rate,b->phase,to+j))return 0;
        r->rebased++;
        r->owned_textures+=a->owns_texture;
        r->missing_textures+=!a->texture_present;
        r->shared_slot4+=a->shared_slot4;
    }
    r->count=s->count;r->wave_enabled=s->wave_enabled;
    r->first_angle=spider_segment_angle(local[0].rate,local[0].phase,to);
    r->last_angle=spider_segment_angle(local[s->count-1u].rate,local[s->count-1u].phase,to);
    memcpy(out,local,sizeof(local));
    return 1;
}
static inline int spider_segments_preview(const SpiderStateMeta *m,const uint8_t *image,uint32_t n,
    uint32_t from,uint32_t to,SpiderSegmentPreview *r){
    SpiderVenomHelperState s;
    SpiderVenomHelperReport helper;
    SpiderVenomSegment detached[SPIDER_VENOM_WEB_MAX];
    memset(r,0,sizeof(*r));
    return spider_venom_helper_encode(m,image,n,from,&s,&helper)==SPIDER_HELPER_OK &&
        spider_segments_build(&s,from,to,detached,r);
}
#endif
