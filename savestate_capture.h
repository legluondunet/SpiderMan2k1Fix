#ifndef SPIDER_SAVESTATE_CAPTURE_H
#define SPIDER_SAVESTATE_CAPTURE_H
#include "savestate_venom_lifecycle.h"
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
    uint32_t ticks[3],timer_info[4],native_paused;
    BYTE phase[8],increment[8],callback_active;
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
       !fps_timing_read(0xadb498u,c->timer_info,sizeof(c->timer_info)) ||
       !fps_timing_read(0xadb440u,c->phase,sizeof(c->phase)) ||
       !fps_timing_read(0xadb4d0u,c->increment,sizeof(c->increment)) ||
       !fps_timing_read(0xadb4d8u,&c->native_paused,4) ||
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
    LONG cleanup_epoch;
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
       !fps_timing_read(0x60cfa4u,&m->mode,4) ||
       !fps_timing_read(0x56ea74u,&m->web_texture_slot4,4) ||
       !fps_timing_read(0x56ea50u,&m->graphics_roots[0],4) ||
       !fps_timing_read(0x56e9d8u,&m->graphics_roots[1],4) ||
       !fps_timing_read(0x56eb48u,&m->graphics_count,4) ||
       !fps_timing_read(0x60f768u,&m->op15_pulse,4) ||
       !fps_timing_read(0x60f77cu,&m->op15_pulse_enabled,1))return 0;
    for(i=0;i<sizeof(roots)/sizeof(roots[0]);++i)
        if(!fps_timing_read(roots[i],&m->roots[i],4))return 0;
    return m->mode==0 && m->trg[0] && spider_state_bounds(m) &&
        m->roots[0]>=m->bounds[2] && m->roots[0]<m->bounds[3];
}
/* These counters belong to the diagnostic DLL, not the game.
 * The cleanup epoch covers the authenticated cleanup call site only.
 * It is NOT a complete external-resource lifetime tracker. */
static volatile LONG spider_state_cleanup_epoch;
static DWORD spider_state_owner;
static unsigned spider_state_request;
static LONG spider_state_request_epoch;
static SpiderFPSTimingSample spider_state_request_sample;
static int spider_state_hooks_attempted,spider_state_hooks_active;

/* Copy both arena and associated metadata with optional exclusion of the
 * native multimedia callback. Heap allocation, logging, hashing, free-list
 * walks and all private restore work remain outside the lease. A lease is
 * not proof that other external resource workers are quiescent. */
static int spider_state_take_image(SpiderStateMeta before,SpiderStateGlobals globals_before,
                                  BYTE *candidate,uint32_t bytes,LONG cleanup_epoch,
                                  SpiderStateClock *out_before,SpiderStateClock *out_after){
    SpiderStateMeta after;
    SpiderStateGlobals globals_after;
    SpiderStateClock clock_before={0},clock_after={0};
    int leased=0,ok,clock_equal,release_ok=1;
    DWORD began=GetTickCount();
    char line[256];
    if(spider_state_timer_requested){
        if(!spider_state_timer_ready()){
            fps_timing_log("SAVESTATE-TIMER: lease unavailable; copy refused");
            return 0;
        }
        if(!spider_timer_capture_begin(&spider_state_timer_gate)){
            fps_timing_log("SAVESTATE-TIMER: callback active; copy refused; previous capture retained");
            return 0;
        }
        leased=1;
    }
    ok=spider_state_meta(&after) && !memcmp(&before,&after,sizeof(before)) &&
        spider_state_globals(&globals_after) &&
        !memcmp(&globals_before,&globals_after,sizeof(globals_before)) &&
        spider_state_clock(&clock_before) &&
        fps_timing_read(before.bounds[0],candidate,bytes) &&
        spider_state_clock(&clock_after) &&
        spider_state_globals(&globals_after) &&
        !memcmp(&globals_before,&globals_after,sizeof(globals_before)) &&
        spider_state_meta(&after) && !memcmp(&before,&after,sizeof(before)) &&
        cleanup_epoch==InterlockedCompareExchange(&spider_state_cleanup_epoch,0,0);
    clock_equal=ok && !memcmp(&clock_before,&clock_after,sizeof(clock_before)) &&
        !clock_before.callback_active && !clock_after.callback_active;
    if(leased)release_ok=spider_timer_capture_end(&spider_state_timer_gate);
    if(leased && (!clock_equal || !release_ok))ok=0;
    *out_before=clock_before;*out_after=clock_after;
    snprintf(line,sizeof(line),"SAVESTATE-TIMER: lease=%d clock_equal=%d copy_ok=%d elapsed_ms=%lu callbacks_entered=%u callbacks_omitted_total=%u; other workers not excluded",
        leased,clock_equal,ok,(unsigned long)(GetTickCount()-began),
        (unsigned)spider_timer_load(&spider_state_timer_gate.entered),
        (unsigned)spider_timer_load(&spider_state_timer_gate.skipped));
    fps_timing_log(line);
    return ok;
}

