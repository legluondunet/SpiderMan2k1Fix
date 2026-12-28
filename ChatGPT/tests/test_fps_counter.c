#include "../../fps_counter_policy.h"
#include <assert.h>
#include <stdio.h>
int main(void){
  SpiderFPSCounter p={0};
  spider_fps_counter_present(&p,1000);
  for(unsigned i=1;i<=30;++i)spider_fps_counter_present(&p,1000+i*1000/60);
  assert(p.fps==60 && p.intervals==0);
  for(unsigned i=1;i<=15;++i)spider_fps_counter_present(&p,1500+i*1000/30);
  assert(p.fps==30);
  spider_fps_counter_present(&p,8000);assert(p.fps==0);
  for(unsigned i=1;i<=20;++i)spider_fps_counter_present(&p,8000+i*25);
  assert(p.fps==40);
  spider_fps_counter_reset(&p);assert(!p.active && !p.fps);
  puts("FPS counter: actual presentation intervals, pause reset and rates OK");
}
