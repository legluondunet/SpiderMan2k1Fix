#ifndef SPIDER_SAVESTATE_HELPER_GEOMETRY_H
#define SPIDER_SAVESTATE_HELPER_GEOMETRY_H
#include "savestate_venom_phase.h"

/* Detached geometry record: 13 scalar words plus 12 words per point.
 * Explicit little endian; no struct padding, native pointers, or
 * effect payloads. Versioned format for testing only, not a save file.
 * V17 validates actual allocations before encoding. A different
 * point count is legitimate and must not require old allocation IDs. */
#define SPIDER_GEOMETRY_HEADER_WORDS 15u
#define SPIDER_GEOMETRY_MAX_BYTES (4u*(SPIDER_GEOMETRY_HEADER_WORDS+12u*SPIDER_VENOM_WEB_MAX))
typedef struct SpiderGeometryReport {
    uint32_t bytes,points,strip_points,effect_slots,rebased_age;
} SpiderGeometryReport;
static void spider_geometry_put(uint8_t *p,uint32_t v){
    unsigned i;for(i=0;i<4u;++i)p[i]=(uint8_t)(v>>(i*8u));
}
static int spider_geometry_shape(const SpiderVenomHelperState *s){
    return s->count && s->count<=SPIDER_VENOM_WEB_MAX &&
        s->node[0]<344u && s->node[1]<344u &&
        s->phase>=0x800u && s->phase<=0x1000u && s->age<=6u;
}
static uint32_t spider_geometry_encode(const SpiderVenomHelperState *s,uint8_t *out,uint32_t capacity){
    uint32_t i,j,k=0,bytes;
    if(!spider_geometry_shape(s))return 0;
    bytes=4u*(SPIDER_GEOMETRY_HEADER_WORDS+12u*s->count);
    if(capacity<bytes)return 0;
#define GEOM_PUT(v) do {spider_geometry_put(out+4u*k++,(v));} while(0)
    GEOM_PUT(0x31474856u); /* VHG1 */
    GEOM_PUT(bytes);GEOM_PUT(s->count);
    GEOM_PUT(s->node[0]);GEOM_PUT(s->node[1]);GEOM_PUT(s->phase);
    GEOM_PUT(s->step);GEOM_PUT(s->age);GEOM_PUT(s->span);
    for(i=0;i<3u;++i)GEOM_PUT(s->origin[i]);
    for(i=0;i<3u;++i)GEOM_PUT(s->direction[i]);
    for(i=0;i<s->count;++i)for(j=0;j<4u;++j)GEOM_PUT(s->points[i][j]);
    for(i=0;i<2u*s->count;++i)for(j=0;j<4u;++j)GEOM_PUT(s->strip[i][j]);
#undef GEOM_PUT
    return bytes;
}
static int spider_geometry_decode(const uint8_t *in,uint32_t bytes,SpiderVenomHelperState *out){
    SpiderVenomHelperState s={0};
    uint32_t i,j,k=3;
    if(bytes<4u*SPIDER_GEOMETRY_HEADER_WORDS || bytes>SPIDER_GEOMETRY_MAX_BYTES ||
       spider_state_le32(in)!=0x31474856u || spider_state_le32(in+4u)!=bytes)return 0;
    s.count=spider_state_le32(in+8u);
    if(!s.count || s.count>SPIDER_VENOM_WEB_MAX ||
       bytes!=4u*(SPIDER_GEOMETRY_HEADER_WORDS+12u*s.count))return 0;
#define GEOM_GET() spider_state_le32(in+4u*k++)
    s.node[0]=GEOM_GET();s.node[1]=GEOM_GET();s.phase=GEOM_GET();
    s.step=GEOM_GET();s.age=GEOM_GET();s.span=GEOM_GET();
    for(i=0;i<3u;++i)s.origin[i]=GEOM_GET();
    for(i=0;i<3u;++i)s.direction[i]=GEOM_GET();
    if(!spider_geometry_shape(&s))return 0;
    for(i=0;i<s.count;++i)for(j=0;j<4u;++j)s.points[i][j]=GEOM_GET();
    for(i=0;i<2u*s.count;++i)for(j=0;j<4u;++j)s.strip[i][j]=GEOM_GET();
#undef GEOM_GET
    *out=s;return 1;
}
/* Build a fresh logical geometry image even when current geometry has
 * a different count. Effect slots are counts only, not reconstructed
 * effects. Native allocation, world links, matrices, segment records,
 * RNG, resource pose and animation dependencies remain unresolved. */
static int spider_geometry_roundtrip(const SpiderVenomHelperState *s,uint32_t tick,SpiderGeometryReport *r){
    uint8_t wire[SPIDER_GEOMETRY_MAX_BYTES],check[SPIDER_GEOMETRY_MAX_BYTES];
    SpiderVenomHelperState restored;
    uint32_t bytes,stamp;
    memset(r,0,sizeof(*r));
    bytes=spider_geometry_encode(s,wire,sizeof(wire));
    if(!bytes || !spider_geometry_decode(wire,bytes,&restored) ||
       spider_geometry_encode(&restored,check,sizeof(check))!=bytes ||
       memcmp(wire,check,bytes) ||
       !spider_state_rebase_stamp(tick,tick-restored.age,tick,&stamp))return 0;
    r->bytes=bytes;r->points=restored.count;r->strip_points=2u*restored.count;
    r->effect_slots=restored.count;r->rebased_age=tick-stamp;
    return 1;
}
static inline int spider_geometry_preview(const SpiderStateMeta *m,const uint8_t *image,uint32_t n,
    uint32_t captured_tick,uint32_t current_tick,SpiderGeometryReport *r){
    SpiderVenomHelperState state;
    SpiderVenomHelperReport report;
    memset(r,0,sizeof(*r));
    return spider_venom_helper_encode(m,image,n,captured_tick,&state,&report)==SPIDER_HELPER_OK &&
        spider_geometry_roundtrip(&state,current_tick,r);
}
#endif
