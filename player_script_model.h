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
/* V41: opcode2 uses X/Z, opcode5 uses X/Y/Z. Native 0x4E61A0
 * /0x4E6150 subtract target minus player, arithmetic-shift each
 * component by 12, sum squares, take square root and truncate.
 * For nonoverflowing sums, native distance <64 iff squared <4096.
 * Refuse arithmetic overflow instead of modeling wraparound.
 * Target subtraction direction matters for negative fractions. */
typedef struct SpiderPlayerDistance {
    uint32_t squared,inside;
} SpiderPlayerDistance;
static int64_t spider_player_signed32(uint32_t x){
    return x<=0x7fffffffu?(int64_t)x:(int64_t)x-0x100000000LL;
}
static int spider_player_distance(uint32_t op,const uint32_t arg[4],
    const uint32_t pos[3],SpiderPlayerDistance *out){
    SpiderPlayerDistance r={0};
    uint64_t sum=0;
    uint32_t i,target;
    int64_t d,q;
    if(op!=2u && op!=5u)return 0;
    for(i=0;i<3u;++i){
        if(op==2u && i==1u)continue;
        target=arg[op==2u && i==2u?1u:i];
        d=spider_player_signed32(target)-spider_player_signed32(pos[i]);
        if(d<(-2147483647LL-1LL) || d>2147483647LL)return 0;
        q=d>=0?d/4096:-((-d+4095)/4096);
        sum+=(uint64_t)(q*q);
        if(sum>0x7fffffffu)return 0;
    }
    r.squared=(uint32_t)sum;
    r.inside=r.squared<4096u;
    *out=r;return 1;
}
/* Numeric continuity only, not a native object identity token.
 * Reset on context/sample gaps, changed resource/cursor/command or
 * operands. Report a first retreat after a near approach, not a
 * collision, crossing, or proof of the original bug. */
typedef struct SpiderPlayerRouteRun {
    uint32_t count,min_sq,last_sq,inside_seen,retreat_seen;
} SpiderPlayerRouteRun;
static int spider_player_route_observe(SpiderPlayerRouteRun *r,
    int continuous,const SpiderPlayerDistance *d){
    int retreat=0;
    if(!continuous || !r->count){
        SpiderPlayerRouteRun empty={0};
        *r=empty;r->min_sq=d->squared;
    }else if(!r->inside_seen && !r->retreat_seen &&
        r->min_sq<16384u && d->squared>r->last_sq){
        retreat=1;r->retreat_seen=1;
    }
    if(d->squared<r->min_sq)r->min_sq=d->squared;
    r->last_sq=d->squared;r->inside_seen|=d->inside;
    ++r->count;
    return retreat;
}
#endif
