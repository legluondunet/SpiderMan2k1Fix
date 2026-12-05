#ifndef SPIDER_SAVESTATE_TIMER_LEASE_H
#define SPIDER_SAVESTATE_TIMER_LEASE_H
#include <stdint.h>
#include <limits.h>
#ifdef _WIN32
#include <windows.h>
typedef LONG SpiderTimerAtomic;
static inline SpiderTimerAtomic spider_timer_cas(volatile SpiderTimerAtomic *p,SpiderTimerAtomic next,SpiderTimerAtomic expected){
    return InterlockedCompareExchange(p,next,expected);
}
static inline void spider_timer_inc(volatile SpiderTimerAtomic *p){InterlockedIncrement(p);}
static inline void spider_timer_dec(volatile SpiderTimerAtomic *p){InterlockedDecrement(p);}
#else
typedef int32_t SpiderTimerAtomic;
static inline SpiderTimerAtomic spider_timer_cas(volatile SpiderTimerAtomic *p,SpiderTimerAtomic next,SpiderTimerAtomic expected){
    __atomic_compare_exchange_n(p,&expected,next,0,__ATOMIC_SEQ_CST,__ATOMIC_SEQ_CST);
    return expected;
}
static inline void spider_timer_inc(volatile SpiderTimerAtomic *p){__atomic_add_fetch(p,1,__ATOMIC_SEQ_CST);}
static inline void spider_timer_dec(volatile SpiderTimerAtomic *p){__atomic_sub_fetch(p,1,__ATOMIC_SEQ_CST);}
#endif
static inline SpiderTimerAtomic spider_timer_load(volatile SpiderTimerAtomic *p){return spider_timer_cas(p,0,0);}
/* 0: idle; positive: callbacks in flight; -1: exclusive capture.
 * Callbacks never block or wait for the capture thread. If a capture owns
 * the lease, the notification is deliberately omitted (like native pause).
 * No attempt is made to catch up a missed notification after capture. */
typedef struct SpiderTimerLease {
    volatile SpiderTimerAtomic state,entered,skipped;
} SpiderTimerLease;
static inline int spider_timer_callback_begin(SpiderTimerLease *g){
    SpiderTimerAtomic old=spider_timer_load(&g->state);
    for(;;){
        if(old<0 || old==INT32_MAX){spider_timer_inc(&g->skipped);return 0;}
        SpiderTimerAtomic observed=spider_timer_cas(&g->state,old+1,old);
        if(observed==old){spider_timer_inc(&g->entered);return 1;}
        old=observed;
    }
}
static inline void spider_timer_callback_end(SpiderTimerLease *g){spider_timer_dec(&g->state);}
static inline int spider_timer_capture_begin(SpiderTimerLease *g){return spider_timer_cas(&g->state,-1,0)==0;}
static inline int spider_timer_capture_end(SpiderTimerLease *g){return spider_timer_cas(&g->state,0,-1)==-1;}
#endif
