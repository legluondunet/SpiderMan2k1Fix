#ifndef SPIDER_PLAYER_HEADING_MODEL_H
#define SPIDER_PLAYER_HEADING_MODEL_H
#include <stdint.h>
/* An experimental, scene-local comparison, NOT a global camera fix.
 * Native heading is (input angle + camera angle) modulo 4096.
 * Anchor only on two consecutive reference-velocity samples with
 * identical angles. Never compensate a change in the input angle. */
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
#endif
