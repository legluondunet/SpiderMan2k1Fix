#ifndef SPIDER_FPS_LOGIC_LOOP_TRACE_H
#define SPIDER_FPS_LOGIC_LOOP_TRACE_H
/* V49: common native update/queue/camera-render call boundaries.
 * No level-name restriction, no game-state writes, no cadence change.
 * Count dispatch opportunities (not number of executed commands).
 * A queue snapshot never follows any command pointers. */
#define FPS_LOGIC_WINDOW 120u
#define FPS_LOGIC_MAX_WINDOWS 128u
typedef void (__cdecl *FPSLogicCall)(void);
static FPSLogicCall const fps_logic_update_original=(FPSLogicCall)(uintptr_t)0x455400u;
static FPSLogicCall const fps_logic_queue_original=(FPSLogicCall)(uintptr_t)0x4de7f0u;
static FPSLogicCall const fps_logic_render_original=(FPSLogicCall)(uintptr_t)0x4555a0u;
typedef struct FPSLogicSample {
    uint32_t resource,tick,frame,gate1,gate2,mode;
} FPSLogicSample;
typedef struct FPSLogicWindow {
    unsigned updates,queue_calls,render_calls,queue_missing,queue_multiple;
    unsigned queue_read_fail,queue_holes,queue_before,queue_after;
    unsigned update_frame_bad,delta_hist[7],ticks;
} FPSLogicWindow;
static FPSLogicWindow fps_logic_stats;
static FPSLogicSample fps_logic_prev;
static unsigned fps_logic_epoch,fps_logic_windows,fps_logic_valid;
static unsigned fps_logic_in_update,fps_logic_pending_render;
static unsigned fps_logic_eligible,fps_logic_attempted,fps_logic_installed;

