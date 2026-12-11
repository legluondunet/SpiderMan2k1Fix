#ifndef SPIDER_SCRIPT_CADENCE_MODEL_H
#define SPIDER_SCRIPT_CADENCE_MODEL_H
#include <stdint.h>
/* Detached, render-independent timing primitives. No native calls or
 * global/game writes. Quantum is a research input, not a chosen game
 * policy. A caller must own explicit lifecycle, pause and reset events.
 * Do not replay an entire native update for each reported logical step. */
typedef struct SpiderScriptCadence {
    uint64_t wall,logical;
    uint32_t previous,epoch,quantum;
    unsigned valid,paused;
} SpiderScriptCadence;

static int spider_cadence_start(SpiderScriptCadence *c,uint32_t tick,
    uint32_t epoch,uint32_t quantum){
    SpiderScriptCadence v={0};
    if(!epoch || quantum<1u || quantum>6u)return 0;
    v.previous=tick;v.epoch=epoch;v.quantum=quantum;v.valid=1;
    *c=v;return 1;
}

/* Return -1 for a refused discontinuity, 0 for no complete step, or
 * number of complete logical steps. Never silently clamp elapsed time
 * or replay a long stall. Invalidated state needs a new epoch. Native
 * tick subtraction is modular; no assumption that a backward jump
 * of small magnitude means a legitimate wrap. Caller owns epoch. */
static int spider_cadence_advance(SpiderScriptCadence *c,uint32_t tick,
    uint32_t epoch,int paused){
    uint32_t delta;
    uint64_t next,steps;
    if(!c->valid || c->epoch!=epoch || c->quantum<1u || c->quantum>6u){
        c->valid=0;return -1;
    }
    if(paused || c->paused){
        /* Explicit pause/resume boundaries discard unsampled paused
         * time, retain existing fractional logical-step remainder. */
        c->previous=tick;c->paused=paused!=0;return 0;
    }
    delta=tick-c->previous;
    if(delta>6u || c->wall>UINT64_MAX-delta || c->logical>c->wall ||
       c->wall-c->logical>=c->quantum){
        c->valid=0;return -1;
    }
    next=c->wall+delta;
    steps=(next-c->logical)/c->quantum;
    c->logical+=steps*c->quantum;
    c->wall=next;c->previous=tick;
    return (int)steps;
}

typedef struct SpiderScriptDeadline {
    uint64_t activation,zero_active,completion,next_activation;
    uint32_t epoch;
} SpiderScriptDeadline;

/* Observed simple terminal-wait stages, including native first delta2.
 * This is a fixed-cadence hypothesis for the class203 wait primitive,
 * not semantics for all trigger opcodes. Schedule from the predecessor's
 * logical deadline, not its late render observation, to avoid drift.
 * No object references are retained. Output unchanged on refusal. */
static int spider_cadence_terminal_wait(const SpiderScriptCadence *c,
    uint64_t activation,uint32_t duration,SpiderScriptDeadline *out){
    SpiderScriptDeadline v={0};
    uint64_t steps,span,q=c->quantum;
    if(!c->valid || !c->epoch || q<1u || q>6u ||
       !duration || duration>65535u || activation%q)return 0;
    steps=1u+(duration>2u?(duration-2u+q-1u)/q:0u);
    span=(steps+2u)*q;
    if(activation>UINT64_MAX-span)return 0;
    v.epoch=c->epoch;v.activation=activation;
    v.zero_active=activation+steps*q;
    v.completion=v.zero_active+q;
    v.next_activation=v.completion+q;
    *out=v;return 1;
}

/* Pure readiness query; caller must ensure once-only event consumption
 * and native ownership. A paused or invalid epoch cannot deliver. */
static int spider_cadence_due(const SpiderScriptCadence *c,
    const SpiderScriptDeadline *d){
    return c->valid && !c->paused && d->epoch==c->epoch &&
        c->logical>=d->completion;
}
#endif
