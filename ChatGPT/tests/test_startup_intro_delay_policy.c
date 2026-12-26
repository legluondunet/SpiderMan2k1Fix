#include <assert.h>
#include <stdio.h>
#include "startup_intro_delay_policy.h"

int main(void){
    uint32_t first=spider_intro_f10_target(1),later=spider_intro_f10_target(0);
    assert(first==500u && later==0u);
    assert(!spider_intro_f10_delay_due(SPIDER_INTRO_F10_IDLE,100,600,first));
    assert(!spider_intro_f10_delay_due(SPIDER_INTRO_F10_QUEUED,100,599,first));
    assert(spider_intro_f10_delay_due(SPIDER_INTRO_F10_QUEUED,100,600,first));
    assert(spider_intro_f10_delay_due(SPIDER_INTRO_F10_QUEUED,100,765,first));
    assert(spider_intro_f10_delay_due(SPIDER_INTRO_F10_QUEUED,100,100,later));
    assert(!spider_intro_f10_delay_due(SPIDER_INTRO_F10_DELIVERED,100,1000,first));
    assert(!spider_intro_f10_delay_due(SPIDER_INTRO_F10_CLOSED,100,1000,later));
    assert(!spider_intro_f10_delay_due(SPIDER_INTRO_F10_QUEUED,0,499,first));
    assert(spider_intro_f10_delay_due(SPIDER_INTRO_F10_QUEUED,0,500,first));
    assert(!spider_intro_f10_delay_due(SPIDER_INTRO_F10_QUEUED,UINT32_MAX-100u,398u,first));
    assert(spider_intro_f10_delay_due(SPIDER_INTRO_F10_QUEUED,UINT32_MAX-100u,399u,first));
    puts("First movie F10 policy: PASS");return 0;
}
