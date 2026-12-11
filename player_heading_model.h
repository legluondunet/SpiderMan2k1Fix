#ifndef SPIDER_PLAYER_HEADING_MODEL_H
#define SPIDER_PLAYER_HEADING_MODEL_H
#include <stdint.h>
/* An experimental, scene-local comparison, NOT a global camera fix.
 * Native heading is (input angle + camera angle) modulo 4096.
 * Anchor only on two consecutive reference-velocity samples with
 * identical angles. Never compensate a change in the input angle. */
/* V44: both straight-run representations actually observed in V42
 * and V43. V43 uses X=0 rather than X=2080 on its stable run.
 * Do not anchor during acceleration, lateral turning or vertical motion. */
static int spider_heading_reference(uint32_t anim,const uint32_t movement[3]){
    return anim==21u && (movement[0]==0u || movement[0]==2080u) &&
        movement[1]==0u && movement[2]==81856u;
}
typedef struct SpiderHeadingAnchor {
    uint32_t primed,locked,local,camera,heading;
} SpiderHeadingAnchor;
static uint32_t spider_heading_step(SpiderHeadingAnchor *a,
    uint32_t requested,uint32_t local,uint32_t camera,
    int reference_velocity,int continuous,int trial){
    requested&=4095u;local&=4095u;camera&=4095u;
    if(!continuous || (a->primed && a->local!=local) ||
       requested!=((local+camera)&4095u)){
        SpiderHeadingAnchor empty={0};*a=empty;
    }
    if(requested!=((local+camera)&4095u))return requested;
    if(a->locked)
        return trial && camera!=a->camera?a->heading:requested;
    if(!reference_velocity){
        SpiderHeadingAnchor empty={0};*a=empty;return requested;
    }
    if(a->primed && a->camera==camera && a->heading==requested)
        a->locked=1;
    else {
        a->primed=1;a->local=local;a->camera=camera;a->heading=requested;
    }
    return requested;
}
/* Carry an existing ground anchor, never create one in midair.
 * At most three interpreter calls/eight native ticks across the
 * transition, then at most one call/six ticks between air sites.
 * Two sites may execute in the same interpreter interval. */
static int spider_heading_air_continuous(uint32_t calls,uint32_t ticks,int first){
    return first?(calls>=1u && calls<=3u && ticks<=8u):
        (calls<=1u && ticks<=6u);
}
static uint32_t spider_heading_air(const SpiderHeadingAnchor *a,
    uint32_t requested,uint32_t local,uint32_t camera,int continuous,int trial){
    requested&=4095u;local&=4095u;camera&=4095u;
    if(!trial || !continuous || !a->locked || local!=a->local ||
       requested!=((local+camera)&4095u))return requested;
    return a->heading;
}
#endif
