#ifndef SPIDER_FPS_COUNTER_POLICY_H
#define SPIDER_FPS_COUNTER_POLICY_H
#include <stdint.h>
/* Actual completed presentations; no dependence on simulation ticks,
 * target limiter, debug logging or GPU readback. */
typedef struct {
  uint64_t start,last;
  unsigned active,intervals,fps;
} SpiderFPSCounter;
static inline void spider_fps_counter_reset(SpiderFPSCounter *p){
  *p=(SpiderFPSCounter){0};
}
static inline void spider_fps_counter_present(SpiderFPSCounter *p,uint64_t now){
  if(!p->active || now<p->last || now-p->last>1500u){
    *p=(SpiderFPSCounter){now,now,1,0,0};return;
  }
  p->last=now;++p->intervals;
  uint64_t ms=now-p->start;
  if(ms>=500u){
    uint64_t fps=((uint64_t)p->intervals*1000u+ms/2u)/ms;
    p->fps=(unsigned)(fps>999u?999u:fps);
    p->start=now;p->intervals=0;
  }
}
#endif
