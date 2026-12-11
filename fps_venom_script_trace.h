#ifndef SPIDER_FPS_VENOM_SCRIPT_TRACE_H
#define SPIDER_FPS_VENOM_SCRIPT_TRACE_H
/* V38: observe the exact retail CVenom interpreter call at 0x4EB5EF.
 * Same game thread, opt-in Catch Venom context, original call once.
 * Only the CALL instruction is changed. No game fields are written.
 * This is a bounded diagnostic, not a save/load or timing fix. */
#include "venom_delay_gate.h"
#define FPS_VENOM_REPORT_MAX 256u
#define FPS_VENOM_CALL_MAX 30000u
typedef void (__attribute__((fastcall)) *FPSVenomCall)(void *,void *);
static FPSVenomCall const fps_venom_original=(FPSVenomCall)(uintptr_t)0x4e9b00u;
typedef struct FPSVenomSample {
    uint32_t resource,cursor,tick,delta,elapsed,node,state,substate;
    uint32_t enabled,event,anim,frame,done,op,words;
    uint32_t delay_valid,delay_word,skip_request;
} FPSVenomSample;
static int fps_venom_attempted,fps_venom_installed,fps_venom_active,fps_venom_busy;
static DWORD fps_venom_thread;
static unsigned fps_venom_calls,fps_venom_reports;
static long fps_venom_flip;
/* Cumulative within one eligible context; only paired samples with
 * a valid first delay gate contribute. Counts are not game ticks. */
typedef struct FPSVenomGateStats {
    uint32_t checked,ready,immediate,overshoot_cases,overshoot_ticks;
    uint32_t ready_same_cursor,not_ready_cursor_changed;
} FPSVenomGateStats;
static FPSVenomGateStats fps_venom_gates;
static int fps_venom_gate_context;

/* Only observe the current baddy-list head when it is this exact
 * class. Never follow an unbounded live list or cache actor addresses.
 * Re-resolve the head and class before the post-call read, since
 * the original interpreter may replace objects. */
static int fps_venom_sample(uintptr_t actor,FPSVenomSample *out){
    FPSVenomSample s={0};
    uint32_t bounds[4],head=0,mode=1,gate1=1,gate2=1,ip,queue,raw[3];
    BYTE body[0x3a0];
    char name[9];
    if(!fps_timing_read(0x68285cu,name,sizeof(name)) ||
       memcmp(name,"l5a1_t",7) ||
       !fps_timing_read(0x60cfa4u,&mode,4) || mode ||
       !fps_timing_read(0x5fae98u,&gate1,4) || gate1 ||
       !fps_timing_read(0x60cfb0u,&gate2,4) || gate2 ||
       !fps_timing_read(0x60d214u,bounds,sizeof(bounds)) ||
       bounds[2]>=bounds[3] || bounds[3]-bounds[2]>SPIDER_STATE_ARENA_MAX ||
       !fps_timing_read(0x56e990u,&head,4) || actor!=head ||
       actor<bounds[2] || actor>=bounds[3] || bounds[3]-actor<0x468u ||
       (actor&31u) || !fps_timing_read(actor,body,sizeof(body)) ||
       spider_state_le32(body)!=0x53c6b8u ||
       spider_animation_word(body+0x38u)!=313u ||
       !fps_timing_read(0x6b4668u,&s.resource,4) || !s.resource ||
       !fps_timing_read(0x6b4ca8u,&s.tick,4))return 0;
    ip=spider_state_le32(body+0x358u);
    if(ip<s.resource || ip-s.resource>=SPIDER_STATE_VENOM_TRG_BYTES || (ip&1u))return 0;
    s.cursor=ip-s.resource;
    s.node=spider_animation_word(body+0xdeu);
    s.event=spider_animation_word(body+0x44u)&1u;
    s.delta=spider_state_le32(body+0x80u);
    s.elapsed=spider_state_le32(body+0x350u);
    s.state=spider_state_le32(body+0x31cu);
    s.substate=spider_state_le32(body+0x320u);
    s.enabled=body[0x354u];
    s.anim=spider_animation_word(body+0x12au);
    s.frame=spider_animation_word(body+0x128u);
    s.done=body[0x142u];
    /* Do not treat a disabled interpreter's cursor as a delay.
     * Skip handling precedes the gate and may discard the queue. */
    if(s.enabled==1u && s.cursor>=SPIDER_PHASE_TABLE_END &&
       s.cursor<=SPIDER_STATE_VENOM_TRG_BYTES-2u &&
       s.resource>=bounds[2] && s.resource<bounds[3] &&
       bounds[3]-s.resource>=SPIDER_STATE_VENOM_TRG_BYTES){
        BYTE delay[2],magic[12],skip;
        if(fps_timing_read(0x60cfc4u,&skip,1) &&
           fps_timing_read(s.resource,magic,sizeof(magic)) &&
           spider_state_le32(magic)==0x4752545fu &&
           spider_state_le32(magic+4)==0x10002u &&
           spider_state_le32(magic+8)==SPIDER_PHASE_NODES &&
           fps_timing_read(ip,delay,sizeof(delay))){
            s.skip_request=skip;
            s.delay_word=spider_animation_word(delay);
            s.delay_valid=1;
        }
    }
    queue=spider_state_le32(body+0x35cu);
    if(queue){
        if(queue<bounds[2] || queue>=bounds[3] || bounds[3]-queue<12u ||
           (queue&31u) || !fps_timing_read(queue,raw,sizeof(raw)) ||
           !spider_state_venom_command_words(raw[0]) ||
           raw[1]!=spider_state_venom_command_words(raw[0]) ||
           bounds[3]-queue<4u*raw[1])return 0;
        s.op=raw[0];s.words=raw[1];
    }
    *out=s;return 1;
}
/* Sample Spider-Man only when emitting a report, rather than at
 * every interpreter call. No retained live pointer. Coordinates
 * are raw signed fixed-point words, not inferred screen positions.
 * Manager fields match the existing F7/F8 diagnostic labels. */
