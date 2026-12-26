#ifndef SPIDER_STARTUP_INTRO_DELAY_POLICY_H
#define SPIDER_STARTUP_INTRO_DELAY_POLICY_H
#include <stdint.h>
#define SPIDER_FIRST_INTRO_DELAY_MS 1000u
#define SPIDER_INTRO_F10_DELAY_MS 1000u

/* The single input producer queues; the native movie thread consumes or
 * permanently closes the startup window. Repeated presses cannot rearm it. */
enum SpiderIntroF10State {
    SPIDER_INTRO_F10_IDLE=0,
    SPIDER_INTRO_F10_QUEUED=1,
    SPIDER_INTRO_F10_DELIVERED=2,
    SPIDER_INTRO_F10_CLOSED=3
};
static inline int spider_intro_f10_delay_due(int state,uint32_t begin,uint32_t now){
    return state==SPIDER_INTRO_F10_QUEUED && now-begin>=SPIDER_INTRO_F10_DELAY_MS;
}

/* A monotonic, unsigned tick difference handles GetTickCount rollover. */
static inline uint32_t spider_intro_delay_remaining(uint32_t begin,uint32_t now){
    uint32_t elapsed=now-begin;
    return elapsed>=SPIDER_FIRST_INTRO_DELAY_MS?0u:SPIDER_FIRST_INTRO_DELAY_MS-elapsed;
}

/* Injectable clock/sleep for deterministic timing tests. The native startup
 * thread only waits; it never runs the game loop, opens Bink, or consumes
 * keyboard/controller events during this interval. */
static inline uint32_t spider_intro_delay_wait(uint32_t (*clock_ms)(void),
        void (*sleep_ms)(uint32_t)){
    uint32_t begin=clock_ms(),now=begin,remaining;
    while((remaining=spider_intro_delay_remaining(begin,now))!=0u){
        sleep_ms(remaining);
        now=clock_ms();
    }
    return now-begin;
}
#endif
