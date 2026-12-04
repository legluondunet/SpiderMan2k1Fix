#ifndef SPIDER_SAVESTATE_CAPTURE_H
#define SPIDER_SAVESTATE_CAPTURE_H
#include "savestate_arena.h"
/* #192 same-process arena capture only. No restoration: external
 * resources and a safe simulation boundary must be established first.
 * Private heap bytes are never written to disk or logged. */
/* Retail native globals outside the arena. All ranges are verified
 * against the SHA-gated PE: TRG reset at 0x4de840, pending queue writes
 * at 0x4de94b/0x4de953, RNG at 0x4e5d80/0x4e5da0.
 * Opaque pointers are retained as evidence, never dereferenced/restored. */
typedef struct SpiderStateGlobals {
    uint32_t trigger_hash[256];
    uint32_t pending[32];
    uint32_t command_head,restart,rng[3];
} SpiderStateGlobals;
typedef struct SpiderStateClock {
    uint32_t ticks[3];
    BYTE callback_active;
} SpiderStateClock;
static int spider_state_globals(SpiderStateGlobals *g){
    memset(g,0,sizeof(*g));
    return fps_timing_read(0x6b4214u,g->trigger_hash,sizeof(g->trigger_hash)) &&
        fps_timing_read(0x6b4688u,g->pending,sizeof(g->pending)) &&
        fps_timing_read(0x6b4708u,&g->command_head,4) &&
        fps_timing_read(0x55804cu,&g->restart,4) &&
        fps_timing_read(0x6b4b90u,g->rng,8) &&
        fps_timing_read(0x6b4c7cu,&g->rng[2],4);
}
static int spider_state_clock(SpiderStateClock *c){
    BYTE before=0;
    memset(c,0,sizeof(*c));
    if(!fps_timing_read(0x6b4cb8u,&before,1) ||
       !fps_timing_read(0x6b4ca0u,c->ticks,sizeof(c->ticks)) ||
       !fps_timing_read(0x6b4cb8u,&c->callback_active,1))return 0;
    c->callback_active|=before;
    return 1;
}
/* Observation generation only: a reload reusing the same address
 * between observed Flips may escape detection. NOT a lifetime token. */
static uint32_t spider_state_epoch,spider_state_last_trg;
static char spider_state_last_level[9];
static void spider_state_observe_world(const SpiderFPSTimingSample *s){
    if(spider_state_last_trg!=s->resource ||
       strcmp(spider_state_last_level,s->name)){
        ++spider_state_epoch;
        spider_state_last_trg=s->resource;
        memcpy(spider_state_last_level,s->name,sizeof(spider_state_last_level));
    }
}