static void fps_venom_player_line(unsigned id,long flip,uint32_t resource){
    uint32_t bounds[4],p=0,again=0,level=0;
    BYTE body[0x1bcu];
    char line[320];
    if(!fps_timing_read(0x60d214u,bounds,sizeof(bounds)) ||
       !fps_timing_read(0x6a9038u,&p,4) ||
       bounds[2]>=bounds[3] || p<bounds[2] || p>=bounds[3] ||
       bounds[3]-p<0xefcu || (p&31u) ||
       !fps_timing_read(p,body,sizeof(body)) ||
       spider_state_le32(body)!=0x53c464u ||
       !fps_timing_read(0x6a9038u,&again,4) || again!=p ||
       !fps_timing_read(0x6b4668u,&level,4) || level!=resource)return;
    snprintf(line,sizeof(line),"FPS-VENOM-PLAYER: id=%u flip_before=%ld xyz=%ld,%ld,%ld delta=%u anim=%u,%u script_context=%u script_active=%u script_allow=%u script_step=%u; post-call snapshot",
        id,flip,(long)(int32_t)spider_state_le32(body+8),
        (long)(int32_t)spider_state_le32(body+12),(long)(int32_t)spider_state_le32(body+16),
        spider_state_le32(body+0x80u),spider_animation_word(body+0x12au),
        spider_animation_word(body+0x128u),(unsigned)body[0x1acu],
        (unsigned)body[0x1b4u],(unsigned)body[0x1a4u],spider_state_le32(body+0x1a8u));
    fps_timing_log(line);
}
/* One bounded structural report per resource/context, not a sender
 * trace. Copy twice to refuse unstable data. No F3/F4 capture or
 * full arena copy required, no calls into the native trigger engine. */
