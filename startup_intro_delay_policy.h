#ifndef SPIDER_STARTUP_INTRO_DELAY_POLICY_H
#define SPIDER_STARTUP_INTRO_DELAY_POLICY_H
#include <stdint.h>
#define SPIDER_FIRST_INTRO_DELAY_MS 2000u

/* A monotonic, unsigned tick difference handles GetTickCount rollover. */
static uint32_t spider_intro_delay_remaining(uint32_t begin,uint32_t now){
    uint32_t elapsed=now-begin;
    return elapsed>=SPIDER_FIRST_INTRO_DELAY_MS?0u:SPIDER_FIRST_INTRO_DELAY_MS-elapsed;
}

/* Injectable clock/sleep for deterministic timing tests. The native startup
 * thread only waits; it never runs the game loop, opens Bink, or consumes
 * keyboard/controller events during this interval. */
static uint32_t spider_intro_delay_wait(uint32_t (*clock_ms)(void),
        void (*sleep_ms)(uint32_t)){
    uint32_t begin=clock_ms(),now=begin,remaining;
    while((remaining=spider_intro_delay_remaining(begin,now))!=0u){
        sleep_ms(remaining);
        now=clock_ms();
    }
    return now-begin;
}
#endif