static void spider_state_execute(const SpiderFPSTimingSample *s,unsigned edges,LONG cleanup_epoch){
    unsigned free_count[2];
    SpiderStateInventory inv;
    SpiderStateDiff diff;
    SpiderStateMeta before;
    SpiderStateGlobals globals_before;
    SpiderStateClock clock_before,clock_after;
    BYTE *candidate;
    uint32_t bytes;
    char line[512];
    if(!spider_state_meta(&before) || !spider_state_globals(&globals_before)){
        fps_timing_log("SAVESTATE-CAPTURE: refused invalid arena or engine context; previous capture retained");
        return;
    }
    if(edges&1u){
        bytes=before.bounds[3]-before.bounds[0];
        candidate=(BYTE*)HeapAlloc(GetProcessHeap(),0,bytes);
        if(!candidate){fps_timing_log("SAVESTATE-CAPTURE: allocation failed; previous capture retained");return;}
        if(!spider_state_take_image(before,globals_before,candidate,bytes,cleanup_epoch,&clock_before,&clock_after) ||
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
        spider_state_capture.cleanup_epoch=cleanup_epoch;
        spider_state_capture.globals_hash=spider_state_hash((const BYTE*)&globals_before,sizeof(globals_before));
        spider_state_capture.data=candidate;
        spider_state_capture.bytes=bytes;
        spider_state_capture.hash=spider_state_hash(candidate,bytes);
        spider_state_capture.flip=s->flip;
        snprintf(line,sizeof(line),"SAVESTATE-CAPTURE: flip=%ld bytes=%u free_blocks=%u,%u integrity=%08lX; arena captured in RAM; NOT restorable yet",
            s->flip,(unsigned)bytes,free_count[0],free_count[1],(unsigned long)spider_state_capture.hash);
        fps_timing_log(line);
        if(spider_state_inventory(&before,candidate,bytes,&inv)){
            snprintf(line,sizeof(line),"SAVESTATE-INVENTORY: flip=%ld allocated=%u allocated_bytes=%u free_blocks=%u,%u; private image validated",
                s->flip,inv.allocated,(unsigned)inv.allocated_bytes,inv.free_blocks[0],inv.free_blocks[1]);
            fps_timing_log(line);
        }else fps_timing_log("SAVESTATE-INVENTORY: physical walk refused; capture retained for diagnosis only");
        snprintf(line,sizeof(line),"SAVESTATE-GLOBALS: flip=%ld bytes=%u observed_epoch=%u cleanup_epoch=%ld integrity=%08lX clock_delta=%u,%u,%u callback_seen=%u; not atomic across all workers",
            s->flip,(unsigned)sizeof(globals_before),(unsigned)spider_state_epoch,(long)cleanup_epoch,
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
        snprintf(line,sizeof(line),"SAVESTATE-GLOBAL-COMPARE: flip=%ld captured_flip=%ld observed_epoch_same=%d cleanup_epoch_same=%d trigger_hash_same=%d pending_same=%d command_head_same=%d restart_same=%d rng_same=%d globals_integrity_ok=%d; no restore",
            s->flip,spider_state_capture.flip,
            spider_state_epoch==spider_state_capture.observed_epoch,
            cleanup_epoch==spider_state_capture.cleanup_epoch,
            !memcmp(globals_before.trigger_hash,spider_state_capture.globals.trigger_hash,sizeof(globals_before.trigger_hash)),
            !memcmp(globals_before.pending,spider_state_capture.globals.pending,sizeof(globals_before.pending)),
            globals_before.command_head==spider_state_capture.globals.command_head,
            globals_before.restart==spider_state_capture.globals.restart,
            !memcmp(globals_before.rng,spider_state_capture.globals.rng,sizeof(globals_before.rng)),
            spider_state_hash((const BYTE*)&spider_state_capture.globals,sizeof(spider_state_capture.globals))==spider_state_capture.globals_hash);
        fps_timing_log(line);
        /* Never infer allocation identity across a native cleanup. */
        if(cleanup_epoch!=spider_state_capture.cleanup_epoch ||
           spider_state_epoch!=spider_state_capture.observed_epoch ||
           memcmp(before.bounds,spider_state_capture.meta.bounds,sizeof(before.bounds))){
            fps_timing_log("SAVESTATE-DIFF: skipped across world lifetime or arena change; no restore");
            return;
        }
        bytes=before.bounds[3]-before.bounds[0];
        candidate=(BYTE*)HeapAlloc(GetProcessHeap(),0,bytes);
        if(!candidate){fps_timing_log("SAVESTATE-DIFF: allocation failed");return;}
        if(!spider_state_take_image(before,globals_before,candidate,bytes,cleanup_epoch,&clock_before,&clock_after) ||
           spider_state_hash(spider_state_capture.data,spider_state_capture.bytes)!=spider_state_capture.hash ||
           !spider_state_diff(&spider_state_capture.meta,spider_state_capture.data,
                              &before,candidate,bytes,&diff)){
            fps_timing_log("SAVESTATE-DIFF: unstable metadata, invalid inventory or integrity failure; no restore");
        }else{
            snprintf(line,sizeof(line),"SAVESTATE-DIFF: flip=%ld retained=%u changed_payload=%u resized_or_reused=%u removed=%u added=%u; candidates only, no restore",
                s->flip,diff.retained,diff.changed_payload,diff.resized_or_reused,diff.removed,diff.added);
            fps_timing_log(line);
            {
                SpiderStatePlayerPlan plan;
                SpiderStateActorPlan actors;
                SpiderStateVenomLogicalReport old_queue,new_queue;
                SpiderStateVenomLogicalResult old_queue_rc,new_queue_rc;
                SpiderVenomFadeReport old_fade,new_fade;
                SpiderVenomFadeResult old_fade_rc,new_fade_rc;
                SpiderVenomPathReport old_path,new_path;
                SpiderVenomPathResult old_path_rc,new_path_rc;
                SpiderVenomHelperReport old_helper,new_helper;
                SpiderVenomHelperResult old_helper_rc,new_helper_rc;
                SpiderStateAnimationReport old_anim,new_anim;
                SpiderStateAnimationResult old_anim_rc,new_anim_rc;
                SpiderVenomPhaseReport phase;
                SpiderVenomPhaseResult phase_rc;
                SpiderVenomComposite composite,current_composite;
                SpiderLifeReport lifecycle={0};
                SpiderVenomCompositeReport composite_report={0};
                SpiderScalarTrial scalar_trial={0};
                SpiderUnifiedTrial unified;
                int composite_ok=0,life_ok=0,scalar_ok=0;
                SpiderVenomCompositeResult composite_rc;
                SpiderGeometryReport old_geo,new_geo;
                SpiderSegmentPreview old_segments,new_segments;
                int old_segments_ok,new_segments_ok;
                SpiderActorPreflight actor_report;
                SpiderBodyListsReport body_lists;
                int old_geo_ok,new_geo_ok;
                unsigned changed_fields=0,commands=0,command_timers=0;
                SpiderStateVenomResult mission_result=SPIDER_VENOM_ACTOR;
                int group_ok=0;
                /* Inspect the complete saved and current command queues
                 * even if the actor-group plan is later refused. Both
                 * arenas already passed the same-epoch diff validation.
                 * The detached preview never touches native links. */
                spider_body_lists_report(&spider_state_capture.meta,spider_state_capture.data,
                    &before,candidate,bytes,&body_lists);
                snprintf(line,sizeof(line),"SAVESTATE-BODY-LISTS: flip=%ld saved_ok=%u current_ok=%u alias=%u,%u compared=%u camera=%u,%u,%u,%u,%u,%u baddy=%u,%u,%u,%u,%u,%u; inventory only",
                    s->flip,body_lists.saved_ok,body_lists.current_ok,
                    body_lists.saved_alias,body_lists.current_alias,body_lists.compared,
                    body_lists.lists[0].saved,body_lists.lists[0].current,body_lists.lists[0].retained,
                    body_lists.lists[0].removed,body_lists.lists[0].added,body_lists.lists[0].reordered,
                    body_lists.lists[1].saved,body_lists.lists[1].current,body_lists.lists[1].retained,
                    body_lists.lists[1].removed,body_lists.lists[1].added,body_lists.lists[1].reordered);
                fps_timing_log(line);
                snprintf(line,sizeof(line),"SAVESTATE-BODY-TOPOLOGY: flip=%ld compared=%u ok=%u membership_blocked=%u moves=%u,%u; detached slots only, NO live restore",
                    s->flip,body_lists.compared,body_lists.topology_ok,body_lists.topology_blocked,
                    body_lists.topology_moves[0],body_lists.topology_moves[1]);
                fps_timing_log(line);
                old_queue_rc=spider_state_venom_preview(&spider_state_capture.meta,
                    spider_state_capture.data,bytes,&old_queue);
                new_queue_rc=spider_state_venom_preview(&before,candidate,bytes,&new_queue);
                snprintf(line,sizeof(line),"SAVESTATE-VENOM-QUEUE: flip=%ld saved_result=%u saved_count=%u saved_opcodes=%04X saved_rebuilt=%u current_result=%u current_count=%u current_opcodes=%04X current_rebuilt=%u; detached preview only",
                    s->flip,(unsigned)old_queue_rc,old_queue.count,(unsigned)old_queue.opcode_mask,old_queue.rebuilt,
                    (unsigned)new_queue_rc,new_queue.count,(unsigned)new_queue.opcode_mask,new_queue.rebuilt);
                fps_timing_log(line);
                snprintf(line,sizeof(line),"SAVESTATE-VENOM-WAIT: flip=%ld saved_first_last=%u,%u waits=%u flag=%u current_first_last=%u,%u waits=%u flag=%u; opcode14 completion model separate",
                    s->flip,old_queue.first_opcode,old_queue.last_opcode,old_queue.wait_count,old_queue.wait_flag,
                    new_queue.first_opcode,new_queue.last_opcode,new_queue.wait_count,new_queue.wait_flag);
                fps_timing_log(line);
                /* Only examine opcode15 when the existing queue inventory
                 * reports it. Both inputs are private arena copies. */
                if((old_queue.opcode_mask|new_queue.opcode_mask)&(1u<<15)){
                    SpiderVenomOp15Observation op15_saved={0},op15_current={0};
                    int saved_ok=spider_venom_op15_observe(&spider_state_capture.meta,
                        spider_state_capture.data,bytes,&op15_saved);
                    int current_ok=spider_venom_op15_observe(&before,candidate,bytes,&op15_current);
                    snprintf(line,sizeof(line),"SAVESTATE-VENOM-OP15: flip=%ld saved=%d cursor=%u elapsed=%u state=%u,%u flags=%08X anim=%u,%u,%u path_helper=%u,%u current=%d cursor=%u elapsed=%u state=%u,%u flags=%08X anim=%u,%u,%u path_helper=%u,%u; observation only",
                        s->flip,saved_ok,op15_saved.phase.cursor,op15_saved.phase.elapsed,
                        op15_saved.phase.state,op15_saved.phase.substate,(unsigned)op15_saved.flags218,
                        op15_saved.animation.animation,op15_saved.animation.frame,op15_saved.animation.finished,
                        op15_saved.phase.path,op15_saved.phase.helper,
                        current_ok,op15_current.phase.cursor,op15_current.phase.elapsed,
                        op15_current.phase.state,op15_current.phase.substate,(unsigned)op15_current.flags218,
                        op15_current.animation.animation,op15_current.animation.frame,op15_current.animation.finished,
                        op15_current.phase.path,op15_current.phase.helper);
                    fps_timing_log(line);
                    {
                        SpiderOp15Step a={0},b={0};
                        int x=saved_ok && spider_op15_step(&op15_saved,&a);
                        int y=current_ok && spider_op15_step(&op15_current,&b);
                        snprintf(line,sizeof(line),"SAVESTATE-OP15-HANDLER: flip=%ld saved=%d flags44=%04X complete=%u restart_anim=%u enabled_next=%u pulse=%u,%u current=%d flags44=%04X complete=%u restart_anim=%u enabled_next=%u pulse=%u,%u; detached single-command decision",
                            s->flip,x,(unsigned)op15_saved.event_flags44,a.complete,a.restart_animation,a.next_enabled,
                            op15_saved.pulse,a.next_pulse,y,(unsigned)op15_current.event_flags44,b.complete,b.restart_animation,b.next_enabled,
                            op15_current.pulse,b.next_pulse);
                        fps_timing_log(line);
                    }
                    {
                        const SpiderSignalReport *reports[2]={&op15_saved.signal,&op15_current.signal};
                        unsigned k;
                        for(k=0;k<2u;++k){
                            const SpiderSignalReport *r=reports[k];
                            if(!(k?current_ok:saved_ok))continue;
                            snprintf(line,sizeof(line),"SAVESTATE-OP15-SIGNAL: flip=%ld side=%s node=%u type=%u valid=%u eligible=%u decoded=%u malformed=%u unknown=%u incoming=%u first=%u,%u,%u,%u,%u,%u,%u,%u; structural candidates only, 65535=none",
                                s->flip,k?"current":"saved",r->node,r->node_type,r->valid,r->eligible,
                                r->decoded,r->malformed,r->unknown,r->incoming,
                                r->sources[0],r->sources[1],r->sources[2],r->sources[3],
                                r->sources[4],r->sources[5],r->sources[6],r->sources[7]);
                            fps_timing_log(line);
                        }
                    }
                }
                old_fade_rc=spider_fade_preview(&spider_state_capture.meta,
                    spider_state_capture.data,bytes,&old_fade);
                new_fade_rc=spider_fade_preview(&before,candidate,bytes,&new_fade);
                snprintf(line,sizeof(line),"SAVESTATE-VENOM-FADE: flip=%ld saved=%u waits=%u bit=%u other=%u delta=%u counters=%u,%u,%u next=%u,%u,%u,%u steps=%u ticks=%u current=%u waits=%u bit=%u other=%u delta=%u counters=%u,%u,%u next=%u,%u,%u,%u steps=%u ticks=%u; fixed-delta model only",
                    s->flip,(unsigned)old_fade_rc,old_fade.waits,old_fade.waiting,old_fade.other_wait,old_fade.delta,old_fade.hold,old_fade.brightness,old_fade.shade,
                    old_fade.next_waiting,old_fade.next_hold,old_fade.next_brightness,old_fade.next_shade,old_fade.steps,old_fade.ticks,
                    (unsigned)new_fade_rc,new_fade.waits,new_fade.waiting,new_fade.other_wait,new_fade.delta,new_fade.hold,new_fade.brightness,new_fade.shade,
                    new_fade.next_waiting,new_fade.next_hold,new_fade.next_brightness,new_fade.next_shade,new_fade.steps,new_fade.ticks);
                fps_timing_log(line);
                old_path_rc=spider_venom_path_preview(&spider_state_capture.meta,
                    spider_state_capture.data,bytes,&old_path);
                new_path_rc=spider_venom_path_preview(&before,candidate,bytes,&new_path);
                snprintf(line,sizeof(line),"SAVESTATE-VENOM-PATH: flip=%ld saved=%u op=%u points=%u index=%u finished=%u cursor_offset=%u anim=%u frame=%u helper=%u rebuilt=%u current=%u op=%u points=%u index=%u finished=%u cursor_offset=%u anim=%u frame=%u helper=%u rebuilt=%u; detached only",
                    s->flip,(unsigned)old_path_rc,old_path.opcode,old_path.points,old_path.index,old_path.finished,old_path.script_offset,old_path.anim,old_path.frame,old_path.helper_present,old_path.rebuilt,
                    (unsigned)new_path_rc,new_path.opcode,new_path.points,new_path.index,new_path.finished,new_path.script_offset,new_path.anim,new_path.frame,new_path.helper_present,new_path.rebuilt);
                fps_timing_log(line);
                if(spider_state_timer_requested &&
                   !memcmp(&spider_state_capture.clock_before,&spider_state_capture.clock_after,sizeof(SpiderStateClock)) &&
                   !memcmp(&clock_before,&clock_after,sizeof(SpiderStateClock))){
                    /* V35: one validated helper snapshot per side for the
                     * helper/identity/geometry/segment diagnostics. The
                     * independent composite plan still validates its own
                     * inputs; nothing is cached across F4 or mutations. */
                    SpiderVenomHelperState old_helper_state,new_helper_state;
                    SpiderVenomSegment detached_segments[SPIDER_VENOM_WEB_MAX];
                    DWORD helper_began=GetTickCount();
                    old_helper_rc=spider_venom_helper_preview(&spider_state_capture.meta,
                        spider_state_capture.data,bytes,spider_state_capture.clock_before.ticks[2],clock_before.ticks[2],&old_helper,&old_helper_state);
                    new_helper_rc=spider_venom_helper_preview(&before,candidate,bytes,
                        clock_before.ticks[2],clock_before.ticks[2],&new_helper,&new_helper_state);
                    snprintf(line,sizeof(line),"SAVESTATE-VENOM-HELPER: flip=%ld saved=%u phase=%u age=%u points=%u blocks=%u stamp_preview=%u current=%u phase=%u age=%u points=%u blocks=%u stamp_preview=%u; dependency inventory only",
                        s->flip,(unsigned)old_helper_rc,old_helper.phase,old_helper.age,old_helper.points,old_helper.blocks,old_helper.stamp_preview,
                        (unsigned)new_helper_rc,new_helper.phase,new_helper.age,new_helper.points,new_helper.blocks,new_helper.stamp_preview);
                    fps_timing_log(line);
                    {
                        SpiderHelperIdentityReport identity={0};
                        if(old_helper_rc==SPIDER_HELPER_OK && new_helper_rc==SPIDER_HELPER_OK)
                            spider_helper_identity_compare(&spider_state_capture.meta,&old_helper,&before,&new_helper,&identity);
                        snprintf(line,sizeof(line),"SAVESTATE-VENOM-EFFECT-IDENTITY: flip=%ld compared=%u deps=%02X core_same=%02X core_reused=%02X effects=%u,%u retained=%u removed=%u added=%u reused=%u index_changed=%u cross_role=%u; allocation candidates only",
                            s->flip,identity.compared,(unsigned)identity.dependency_same,
                            (unsigned)identity.core_same,(unsigned)identity.core_reused,
                            identity.effects_saved,identity.effects_current,identity.effects_retained,
                            identity.effects_removed,identity.effects_added,identity.effects_reused,
                            identity.effects_reordered,identity.cross_role);
                        fps_timing_log(line);
                    }
                    memset(&old_geo,0,sizeof(old_geo));memset(&new_geo,0,sizeof(new_geo));
                    {
                        SpiderGraphicsReport a={0},b={0};
                        /* Skip global list scans in phases with no validated
                         * helper on either side. Read-only private images. */
                        if(old_helper_rc==SPIDER_HELPER_OK || new_helper_rc==SPIDER_HELPER_OK){
                            spider_graphics_report(&spider_state_capture.meta,spider_state_capture.data,
                                bytes,&old_helper,old_helper_rc==SPIDER_HELPER_OK,&a);
                            spider_graphics_report(&before,candidate,bytes,&new_helper,
                                new_helper_rc==SPIDER_HELPER_OK,&b);
                            snprintf(line,sizeof(line),"SAVESTATE-GRAPHICS-LISTS: flip=%ld saved=%u alias=%u count_ok=%u list=%u,%u global=%u helper=%u effects=%u/%u strip=%u current=%u alias=%u count_ok=%u list=%u,%u global=%u helper=%u effects=%u/%u strip=%u; authenticated links, inventory only",
                                s->flip,a.valid_mask,a.alias,a.count_ok,a.flat_count,a.strip_count,spider_state_capture.meta.graphics_count,
                                a.helper_known,a.effects_found,a.effects_expected,a.strip_found,
                                b.valid_mask,b.alias,b.count_ok,b.flat_count,b.strip_count,before.graphics_count,
                                b.helper_known,b.effects_found,b.effects_expected,b.strip_found);
                            fps_timing_log(line);
                        }
                    }
                    old_geo_ok=old_helper_rc==SPIDER_HELPER_OK &&
                        spider_geometry_roundtrip(&old_helper_state,clock_before.ticks[2],&old_geo);
                    new_geo_ok=new_helper_rc==SPIDER_HELPER_OK &&
                        spider_geometry_roundtrip(&new_helper_state,clock_before.ticks[2],&new_geo);
                    snprintf(line,sizeof(line),"SAVESTATE-VENOM-GEOMETRY: flip=%ld saved_ok=%d bytes=%u points=%u strip=%u unresolved_effects=%u age=%u current_ok=%d bytes=%u points=%u strip=%u unresolved_effects=%u age=%u; geometry roundtrip only",
                        s->flip,old_geo_ok,old_geo.bytes,old_geo.points,old_geo.strip_points,old_geo.effect_slots,old_geo.rebased_age,
                        new_geo_ok,new_geo.bytes,new_geo.points,new_geo.strip_points,new_geo.effect_slots,new_geo.rebased_age);
                    fps_timing_log(line);
                    memset(&old_segments,0,sizeof(old_segments));memset(&new_segments,0,sizeof(new_segments));
                    old_segments_ok=old_helper_rc==SPIDER_HELPER_OK &&
                        spider_segments_build(&old_helper_state,spider_state_capture.clock_before.ticks[2],
                            clock_before.ticks[2],detached_segments,&old_segments);
                    new_segments_ok=new_helper_rc==SPIDER_HELPER_OK &&
                        spider_segments_build(&new_helper_state,clock_before.ticks[2],
                            clock_before.ticks[2],detached_segments,&new_segments);
                    snprintf(line,sizeof(line),"SAVESTATE-VENOM-SEGMENTS: flip=%ld saved_ok=%d count=%u wave=%u rebased=%u angles=%u,%u owned_tex=%u missing_tex=%u current_ok=%d count=%u wave=%u rebased=%u angles=%u,%u owned_tex=%u missing_tex=%u; scalar subset, resources unresolved",
                        s->flip,old_segments_ok,old_segments.count,old_segments.wave_enabled,old_segments.rebased,old_segments.first_angle,old_segments.last_angle,old_segments.owned_textures,old_segments.missing_textures,
                        new_segments_ok,new_segments.count,new_segments.wave_enabled,new_segments.rebased,new_segments.first_angle,new_segments.last_angle,new_segments.owned_textures,new_segments.missing_textures);
                    fps_timing_log(line);
                    snprintf(line,sizeof(line),"SAVESTATE-VENOM-TEXTURE: flip=%ld saved_slot4=%u/%u current_slot4=%u/%u table_nonnull=%u,%u table_equal=%u; shared identity comparison only",
                        s->flip,old_segments.shared_slot4,old_segments.count,new_segments.shared_slot4,new_segments.count,
                        spider_state_capture.meta.web_texture_slot4!=0u,before.web_texture_slot4!=0u,
                        spider_state_capture.meta.web_texture_slot4!=0u && spider_state_capture.meta.web_texture_slot4==before.web_texture_slot4);
                    fps_timing_log(line);
                    snprintf(line,sizeof(line),"SAVESTATE-HELPER-COST: flip=%ld decode_attempts=2 valid=%u,%u elapsed_ms=%lu; helper diagnostics only, includes logging, excludes composite",
                        s->flip,old_helper_rc==SPIDER_HELPER_OK,new_helper_rc==SPIDER_HELPER_OK,
                        (unsigned long)(GetTickCount()-helper_began));
                    fps_timing_log(line);
                }
                old_anim_rc=spider_animation_venom_preview(&spider_state_capture.meta,
                    spider_state_capture.data,bytes,&old_anim);
                new_anim_rc=spider_animation_venom_preview(&before,candidate,bytes,&new_anim);
                snprintf(line,sizeof(line),"SAVESTATE-VENOM-ANIM: flip=%ld saved=%u res=%u anim=%u frame=%u frac=%u len=%u end=%u mode=%u dir=%u done=%u speed=%u delta=%u next=%u,%u,%u current=%u res=%u anim=%u frame=%u frac=%u len=%u end=%u mode=%u dir=%u done=%u speed=%u delta=%u next=%u,%u,%u; detached step only",
                    s->flip,(unsigned)old_anim_rc,old_anim.saved.resource,old_anim.saved.animation,old_anim.saved.frame,old_anim.saved.fraction,old_anim.saved.length,old_anim.saved.end,old_anim.saved.mode,old_anim.saved.direction,old_anim.saved.finished,old_anim.saved.speed,old_anim.saved.delta,old_anim.next.frame,old_anim.next.fraction,old_anim.next.finished,
                    (unsigned)new_anim_rc,new_anim.saved.resource,new_anim.saved.animation,new_anim.saved.frame,new_anim.saved.fraction,new_anim.saved.length,new_anim.saved.end,new_anim.saved.mode,new_anim.saved.direction,new_anim.saved.finished,new_anim.saved.speed,new_anim.saved.delta,new_anim.next.frame,new_anim.next.fraction,new_anim.next.finished);
                fps_timing_log(line);
                phase_rc=spider_venom_phase_trial(&spider_state_capture.meta,
                    spider_state_capture.data,&before,candidate,bytes,&phase);
                snprintf(line,sizeof(line),"SAVESTATE-VENOM-PHASE: flip=%ld result=%u differences=%02X saved_status=%u current_status=%u cursor=%u,%u counts=%u,%u opcodes=%04X,%04X kinds=%u,%u detached=%u; subset only, NO live restore",
                    s->flip,(unsigned)phase_rc,(unsigned)phase.differences,phase.old_status,phase.new_status,
                    phase.old_cursor,phase.new_cursor,phase.old_count,phase.new_count,
                    (unsigned)phase.old_mask,(unsigned)phase.new_mask,phase.old_kind,phase.new_kind,phase.detached);
                fps_timing_log(line);
                if(spider_state_timer_requested &&
                   !memcmp(&spider_state_capture.clock_before,&spider_state_capture.clock_after,sizeof(SpiderStateClock)) &&
                   !memcmp(&clock_before,&clock_after,sizeof(SpiderStateClock))){
                    composite_rc=spider_composite_pair(&spider_state_capture.meta,spider_state_capture.data,
                        spider_state_capture.clock_before.ticks[2],&before,candidate,clock_before.ticks[2],bytes,
                        &composite,&current_composite,&composite_report);
                    snprintf(line,sizeof(line),"SAVESTATE-VENOM-COMPOSITE: flip=%ld result=%u status=%u,%u kinds=%u,%u points=%u,%u slot4=%u blockers=%02X detached=%u; NO live restore",
                        s->flip,(unsigned)composite_rc,composite_report.saved_status,composite_report.current_status,
                        composite_report.saved_kind,composite_report.current_kind,composite_report.saved_points,
                        composite_report.current_points,composite_report.texture_slots,
                        (unsigned)composite_report.blockers,composite_report.detached);
                    fps_timing_log(line);
                    composite_ok=composite_rc==SPIDER_COMPOSITE_OK;
                    if(composite_ok){
                        life_ok=spider_life_trial(&composite,&current_composite,&lifecycle);
                        snprintf(line,sizeof(line),"SAVESTATE-VENOM-LIFECYCLE: flip=%ld ok=%d objects=%u->%u payload=%u->%u peak=%u staged=%u retired=%u rollback=%u committed=%u blockers=%02X; private bookkeeping only",
                            s->flip,life_ok,lifecycle.old_objects,lifecycle.new_objects,lifecycle.old_bytes,lifecycle.new_bytes,
                            lifecycle.peak_bytes,lifecycle.staged,lifecycle.retired,lifecycle.rollback_ok,lifecycle.commit_ok,
                            (unsigned)lifecycle.blockers);
                        fps_timing_log(line);
                        snprintf(line,sizeof(line),"SAVESTATE-VENOM-RESOURCE-BORROWS: flip=%ld ok=%d slot=4 old=%u new=%u peak=%u after=%u rollback=%u lifetime_blocked=%u; local simulated borrowers only, external resource never retired",
                            s->flip,life_ok,lifecycle.slot4_old,lifecycle.slot4_new,
                            lifecycle.slot4_peak,lifecycle.slot4_after,lifecycle.slot4_rollback_ok,
                            (lifecycle.blockers&SPIDER_BLOCK_TEXTURE_LIFETIME)!=0u);
                        fps_timing_log(line);
                    }
                }
                /* Both copies were taken with the opt-in timer lease.
                 * If any actor or stamp is ambiguous, keep the old
                 * player-only private trial as a diagnostic fallback. */
                if(spider_state_timer_requested &&
                   !memcmp(&spider_state_capture.clock_before,&spider_state_capture.clock_after,sizeof(SpiderStateClock)) &&
                   !memcmp(&clock_before,&clock_after,sizeof(SpiderStateClock)) &&
                   spider_state_plan_actors(&spider_state_capture.meta,spider_state_capture.data,
                                            spider_state_capture.clock_before.ticks[2],
                                            &before,candidate,clock_before.ticks[2],bytes,&actors)){
                    mission_result=spider_state_extend_venom_plan(&spider_state_capture.meta,
                        spider_state_capture.data,&before,candidate,bytes,&actors,&commands,&command_timers);
                    snprintf(line,sizeof(line),"SAVESTATE-VENOM-SCRIPT: flip=%ld result=%u commands=%u command_timers=%u planned_fields=%u; phase-limited private plan only",
                        s->flip,(unsigned)mission_result,commands,command_timers,actors.count);
                    fps_timing_log(line);
                    scalar_ok=spider_state_rehearse_edits(candidate,bytes,actors.edits,actors.count,&scalar_trial);
                    snprintf(line,sizeof(line),"SAVESTATE-SCALAR-TRIAL: flip=%ld ok=%d fields=%u changed=%u rollback=%u forward=%u hash_equal=%u; private copy only",
                        s->flip,scalar_ok,scalar_trial.fields,scalar_trial.changed,scalar_trial.rollback_cases,
                        scalar_trial.forward_ok,scalar_trial.hash_equal);
                    fps_timing_log(line);
                    if(scalar_ok && spider_state_apply_edits(candidate,bytes,actors.edits,actors.count,&changed_fields)){
                        group_ok=1;
                        snprintf(line,sizeof(line),"SAVESTATE-ACTOR-RESTORE: flip=%ld actors=3 fields=%u changed=%u; rebased stamps; private copy only, NO live restore",
                            s->flip,actors.count,changed_fields);
                        fps_timing_log(line);
                    }
                }
                spider_unified_trial(&body_lists,composite_ok,&composite_report,
                    life_ok,&lifecycle,scalar_ok && group_ok,&scalar_trial,
                    mission_result==SPIDER_VENOM_OK,&unified);
                snprintf(line,sizeof(line),"SAVESTATE-UNIFIED: flip=%ld passed=%02X refused=%02X blockers=%02X private_ready=%u; independent private trials, NO live restore",
                    s->flip,(unsigned)unified.passed,(unsigned)unified.refused,
                    (unsigned)unified.blockers,unified.private_ready);
                fps_timing_log(line);
                if(!group_ok){
                    fps_timing_log("SAVESTATE-ACTOR-RESTORE: grouped preflight refused; NO live restore");
                    if(spider_state_timer_requested &&
                       !memcmp(&spider_state_capture.clock_before,&spider_state_capture.clock_after,sizeof(SpiderStateClock)) &&
                       !memcmp(&clock_before,&clock_after,sizeof(SpiderStateClock))){
                        spider_actor_preflight_report(&spider_state_capture.meta,spider_state_capture.data,
                            spider_state_capture.clock_before.ticks[2],&before,candidate,clock_before.ticks[2],bytes,&actor_report);
                        snprintf(line,sizeof(line),"SAVESTATE-ACTOR-PREFLIGHT: flip=%ld bounds=%u found=%X,%X identity=%X init=%X stale=%X,%X alias=%X camera_target=%u,%u camera_mode_changed=%u player_ok=%u; read-only",
                            s->flip,actor_report.bounds_changed,actor_report.found_saved,actor_report.found_current,
                            actor_report.identity_changed,actor_report.init_flags,actor_report.stale_saved,actor_report.stale_current,
                            actor_report.alias,actor_report.camera_target_saved,actor_report.camera_target_current,
                            actor_report.camera_mode_changed,actor_report.player_plan_ok);
                        fps_timing_log(line);
                        snprintf(line,sizeof(line),"SAVESTATE-ACTOR-LIFETIME: flip=%ld found=%X,%X payload_moved=%X header_moved=%X id_changed=%X size_changed=%X camera_relation=%u,%u camera_mode_word=%08X,%08X; identity observation only",
                            s->flip,actor_report.found_saved,actor_report.found_current,
                            actor_report.payload_moved,actor_report.header_moved,
                            actor_report.allocation_id_changed,actor_report.allocation_size_changed,
                            actor_report.camera_relation_saved,actor_report.camera_relation_current,
                            (unsigned)actor_report.camera_mode_saved,(unsigned)actor_report.camera_mode_current);
                        fps_timing_log(line);
                    }else fps_timing_log("SAVESTATE-ACTOR-PREFLIGHT: clock guard refused");
                }
                if(!group_ok && spider_state_plan_player(&spider_state_capture.meta,spider_state_capture.data,
                                            &before,candidate,bytes,&plan) &&
                   spider_state_apply_private(candidate,bytes,&plan,&changed_fields)){
                    snprintf(line,sizeof(line),"SAVESTATE-PRIVATE-RESTORE: flip=%ld fields=%u changed=%u; private copy only, NO live restore",
                        s->flip,SPIDER_STATE_PLAYER_FIELDS,changed_fields);
                    fps_timing_log(line);
                }else if(!group_ok)fps_timing_log("SAVESTATE-PRIVATE-RESTORE: player identity or transaction preflight refused; NO live restore");
            }
        }
        HeapFree(GetProcessHeap(),0,candidate);
    }
}

/* Retail 0x455A8B calls void cdecl 0x455400; its next instruction
 * compares mode to EBX, not a return value. 0x443B05 calls void
 * cdecl 0x4437E0, then calls the trigger cleanup. Both original
 * functions execute once on the native calling thread. */
typedef void (__cdecl *SpiderStateNativeCall)(void);
static SpiderStateNativeCall const spider_state_update_original=(SpiderStateNativeCall)(uintptr_t)0x455400u;
static SpiderStateNativeCall const spider_state_cleanup_original=(SpiderStateNativeCall)(uintptr_t)0x4437e0u;
static void __cdecl spider_state_update_hook(void){
    if(GetCurrentThreadId()==spider_state_owner && spider_state_request){
        unsigned edges=spider_state_request;
        SpiderFPSTimingSample s=spider_state_request_sample;
        LONG epoch=InterlockedCompareExchange(&spider_state_cleanup_epoch,0,0);
        uint32_t mode=1,pause=1,resource=0,gate1=1,gate2=1;
        char raw[9],name[9];
        spider_state_request=0;
        if(epoch==spider_state_request_epoch &&
           GetTickCount()-s.ms<=250u &&
           fps_timing_read(0x68285cu,raw,sizeof(raw)) &&
           fps_timing_read(0x60cfa4u,&mode,4) && !mode &&
           fps_timing_read(0x682950u,&pause,4) && !pause &&
           fps_timing_read(0x6b4668u,&resource,4) && resource==s.resource &&
           fps_timing_read(0x5fae98u,&gate1,4) && !gate1 &&
           fps_timing_read(0x60cfb0u,&gate2,4) && !gate2){
            fps_timing_name(name,raw);
            if(!strcmp(name,s.name)){
                fps_timing_log("SAVESTATE-BOUNDARY: native update entry; request accepted");
                spider_state_execute(&s,edges,epoch);
            }else fps_timing_log("SAVESTATE-BOUNDARY: level changed; request discarded");
        }else fps_timing_log("SAVESTATE-BOUNDARY: stale or ineligible request discarded");
    }
    spider_state_update_original();
}
static void __cdecl spider_state_cleanup_hook(void){
    InterlockedIncrement(&spider_state_cleanup_epoch);
    spider_state_cleanup_original();
}
/* Both exact surrounding signatures checked before touching either page.
 * Open both pages before writes, rollback both sites if instruction-cache
 * flush fails. Install once from the already authenticated game thread. */
static int spider_state_install_hooks(void){
    static const uintptr_t sites[2]={0x455a8bu,0x443b05u};
    static const BYTE original[2][32]={
        {0x00,0x6f,0x01,0x00,0x81,0xe1,0xff,0xff,0xff,0x7f,0x89,0x0d,0x1c,0xcd,0x5f,0x00,0xe8,0x70,0xf9,0xff,0xff,0x39,0x1d,0xa4,0xcf,0x60,0x00,0x0f,0x85,0x57,0x01,0x00},
        {0x9e,0xd4,0x54,0x00,0x00,0x01,0xe8,0xa0,0x61,0x03,0x00,0xe8,0x4b,0xce,0x02,0x00,0xe8,0xd6,0xfc,0xff,0xff,0xe8,0x31,0xad,0x09,0x00,0x8b,0x0d,0xac,0xae,0x5f,0x00}};
    const SpiderStateNativeCall wrappers[2]={spider_state_update_hook,spider_state_cleanup_hook};
    BYTE patch[2][5];
    DWORD protection[2],ignored;
    unsigned i,opened=0;
    int ok=0;
    if(spider_state_hooks_attempted)return spider_state_hooks_active;
    spider_state_hooks_attempted=1;
    for(i=0;i<2;++i){
        uint32_t rel=(uint32_t)((uintptr_t)wrappers[i]-(sites[i]+5u));
        if(!fps_timing_sig(sites[i]-16u,original[i],32))goto done;
        patch[i][0]=0xe8;
        memcpy(patch[i]+1,&rel,4);
    }
    for(i=0;i<2;++i){
        if(!VirtualProtect((void*)sites[i],5,PAGE_EXECUTE_READWRITE,&protection[i]))goto done;
        ++opened;
    }
    spider_state_owner=GetCurrentThreadId();
    for(i=0;i<2;++i)memcpy((void*)sites[i],patch[i],5);
    ok=1;
    for(i=0;i<2;++i)
        if(!FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5))ok=0;
    if(!ok){
        for(i=0;i<2;++i)memcpy((void*)sites[i],original[i]+16,5);
        for(i=0;i<2;++i)FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5);
    }
done:
    for(i=0;i<opened;++i)
        if(!VirtualProtect((void*)sites[i],5,protection[i],&ignored))
            fps_timing_log("SAVESTATE-BOUNDARY: warning: original page protection not restored");
    spider_state_hooks_active=ok;
    fps_timing_log(ok?"SAVESTATE-BOUNDARY: two native CALL observers installed":
                      "SAVESTATE-BOUNDARY: installation refused; capture disabled");
    return ok;
}
static void spider_state_probe(const SpiderFPSTimingSample *s,int eligible){
    static unsigned armed;
    unsigned held=0,edges;
    spider_state_observe_world(s);
    if(!eligible){armed=0;spider_state_request=0;return;}
    if(!spider_state_install_hooks())return;
    if(GetAsyncKeyState(VK_F3)&0x8000)held|=1u;
    if(GetAsyncKeyState(VK_F4)&0x8000)held|=2u;
    edges=held&armed;armed=(~held)&3u;
    if(!edges)return;
    if(edges==3u){fps_timing_log("SAVESTATE-BOUNDARY: simultaneous F3/F4 ignored");return;}
    spider_state_request_sample=*s;
    spider_state_request_epoch=InterlockedCompareExchange(&spider_state_cleanup_epoch,0,0);
    spider_state_request=edges;
}
#endif