static unsigned fps_venom_link_attempts;
static uint32_t fps_venom_link_resource;
static int fps_venom_links_done;
static void fps_venom_signal_links(uint32_t resource){
    static BYTE copy[SPIDER_STATE_VENOM_TRG_BYTES],again[SPIDER_STATE_VENOM_TRG_BYTES];
    uint32_t bounds[4],trg[3],check[3],targets[2]={4u,191u},i,j;
    SpiderVenomResourceView view;
    SpiderSignalReport r;
    char line[384];
    if(fps_venom_link_resource!=resource){
        fps_venom_link_resource=resource;fps_venom_links_done=0;
    }
    if(fps_venom_links_done || fps_venom_link_attempts>=4u)return;
    ++fps_venom_link_attempts;fps_venom_links_done=1;
    if(!fps_timing_read(0x60d214u,bounds,sizeof(bounds)) ||
       bounds[2]>=bounds[3] || resource<bounds[2] || resource>=bounds[3] ||
       bounds[3]-resource<sizeof(copy) ||
       !fps_timing_read(0x6b4668u,trg,sizeof(trg)) ||
       trg[0]!=resource || trg[1]!=resource+12u || trg[2]!=SPIDER_PHASE_NODES ||
       !fps_timing_read(resource,copy,sizeof(copy)) ||
       !fps_timing_read(resource,again,sizeof(again)) ||
       memcmp(copy,again,sizeof(copy)) ||
       !fps_timing_read(0x6b4668u,check,sizeof(check)) ||
       memcmp(trg,check,sizeof(trg)) ||
       !spider_signal_relocated_view(copy,sizeof(copy),resource,&view)){
        fps_timing_log("FPS-VENOM-SIGNAL-LINKS: resource copy/structure refused");
        return;
    }
    for(i=0;i<2u;++i){
        spider_signal_sources(copy,&view,targets[i],&r);
        snprintf(line,sizeof(line),"FPS-VENOM-SIGNAL-LINKS: flip_before=%ld target=%u type=%u eligible=%u valid=%u decoded=%u malformed=%u unknown=%u incoming=%u; structural candidates only",
            fps_venom_flip,r.node,r.node_type,r.eligible,r.valid,r.decoded,r.malformed,r.unknown,r.incoming);
        fps_timing_log(line);
        for(j=0;j<r.incoming && j<SPIDER_SIGNAL_SOURCE_MAX;++j){
            uint32_t n=r.sources[j],off=view.offsets[n];
            snprintf(line,sizeof(line),"FPS-VENOM-SIGNAL-CANDIDATE: target=%u source=%u type=%u offset=%u; link is not proof of signal production",
                targets[i],n,spider_animation_word(copy+off),off);
            fps_timing_log(line);
        }
    }
}

static void __attribute__((fastcall)) fps_venom_hook(void *obj,void *edx){
    FPSVenomSample a={0},b={0};
    int watch=fps_timing_enabled && fps_venom_active && !fps_venom_busy &&
        GetCurrentThreadId()==fps_venom_thread &&
        fps_venom_reports<FPS_VENOM_REPORT_MAX && fps_venom_calls<FPS_VENOM_CALL_MAX;
    int before_ok=0,after_ok,gate_ok=0;
    SpiderVenomDelayGate gate={0};
    char line[512];
    if(watch){
        fps_venom_busy=1;++fps_venom_calls;
        before_ok=fps_venom_sample((uintptr_t)obj,&a);
        if(before_ok && (a.node==4u || a.node==191u))
            fps_venom_signal_links(a.resource);
    }
    fps_venom_original(obj,edx);
    if(!watch)return;
    if(before_ok){
        after_ok=fps_venom_sample((uintptr_t)obj,&b) && a.resource==b.resource && a.node==b.node;
        gate_ok=after_ok && a.delay_valid && !a.skip_request &&
            spider_venom_delay_gate(a.elapsed,a.delta,a.delay_word,&gate);
        if(gate_ok){
            ++fps_venom_gates.checked;
            if(gate.ready){
                ++fps_venom_gates.ready;
                fps_venom_gates.immediate+=gate.immediate;
                if(a.cursor==b.cursor)++fps_venom_gates.ready_same_cursor;
                /* A changed cursor is evidence that dispatch occurred,
                 * not proof of how many instructions were consumed. */
                if(a.cursor!=b.cursor && gate.overshoot){
                    ++fps_venom_gates.overshoot_cases;
                    fps_venom_gates.overshoot_ticks+=gate.overshoot;
                }
            }else if(a.cursor!=b.cursor)++fps_venom_gates.not_ready_cursor_changed;
        }
        if(!after_ok || a.cursor!=b.cursor || a.op!=b.op || a.event!=b.event ||
           a.enabled!=b.enabled || a.state!=b.state || a.substate!=b.substate ||
           (a.op==15u && a.done!=b.done) || fps_venom_calls%120u==0u){
            ++fps_venom_reports;
            snprintf(line,sizeof(line),"FPS-VENOM-SCRIPT: id=%u flip_before=%ld call=%u node=%u after_ok=%d cursor=%u,%u op=%u,%u event=%u,%u enabled=%u,%u tick=%u,%u delta=%u,%u elapsed=%u,%u state=%u,%u->%u,%u anim=%u,%u,%u->%u,%u,%u; native call preserved",
                fps_venom_reports,fps_venom_flip,fps_venom_calls,a.node,after_ok,
                a.cursor,b.cursor,a.op,b.op,a.event,b.event,a.enabled,b.enabled,
                a.tick,b.tick,a.delta,b.delta,a.elapsed,b.elapsed,a.state,a.substate,b.state,b.substate,
                a.anim,a.frame,a.done,b.anim,b.frame,b.done);
            fps_timing_log(line);
            snprintf(line,sizeof(line),"FPS-VENOM-GATE: id=%u flip_before=%ld valid=%d delay_raw=%u accumulated=%u ready=%u immediate=%u overshoot=%u checked=%u ready_total=%u immediate_total=%u overshoot_cases=%u overshoot_ticks=%u ready_same_cursor=%u not_ready_cursor_changed=%u; first gate only, observed context totals",
                fps_venom_reports,fps_venom_flip,gate_ok,a.delay_word,
                gate.elapsed,gate.ready,gate.immediate,gate.overshoot,
                fps_venom_gates.checked,fps_venom_gates.ready,fps_venom_gates.immediate,
                fps_venom_gates.overshoot_cases,fps_venom_gates.overshoot_ticks,
                fps_venom_gates.ready_same_cursor,fps_venom_gates.not_ready_cursor_changed);
            fps_timing_log(line);
            if(after_ok)fps_venom_player_line(fps_venom_reports,fps_venom_flip,b.resource);
        }
    }else if(fps_venom_calls==1u || fps_venom_calls%120u==0u){
        ++fps_venom_reports;
        snprintf(line,sizeof(line),"FPS-VENOM-SCRIPT: id=%u flip_before=%ld call=%u sample refused; native call preserved",
            fps_venom_reports,fps_venom_flip,fps_venom_calls);
        fps_timing_log(line);
    }
    fps_venom_busy=0;
}

