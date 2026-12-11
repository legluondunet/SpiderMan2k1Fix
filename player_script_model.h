#ifndef SPIDER_PLAYER_SCRIPT_MODEL_H
#define SPIDER_PLAYER_SCRIPT_MODEL_H
#include <stdint.h>
/* Retail player command constructor and dispatch, distinct from CVenom.
 * Only these exact record lengths are established for CutScene commands.
 * No pointer, target-distance claim, or command execution here. */
static uint32_t spider_player_command_words(uint32_t op){
    switch(op){
    case 2u:case 3u:case 6u:case 8u:return 5u;
    case 5u:return 7u;
    case 7u:case 9u:return 4u;
    case 15u:return 3u;
    default:return 0u;
    }
}
typedef struct SpiderPlayerWaitStep {
    uint32_t complete,next;
} SpiderPlayerWaitStep;
/* 0x4BCD68: opcode 9 expires on a negative result, not at zero.
 * Constructor biases the timer by the current delta; the same
 * interpreter invocation can immediately subtract that delta.
 * Restrict to nonnegative signed countdowns and native deltas. */
static int spider_player_wait_step(uint32_t remaining,uint32_t delta,
    SpiderPlayerWaitStep *out){
    SpiderPlayerWaitStep v={0};
    if(remaining>0x7fffffffu || delta>6u)return 0;
    v.complete=remaining<delta;
    v.next=v.complete?0u:remaining-delta;
    *out=v;return 1;
}
#endif
