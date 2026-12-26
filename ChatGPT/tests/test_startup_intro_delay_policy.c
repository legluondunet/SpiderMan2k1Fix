#include <assert.h>
#include <stdio.h>
#include "startup_intro_delay_policy.h"

static uint32_t simulated_clock,requested_total;
static unsigned sleeps;
static uint32_t mode;
static uint32_t test_clock(void){return simulated_clock;}
static void test_sleep(uint32_t ms){
    assert(ms>0 && ms<=SPIDER_FIRST_INTRO_DELAY_MS);
    ++sleeps;requested_total+=ms;
    /* Model a first early wake, a precise wake, and scheduler overshoot. */
    if(mode==1u && sleeps==1u)simulated_clock+=ms-17u;
    else if(mode==2u)simulated_clock+=ms+23u;
    else simulated_clock+=ms;
}
static void test_case(uint32_t start,unsigned kind,unsigned want_sleeps,uint32_t want_elapsed){
    simulated_clock=start;mode=kind;sleeps=0;requested_total=0;
    assert(spider_intro_delay_wait(test_clock,test_sleep)==want_elapsed);
    assert(sleeps==want_sleeps);
}
int main(void){
    assert(spider_intro_delay_remaining(100,100)==1000u);
    assert(spider_intro_delay_remaining(100,1099)==1u);
    assert(spider_intro_delay_remaining(100,1100)==0u);
    assert(spider_intro_delay_remaining(100,3000)==0u);
    assert(spider_intro_delay_remaining(UINT32_MAX-100u,898u)==1u);
    assert(spider_intro_delay_remaining(UINT32_MAX-100u,899u)==0u);
    test_case(100,0,1,1000);
    test_case(100,1,2,1000);
    test_case(100,2,1,1023);
    test_case(UINT32_MAX-20u,1,2,1000);
    assert(!spider_intro_f10_delay_due(SPIDER_INTRO_F10_IDLE,100,1100));
    assert(!spider_intro_f10_delay_due(SPIDER_INTRO_F10_QUEUED,100,1099));
    assert(spider_intro_f10_delay_due(SPIDER_INTRO_F10_QUEUED,100,1100));
    assert(spider_intro_f10_delay_due(SPIDER_INTRO_F10_QUEUED,100,1240));
    assert(!spider_intro_f10_delay_due(SPIDER_INTRO_F10_DELIVERED,100,2200));
    assert(!spider_intro_f10_delay_due(SPIDER_INTRO_F10_CLOSED,100,2200));
    assert(!spider_intro_f10_delay_due(SPIDER_INTRO_F10_QUEUED,0,999));
    assert(spider_intro_f10_delay_due(SPIDER_INTRO_F10_QUEUED,0,1000));
    assert(!spider_intro_f10_delay_due(SPIDER_INTRO_F10_QUEUED,UINT32_MAX-100u,898u));
    assert(spider_intro_f10_delay_due(SPIDER_INTRO_F10_QUEUED,UINT32_MAX-100u,899u));
    puts("First intro delay policy: PASS");return 0;
}