static int fps_venom_install(void){
    static const BYTE context[32]={
        0x1d,0x59,0x00,0x00,0x8a,0x86,0x4d,0x03,0x00,0x00,0x84,0xc0,0x74,0x0b,0x8b,0xce,
        0xe8,0x0c,0xe5,0xff,0xff,0x5f,0x5e,0x5b,0xc3,0x81,0xff,0x02,0x05,0x00,0x00,0x89};
    static const BYTE entry[16]={
        0x64,0xa1,0x00,0x00,0x00,0x00,0x6a,0xff,0x68,0x3e,0xa5,0x53,0x00,0x50,0x64,0x89};
    const uintptr_t site=0x4eb5efu;
    DWORD protection,ignored;
    BYTE patch[5]={0xe8,0,0,0,0};
    uint32_t rel;
    int ok=0;
    if(fps_venom_attempted)return fps_venom_installed;
    fps_venom_attempted=1;
    if(!fps_timing_sig(site-16u,context,sizeof(context)) ||
       !fps_timing_sig(0x4e9b00u,entry,sizeof(entry)))goto done;
    rel=(uint32_t)((uintptr_t)fps_venom_hook-(site+5u));
    memcpy(patch+1,&rel,4);
    if(!VirtualProtect((void*)site,5,PAGE_EXECUTE_READWRITE,&protection))goto done;
    fps_venom_thread=GetCurrentThreadId();
    memcpy((void*)site,patch,5);
    ok=FlushInstructionCache(GetCurrentProcess(),(void*)site,5)!=0;
    if(!ok){
        memcpy((void*)site,context+16,5);
        FlushInstructionCache(GetCurrentProcess(),(void*)site,5);
    }
    if(!VirtualProtect((void*)site,5,protection,&ignored))
        fps_timing_log("FPS-VENOM-SCRIPT: warning: page protection not restored");
done:
    fps_venom_installed=ok;
    fps_timing_log(ok?"FPS-VENOM-SCRIPT: authenticated interpreter CALL observer installed":
                      "FPS-VENOM-SCRIPT: signature/install refused");
    return ok;
}
static void fps_venom_onflip(long flip,int eligible){
    fps_venom_active=0;fps_venom_flip=flip;
    if(!eligible || !fps_venom_gate_context)
        memset(&fps_venom_gates,0,sizeof(fps_venom_gates));
    if(!eligible)fps_venom_links_done=0;
    fps_venom_gate_context=eligible;
    if(eligible && fps_venom_reports<FPS_VENOM_REPORT_MAX &&
       fps_venom_calls<FPS_VENOM_CALL_MAX && fps_venom_install())fps_venom_active=1;
}
#endif
