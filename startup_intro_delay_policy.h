#ifndef SPIDER_STARTUP_INTRO_DELAY_POLICY_H
#define SPIDER_STARTUP_INTRO_DELAY_POLICY_H
#include <stdint.h>
#define SPIDER_FIRST_MOVIE_F10_DELAY_MS 500u

/* The single input producer queues; the native movie thread consumes or
 * permanently closes the startup window. Repeated presses cannot rearm it. */
enum SpiderIntroF10State {
    SPIDER_INTRO_F10_IDLE=0,
    SPIDER_INTRO_F10_QUEUED=1,
    SPIDER_INTRO_F10_DELIVERED=2,
    SPIDER_INTRO_F10_CLOSED=3
};
static inline uint32_t spider_intro_f10_target(int first_movie){
    return first_movie?SPIDER_FIRST_MOVIE_F10_DELAY_MS:0u;
}
/* Real elapsed time; unsigned subtraction also handles tick rollover. */
static inline int spider_intro_f10_delay_due(int state,uint32_t begin,uint32_t now,uint32_t target){
    return state==SPIDER_INTRO_F10_QUEUED && now-begin>=target;
}
#endif
