#ifndef SPIDER_SCRIPT_WAIT_MODEL_H
#define SPIDER_SCRIPT_WAIT_MODEL_H
#include <stddef.h>
#include <stdint.h>
/* Experimental equivalence of a simple terminal wait at constant
 * native delta2 to the observed working delta3 reference. Includes
 * initial delta2, zero-active update, inactive/pulse and successor.
 * The reference is empirical, not a proven original engine policy.
 * No global carry or assumptions about other opcodes. */
typedef struct SpiderScriptWaitTrial {
    uint32_t duration,adjusted,reference_span,native_span,trial_span;
} SpiderScriptWaitTrial;

static uint32_t spider_wait_span(uint32_t duration,uint32_t step){
    return (3u+(duration>2u?(duration-2u+step-1u)/step:0u))*step;
}

static int spider_wait_trial_plan(uint32_t duration,SpiderScriptWaitTrial *out){
    SpiderScriptWaitTrial v={0};
    if(!duration || duration>65535u)return 0;
    v.duration=duration;
    v.reference_span=spider_wait_span(duration,3u);
    v.native_span=spider_wait_span(duration,2u);
    /* At 30 Hz both the initial and later delta are 2. Account for
     * the two native handoff updates, then round up in the engine. */
    v.adjusted=v.reference_span-4u;
    if(v.adjusted>65535u || v.adjusted<duration)return 0;
    v.trial_span=spider_wait_span(v.adjusted,2u);
    if(v.trial_span<v.reference_span || v.trial_span-v.reference_span>1u)return 0;
    *out=v;return 1;
}

/* For a regular cap, preserve the native first delta of two ticks and
 * the three native handoff updates, but express their duration in the
 * 60Hz tick domain. phase is the initial fractional tick in [0, cap).
 * The zero cap represents the zero-frame-cost lower bound (uncapped),
 * not a measurement of the actual achieved FPS. */
static inline uint32_t spider_wait_span_cap(uint32_t duration,uint32_t cap,
    uint32_t phase){
    uint32_t ticks=duration>2u?duration-2u:0u;
    uint32_t updates;
    if(!cap)return ticks;
    updates=ticks?(ticks*cap-phase+59u)/60u:0u;
    return (phase+(updates+3u)*60u)/cap;
}

/* Same empirically validated 20Hz reference at every accepted faster
 * cap. At regular cadence, the three handoff updates consume at least
 * floor(180/cap) ticks, independent of fractional clock phase.
 * Subtract that minimum rather than rounding up: the adjusted wait
 * cannot finish early in the regular-cadence model. At 30 the result
 * is exactly the validated V50/V52 plan. For uncapped execution do
 * not predict future updates: budget zero handoff ticks, then let
 * native ordering complete. Variable FPS/stalls may still add or
 * subtract handoff time; the plan is not a measured deadline. */
static inline int spider_wait_trial_plan_for_cap(uint32_t duration,
    unsigned cap,SpiderScriptWaitTrial *out){
    SpiderScriptWaitTrial v={0};
    uint32_t handoff;
    if(!out || !duration || duration>65535u ||
       (cap!=0u && (cap<=20u || cap>240u)))return 0;
    if(cap==30u)return spider_wait_trial_plan(duration,out);
    handoff=cap?180u/cap:0u;
    v.duration=duration;
    v.reference_span=spider_wait_span(duration,3u);
    v.adjusted=v.reference_span+2u-handoff;
    if(v.adjusted>65535u || v.adjusted<duration)return 0;
    v.native_span=spider_wait_span_cap(duration,cap,0u);
    v.trial_span=spider_wait_span_cap(v.adjusted,cap,0u);
    if(v.trial_span<v.reference_span || v.trial_span-v.reference_span>3u)return 0;
    *out=v;return 1;
}

/* Offline refinement: error diffusion ONLY within a verified causal
 * sequence of terminal waits. Carry is the modeled accumulated
 * rounding excess in ticks (0 or 1), not measured clock drift.
 * Never share carry across unrelated actors, fan-out/fan-in,
 * level epochs or ambiguous/reentrant native dispatches.
 * The runtime does not call this helper; it uses the cap-aware plan.
 * Leave outputs unchanged on refusal. */
static inline int spider_wait_trial_balanced(uint32_t duration,
    unsigned *carry,SpiderScriptWaitTrial *out){
    SpiderScriptWaitTrial v;
    unsigned next;
    if(!carry || !out || *carry>1u ||
       !spider_wait_trial_plan(duration,&v))return 0;
    next=*carry;
    if(v.trial_span!=v.reference_span){
        if(next){
            if(v.adjusted<=duration)return 0;
            --v.adjusted;
            v.trial_span=spider_wait_span(v.adjusted,2u);
            if(v.trial_span+1u!=v.reference_span)return 0;
            next=0u;
        }else next=1u;
    }
    *out=v;*carry=next;return 1;
}

static uint32_t spider_wait_word(const uint8_t *b){
    return (uint32_t)b[0]|((uint32_t)b[1]<<8);
}

/* Exact ordinary type1/class203 node with a single literal Wait
 * (0x4280), positive duration, and terminal marker0x4100.
 * Reproduce the original constructor's link/header scan and alignment
 * (4DEFC2..4DEFD4, 460330, 4603A0). Refuse extra commands, excessive
 * headers or nodes with invalid links; no byte-pattern scanning.
 * address_mod4 is the relocated node start modulo four. */
static int spider_wait_single_node(const uint8_t *b,size_t size,
    unsigned address_mod4,uint32_t node_count,size_t *command,uint32_t *duration){
    size_t i,p,n;
    uint32_t d;
    if(size<32u || size>512u || (address_mod4!=0u && address_mod4!=2u) ||
       node_count<2u || node_count>8192u ||
       spider_wait_word(b)!=1u || spider_wait_word(b+2)!=203u)return 0;
    n=spider_wait_word(b+6);
    if(n>(size-8u)/2u)return 0;
    for(i=0;i<n;++i)if(spider_wait_word(b+8u+2u*i)>=node_count)return 0;
    p=8u+2u*n;
    for(i=0;i<32u && p+i<size && b[p+i]!=0xffu;++i){}
    if(i==32u || p+i>=size)return 0;
    p=((p+i+address_mod4+4u)&~(size_t)3u)-address_mod4;
    if(p>size || size-p!=24u)return 0;
    p+=18u;
    if(spider_wait_word(b+p)!=0x4280u ||
       spider_wait_word(b+p+4u)!=0x4100u)return 0;
    d=spider_wait_word(b+p+2u);
    if(!d)return 0;
    *command=p;*duration=d;return 1;
}
#endif
