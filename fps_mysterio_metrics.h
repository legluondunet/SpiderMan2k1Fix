#ifndef SPIDER_FPS_MYSTERIO_METRICS_H
#define SPIDER_FPS_MYSTERIO_METRICS_H
#include <stdint.h>
/* All metrics concern native beam update calls, not newly created projectiles.
 * One turn is 4096 angle units. A collision return counts a contact attempt,
 * not accepted health damage (invincibility may prevent that). */
typedef struct FPSMystBeamMetrics {
    uint32_t samples,contacts,angle_samples,intervals,gaps;
    uint32_t first_ms,last_ms,first_tick,last_tick,active_ms,active_ticks;
    uint32_t min_ticks,max_ticks,min_ms,max_ms,yaw_travel,max_yaw_step;
    unsigned last_yaw,angle_valid;
} FPSMystBeamMetrics;
static unsigned fps_myst_angle_step(unsigned a,unsigned b){
    unsigned d=(a-b)&4095u;return d>2048u?4096u-d:d;
}
static void fps_myst_measure(FPSMystBeamMetrics *m,uint32_t ms,uint32_t tick,
    int angle_ok,unsigned yaw,int contact){
    yaw&=4095u;
    if(m->samples){
        uint32_t dt=tick-m->last_tick,dm=ms-m->last_ms;
        /* Gaps are reported, not mistaken for continuous motion. */
        if(dm<=250u && dt<=15u){
            if(!m->intervals || dt<m->min_ticks)m->min_ticks=dt;
            if(!m->intervals || dm<m->min_ms)m->min_ms=dm;
            if(dt>m->max_ticks)m->max_ticks=dt;
            if(dm>m->max_ms)m->max_ms=dm;
            ++m->intervals;m->active_ms+=dm;m->active_ticks+=dt;
            if(angle_ok && m->angle_valid){
                unsigned d=fps_myst_angle_step(yaw,m->last_yaw);
                m->yaw_travel+=d;if(d>m->max_yaw_step)m->max_yaw_step=d;
            }
        }else ++m->gaps;
    }else {m->first_ms=ms;m->first_tick=tick;}
    ++m->samples;m->contacts+=contact!=0;m->angle_samples+=angle_ok!=0;
    m->last_ms=ms;m->last_tick=tick;m->last_yaw=yaw;m->angle_valid=angle_ok!=0;
}
#endif
