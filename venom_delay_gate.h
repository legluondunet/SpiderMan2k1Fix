#ifndef SPIDER_VENOM_DELAY_GATE_H
#define SPIDER_VENOM_DELAY_GATE_H
#include <stdint.h>
/* Retail 0x4E9B23/0x4E9BE5: first add object delta, then sign-extend
 * delay WORD; -1 always passes, otherwise UNSIGNED comparison.
 * At 0x4E9C02 elapsed is cleared, not reduced by the delay.
 * This only models the first gate, not the command dispatcher. */
typedef struct SpiderVenomDelayGate {
    uint32_t elapsed,ready,immediate,overshoot;
} SpiderVenomDelayGate;
static int spider_venom_delay_gate(uint32_t elapsed,uint32_t delta,
    uint32_t delay_word,SpiderVenomDelayGate *out){
    SpiderVenomDelayGate g={0};
    uint32_t delay;
    if(delta>6u || delay_word>65535u || elapsed>UINT32_MAX-delta)return 0;
    g.elapsed=elapsed+delta;
    delay=delay_word&0x8000u?delay_word|0xffff0000u:delay_word;
    g.immediate=delay_word==0xffffu;
    g.ready=g.immediate || g.elapsed>=delay;
    if(g.ready && !g.immediate && delay_word<0x8000u)
        g.overshoot=g.elapsed-delay;
    *out=g;return 1;
}
#endif
