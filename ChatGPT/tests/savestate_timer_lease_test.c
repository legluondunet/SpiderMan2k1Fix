#include <assert.h>
#include "savestate_timer_lease.h"
#ifndef _WIN32
#include <pthread.h>
static SpiderTimerLease shared;
static volatile SpiderTimerAtomic inside_callbacks,inside_capture;
static void *callback_worker(void *arg){
    unsigned i;(void)arg;
    for(i=0;i<100000u;++i){
        if(!spider_timer_callback_begin(&shared))continue;
        spider_timer_inc(&inside_callbacks);
        assert(spider_timer_load(&inside_capture)==0);
        spider_timer_dec(&inside_callbacks);
        spider_timer_callback_end(&shared);
    }
    return 0;
}
static void stress(void){
    pthread_t workers[3];unsigned i;
    for(i=0;i<3u;++i)assert(!pthread_create(&workers[i],0,callback_worker,0));
    for(i=0;i<100000u;++i){
        if(!spider_timer_capture_begin(&shared))continue;
        spider_timer_inc(&inside_capture);
        assert(spider_timer_load(&inside_callbacks)==0);
        spider_timer_dec(&inside_capture);
        assert(spider_timer_capture_end(&shared));
    }
    for(i=0;i<3u;++i)assert(!pthread_join(workers[i],0));
    assert(spider_timer_load(&shared.state)==0);
    assert(spider_timer_load(&shared.entered)+spider_timer_load(&shared.skipped)==300000);
}
#endif
int main(void){
    SpiderTimerLease g={0};
    assert(spider_timer_capture_begin(&g));
    assert(!spider_timer_capture_begin(&g));
    assert(!spider_timer_callback_begin(&g));
    assert(spider_timer_load(&g.skipped)==1);
    assert(spider_timer_capture_end(&g));
    assert(!spider_timer_capture_end(&g));
    assert(spider_timer_callback_begin(&g));
    assert(spider_timer_callback_begin(&g));
    assert(!spider_timer_capture_begin(&g));
    spider_timer_callback_end(&g);
    assert(!spider_timer_capture_begin(&g));
    spider_timer_callback_end(&g);
    assert(spider_timer_load(&g.entered)==2);
    assert(spider_timer_capture_begin(&g));
    assert(spider_timer_capture_end(&g));
#ifndef _WIN32
    stress();
#endif
    return 0;
}