static int fps_logic_sample(FPSLogicSample *s){
    return fps_timing_read(0x6b4668u,&s->resource,4) && s->resource &&
        fps_timing_read(0x6b4ca8u,&s->tick,4) &&
        fps_timing_read(0x60cfa8u,&s->frame,4) &&
        fps_timing_read(0x5fae98u,&s->gate1,4) && !s->gate1 &&
        fps_timing_read(0x60cfb0u,&s->gate2,4) && !s->gate2 &&
        fps_timing_read(0x60cfa4u,&s->mode,4) && !s->mode;
}
static void fps_logic_reset(void){
    memset(&fps_logic_stats,0,sizeof(fps_logic_stats));
    fps_logic_valid=0;fps_logic_pending_render=0;
}
static int fps_logic_watch(void){
    return fps_logic_eligible && fps_timing_enabled &&
        GetCurrentThreadId()==fps_timing_thread &&
        fps_logic_windows<FPS_LOGIC_MAX_WINDOWS;
}
static void fps_logic_report(void){
    const FPSLogicWindow *w=&fps_logic_stats;
    char line[512];
    snprintf(line,sizeof(line),"FPS-LOGIC-WINDOW: epoch=%u updates=%u ticks=%u shadow30=%u remainder30=%u shadow20=%u remainder20=%u queue_calls=%u render_calls=%u queue_missing=%u queue_multiple=%u queue_before=%u queue_after=%u queue_holes=%u queue_read_fail=%u frame_bad=%u d_hist=%u,%u,%u,%u,%u,%u,%u; common native boundaries, no cadence changes",
        fps_logic_epoch,w->updates,w->ticks,w->ticks/2u,w->ticks%2u,
        w->ticks/3u,w->ticks%3u,w->queue_calls,w->render_calls,
        w->queue_missing,w->queue_multiple,w->queue_before,w->queue_after,
        w->queue_holes,w->queue_read_fail,w->update_frame_bad,
        w->delta_hist[0],w->delta_hist[1],w->delta_hist[2],w->delta_hist[3],
        w->delta_hist[4],w->delta_hist[5],w->delta_hist[6]);
    fps_timing_log(line);++fps_logic_windows;
}
static void __cdecl fps_logic_update_hook(void){
    FPSLogicSample a={0},b={0};
    unsigned q;
    uint32_t delta=0;
    int watch;
    /* Do not touch the main-thread stats on another thread. */
    if(GetCurrentThreadId()!=fps_timing_thread || fps_logic_in_update){
        fps_logic_update_original();return;
    }
    watch=fps_logic_watch() && fps_logic_sample(&a);
    if(!watch){
        fps_logic_reset();fps_logic_update_original();return;
    }
    if(fps_logic_valid){
        delta=a.tick-fps_logic_prev.tick;
        if(a.resource!=fps_logic_prev.resource ||
           a.frame-fps_logic_prev.frame!=1u || delta>6u)fps_logic_reset();
    }
    /* First sample establishes a baseline. Each counted update has
     * one observed preceding native tick interval in the same epoch. */
    if(!fps_logic_valid){
        ++fps_logic_epoch;fps_logic_prev=a;fps_logic_valid=1;
        fps_logic_update_original();return;
    }
    if(fps_logic_stats.updates==FPS_LOGIC_WINDOW){
        fps_logic_report();memset(&fps_logic_stats,0,sizeof(fps_logic_stats));
        if(!fps_logic_watch()){
            fps_logic_reset();fps_logic_update_original();return;
        }
    }
    fps_logic_pending_render=0;
    fps_logic_in_update=1;
    q=fps_logic_stats.queue_calls;
    fps_logic_update_original();
    fps_logic_in_update=0;
    if(!fps_logic_sample(&b) || a.resource!=b.resource || !fps_logic_watch()){
        fps_logic_reset();return;
    }
    ++fps_logic_stats.updates;
    fps_logic_stats.ticks+=delta;++fps_logic_stats.delta_hist[delta];
    q=fps_logic_stats.queue_calls-q;
    if(!q)++fps_logic_stats.queue_missing;
    else if(q>1u)++fps_logic_stats.queue_multiple;
    if(b.frame-a.frame!=1u)++fps_logic_stats.update_frame_bad;
    fps_logic_prev=a;fps_logic_pending_render=1;
}
static void fps_logic_queue_snapshot(unsigned *total,unsigned *holes){
    uint32_t records[32];
    unsigned i,empty=0,hole=0,count=0;
    if(!fps_timing_read(0x6b4688u,records,sizeof(records))){
        ++fps_logic_stats.queue_read_fail;return;
    }
    for(i=0;i<16u;++i){
        if(!records[2u*i+1u])empty=1;
        else {++count;if(empty)hole=1;}
    }
    *total+=count;*holes+=hole;
}
static void __cdecl fps_logic_queue_hook(void){
    int watch=fps_logic_in_update && fps_logic_watch();
    if(watch){
        ++fps_logic_stats.queue_calls;
        fps_logic_queue_snapshot(&fps_logic_stats.queue_before,&fps_logic_stats.queue_holes);
    }
    fps_logic_queue_original();
    if(watch)fps_logic_queue_snapshot(&fps_logic_stats.queue_after,&fps_logic_stats.queue_holes);
}
static void __cdecl fps_logic_render_hook(void){
    if(fps_logic_pending_render && fps_logic_watch()){
        ++fps_logic_stats.render_calls;fps_logic_pending_render=0;
    }
    fps_logic_render_original();
}
static int fps_logic_install(void){
    static const uintptr_t sites[3]={0x455a8bu,0x45551du,0x455aa1u};
    static const uintptr_t entries[3]={0x455400u,0x4de7f0u,0x4555a0u};
    static FPSLogicCall const hooks[3]={fps_logic_update_hook,fps_logic_queue_hook,fps_logic_render_hook};
    static const BYTE ctx[3][32]={
        {0x00,0x6f,0x01,0x00,0x81,0xe1,0xff,0xff,0xff,0x7f,0x89,0x0d,0x1c,0xcd,0x5f,0x00,0xe8,0x70,0xf9,0xff,0xff,0x39,0x1d,0xa4,0xcf,0x60,0x00,0x0f,0x85,0x57,0x01,0x00},
        {0x00,0xe8,0x1d,0xc6,0xfb,0xff,0xe8,0xf8,0x30,0xfb,0xff,0xe8,0x93,0x80,0x03,0x00,0xe8,0xce,0x92,0x08,0x00,0xa0,0xc4,0xcf,0x60,0x00,0x84,0xc0,0x74,0x0b,0x8b,0x0d},
        {0x1d,0xa4,0xcf,0x60,0x00,0x0f,0x85,0x57,0x01,0x00,0x00,0xe8,0xaf,0x3b,0x00,0x00,0xe8,0xfa,0xfa,0xff,0xff,0xe8,0xd5,0xad,0xfd,0xff,0x39,0x1d,0xfc,0xcf,0x60,0x00}};
    static const BYTE entry[3][16]={
        {0xa1,0x8c,0x98,0xe0,0x02,0xf6,0xc4,0x06,0x74,0x05,0xe9,0x11,0x03,0x0b,0x00,0x56},
        {0x56,0xbe,0x8c,0x46,0x6b,0x00,0x8b,0x06,0x85,0xc0,0x74,0x1d,0x33,0xc9,0x6a,0x00},
        {0xa1,0x9c,0xcf,0x60,0x00,0x85,0xc0,0x74,0x3d,0x6a,0x00,0x6a,0x00,0x6a,0x00,0x68}};
    BYTE patch[3][5];
    SYSTEM_INFO si;
    uintptr_t page;
    DWORD protection,ignored;
    unsigned i;
    int ok=0;
    if(fps_logic_attempted)return fps_logic_installed;
    fps_logic_attempted=1;
    GetSystemInfo(&si);
    if(!si.dwPageSize)goto done;
    page=sites[0]-sites[0]%si.dwPageSize;
    for(i=0;i<3u;++i){
        uint32_t rel=(uint32_t)((uintptr_t)hooks[i]-(sites[i]+5u));
        if(sites[i]<page || sites[i]-page>si.dwPageSize-5u ||
           !fps_timing_sig(sites[i]-16u,ctx[i],sizeof(ctx[i])) ||
           !fps_timing_sig(entries[i],entry[i],sizeof(entry[i])))goto done;
        patch[i][0]=0xe8;memcpy(patch[i]+1,&rel,4);
    }
    if(!VirtualProtect((void*)page,si.dwPageSize,PAGE_EXECUTE_READWRITE,&protection))goto done;
    for(i=0;i<3u;++i)memcpy((void*)sites[i],patch[i],5);
    ok=1;
    for(i=0;i<3u;++i)
        if(!FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5))ok=0;
    if(!ok){
        for(i=0;i<3u;++i){
            memcpy((void*)sites[i],ctx[i]+16,5);
            FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5);
        }
    }
    if(!VirtualProtect((void*)page,si.dwPageSize,protection,&ignored))
        fps_timing_log("FPS-LOGIC: page protection restore warning");
done:
    fps_logic_installed=ok;
    fps_timing_log(ok?"FPS-LOGIC: three authenticated common CALL observers installed":
                      "FPS-LOGIC: preflight/install refused");
    return ok;
}
static void fps_logic_onflip(int eligible){
    fps_logic_eligible=eligible && fps_logic_windows<FPS_LOGIC_MAX_WINDOWS &&
        fps_logic_install();
}
#endif