typedef struct SpiderStateCapture {
    SpiderStateMeta meta;
    SpiderStateGlobals globals;
    SpiderStateClock clock_before,clock_after;
    uint32_t observed_epoch,globals_hash;
    BYTE *data;
    uint32_t bytes,hash;
    long flip;
} SpiderStateCapture;
static SpiderStateCapture spider_state_capture;
static int spider_state_meta(SpiderStateMeta *m){
    static const uintptr_t roots[]={
        0x6a9038u,0x56f3b8u,0x56e990u,0x56e994u,0x60daacu,
        0x56e89cu,0x60fb94u,0x56efe4u,0x60dab4u,0x60dab8u,0x6b55a0u};
    unsigned i;
    memset(m,0,sizeof(*m));
    if(!fps_timing_read(0x60d214u,m->bounds,sizeof(m->bounds)) ||
       !fps_timing_read(0x60d118u,m->free_head,sizeof(m->free_head)) ||
       !fps_timing_read(0x60d204u,m->used,sizeof(m->used)) ||
       !fps_timing_read(0x60d22cu,&m->allocator_id,4) ||
       !fps_timing_read(0x6b4668u,m->trg,sizeof(m->trg)) ||
       !fps_timing_read(0x60cfa4u,&m->mode,4))return 0;
    for(i=0;i<sizeof(roots)/sizeof(roots[0]);++i)
        if(!fps_timing_read(roots[i],&m->roots[i],4))return 0;
    return m->mode==0 && m->trg[0] && spider_state_bounds(m) &&
        m->roots[0]>=m->bounds[2] && m->roots[0]<m->bounds[3];
}
static void spider_state_probe(const SpiderFPSTimingSample *s,int eligible){
    static unsigned armed;
    unsigned held=0,edges,free_count[2];
    SpiderStateMeta before,after;
    SpiderStateGlobals globals_before,globals_after;
    SpiderStateClock clock_before,clock_after;
    BYTE *candidate;
    uint32_t bytes;
    char line[512];
    spider_state_observe_world(s);
    if(!eligible){armed=0;return;}
    if(GetAsyncKeyState(VK_F3)&0x8000)held|=1u;
    if(GetAsyncKeyState(VK_F4)&0x8000)held|=2u;
    edges=held&armed;armed=(~held)&3u;
    if(!edges)return;
    if(!spider_state_meta(&before) || !spider_state_globals(&globals_before)){
        fps_timing_log("SAVESTATE-CAPTURE: refused invalid arena or engine context; previous capture retained");
        return;
    }
    if(edges&1u){
        bytes=before.bounds[3]-before.bounds[0];
        candidate=(BYTE*)HeapAlloc(GetProcessHeap(),0,bytes);
        if(!candidate){fps_timing_log("SAVESTATE-CAPTURE: allocation failed; previous capture retained");return;}
        if(!spider_state_clock(&clock_before) ||
           !fps_timing_read(before.bounds[0],candidate,bytes) ||
           !spider_state_clock(&clock_after) ||
           !spider_state_globals(&globals_after) ||
           memcmp(&globals_before,&globals_after,sizeof(globals_before)) ||
           !spider_state_meta(&after) || memcmp(&before,&after,sizeof(before)) ||
           !spider_state_free_lists(&before,candidate,bytes,free_count)){
            HeapFree(GetProcessHeap(),0,candidate);
            fps_timing_log("SAVESTATE-CAPTURE: refused unstable metadata or invalid free list; previous capture retained");
            return;
        }
        if(spider_state_capture.data)HeapFree(GetProcessHeap(),0,spider_state_capture.data);
        spider_state_capture.meta=before;
        spider_state_capture.globals=globals_before;
        spider_state_capture.clock_before=clock_before;
        spider_state_capture.clock_after=clock_after;
        spider_state_capture.observed_epoch=spider_state_epoch;
        spider_state_capture.globals_hash=spider_state_hash((const BYTE*)&globals_before,sizeof(globals_before));
        spider_state_capture.data=candidate;
        spider_state_capture.bytes=bytes;
        spider_state_capture.hash=spider_state_hash(candidate,bytes);
        spider_state_capture.flip=s->flip;
        snprintf(line,sizeof(line),"SAVESTATE-CAPTURE: flip=%ld bytes=%u free_blocks=%u,%u integrity=%08lX; arena captured in RAM; NOT restorable yet",
            s->flip,(unsigned)bytes,free_count[0],free_count[1],(unsigned long)spider_state_capture.hash);
        fps_timing_log(line);
        snprintf(line,sizeof(line),"SAVESTATE-GLOBALS: flip=%ld bytes=%u observed_epoch=%u integrity=%08lX clock_delta=%u,%u,%u callback_seen=%u; not atomic",
            s->flip,(unsigned)sizeof(globals_before),(unsigned)spider_state_epoch,
            (unsigned long)spider_state_capture.globals_hash,
            (unsigned)(clock_after.ticks[0]-clock_before.ticks[0]),
            (unsigned)(clock_after.ticks[1]-clock_before.ticks[1]),
            (unsigned)(clock_after.ticks[2]-clock_before.ticks[2]),
            (unsigned)(clock_before.callback_active|clock_after.callback_active));
        fps_timing_log(line);
    }
    if(edges&2u){
        if(!spider_state_capture.data){fps_timing_log("SAVESTATE-CAPTURE: no capture; no restore");return;}
        snprintf(line,sizeof(line),"SAVESTATE-COMPARE: flip=%ld captured_flip=%ld arena_same=%d roots_same=%d allocator_id_same=%d trg_same=%d integrity_ok=%d; no restore",
            s->flip,spider_state_capture.flip,
            !memcmp(before.bounds,spider_state_capture.meta.bounds,sizeof(before.bounds)),
            !memcmp(before.roots,spider_state_capture.meta.roots,sizeof(before.roots)),
            before.allocator_id==spider_state_capture.meta.allocator_id,
            !memcmp(before.trg,spider_state_capture.meta.trg,sizeof(before.trg)),
            spider_state_hash(spider_state_capture.data,spider_state_capture.bytes)==spider_state_capture.hash);
        fps_timing_log(line);
        snprintf(line,sizeof(line),"SAVESTATE-GLOBAL-COMPARE: flip=%ld captured_flip=%ld observed_epoch_same=%d trigger_hash_same=%d pending_same=%d command_head_same=%d restart_same=%d rng_same=%d globals_integrity_ok=%d; no restore",
            s->flip,spider_state_capture.flip,
            spider_state_epoch==spider_state_capture.observed_epoch,
            !memcmp(globals_before.trigger_hash,spider_state_capture.globals.trigger_hash,sizeof(globals_before.trigger_hash)),
            !memcmp(globals_before.pending,spider_state_capture.globals.pending,sizeof(globals_before.pending)),
            globals_before.command_head==spider_state_capture.globals.command_head,
            globals_before.restart==spider_state_capture.globals.restart,
            !memcmp(globals_before.rng,spider_state_capture.globals.rng,sizeof(globals_before.rng)),
            spider_state_hash((const BYTE*)&spider_state_capture.globals,sizeof(spider_state_capture.globals))==spider_state_capture.globals_hash);
        fps_timing_log(line);
    }
}
#endif
