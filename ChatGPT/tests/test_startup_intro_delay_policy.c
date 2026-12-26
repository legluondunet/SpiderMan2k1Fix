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
    assert(spider_intro_delay_remaining(100,100)==2000u);
    assert(spider_intro_delay_remaining(100,2099)==1u);
    assert(spider_intro_delay_remaining(100,2100)==0u);
    assert(spider_intro_delay_remaining(100,3000)==0u);
    assert(spider_intro_delay_remaining(UINT32_MAX-100u,899u)==1000u);
    test_case(100,0,1,2000);
    test_case(100,1,2,2000);
    test_case(100,2,1,2023);
    test_case(UINT32_MAX-20u,1,2,2000);
    puts("First intro delay policy: PASS");return 0;
}
