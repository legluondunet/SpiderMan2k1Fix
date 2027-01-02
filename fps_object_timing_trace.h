#ifndef SPIDER_FPS_OBJECT_TIMING_TRACE_H
#define SPIDER_FPS_OBJECT_TIMING_TRACE_H
/* Native timing observers, plus explicitly opt-in shared actor-step trial.
 * The five retail CALL instructions
 * and their surrounding bytes were authenticated by the maintainer's preflight.
 * Install on the game Flip thread; original native calls run exactly once.
 * Only CALL operands are patched. Default path leaves all objects unchanged;
 * test N changes only the verified per-step object delta, never clocks. */
#include "fps_trigger_wait_trace.h"
#include "fps_script_wait_trial.h"
#include "fps_body_step_policy.h"
#define FPS_OBJ_SITES 5u
#define FPS_OBJ_CLASSES 32u
#define FPS_OBJ_WINDOW_LIMIT 128u
#define FPS_OBJ_CALL_LIMIT 100000u

static const uintptr_t fps_obj_site[FPS_OBJ_SITES]={
    0x460f99u,0x460faeu,0x461111u,0x461126u,0x4f6c19u};
static const BYTE fps_obj_expected[FPS_OBJ_SITES][5]={
    {0xe8,0x32,0xff,0xff,0xff},{0xe8,0x1d,0xff,0xff,0xff},
    {0xe8,0xba,0xfd,0xff,0xff},{0xe8,0xa5,0xfd,0xff,0xff},
    {0xe8,0xb2,0xa2,0xf6,0xff}};
static const BYTE fps_obj_context[FPS_OBJ_SITES][32]={
    {0x00,0x00,0x5e,0xc3,0x90,0x90,0x90,0x56,0x8b,0xf1,0xf6,0x46,0x04,0x02,0x74,0x15,0xe8,0x32,0xff,0xff,0xff,0x8b,0xce,0xe8,0xfb,0xfd,0xff,0xff,0x8b,0x06,0x8b,0xce},
    {0x8b,0xce,0xe8,0xfb,0xfd,0xff,0xff,0x8b,0x06,0x8b,0xce,0xff,0x50,0x08,0x5e,0xc3,0xe8,0x1d,0xff,0xff,0xff,0x8b,0x16,0x8b,0xce,0xff,0x52,0x08,0x5e,0xc3,0x90,0x90},
    {0x34,0x66,0x09,0x5e,0x46,0xeb,0x3f,0x8a,0x46,0x04,0x8b,0xce,0xa8,0x02,0x74,0x15,0xe8,0xba,0xfd,0xff,0xff,0x8b,0xce,0xe8,0x83,0xfc,0xff,0xff,0x8b,0x06,0x8b,0xce},
    {0x8b,0xce,0xe8,0x83,0xfc,0xff,0xff,0x8b,0x06,0x8b,0xce,0xff,0x50,0x08,0xeb,0x0c,0xe8,0xa5,0xfd,0xff,0xff,0x8b,0x16,0x8b,0xce,0xff,0x52,0x08,0xf6,0x46,0x46,0x08},
    {0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x83,0xec,0x44,0x53,0x55,0x56,0x57,0x8b,0xf1,0xe8,0xb2,0xa2,0xf6,0xff,0x8b,0x86,0x04,0x01,0x00,0x00,0x83,0xe8,0x02,0x0f,0x84}};
/* Validated entry has this in ECX, plain RET, no stack arguments.
 * The verified callers do not consume its volatile registers or flags. */
typedef void (__attribute__((fastcall)) *FPSObjCall)(void *,void *);
static FPSObjCall const fps_obj_original=(FPSObjCall)(uintptr_t)0x460ed0u;
typedef struct FPSObjStats {
    unsigned n,init,gate,race,stamp_mismatch,acc_mismatch;
    unsigned hist[9]; /* signed delta 0..6, negative, >6; initialization separate */
} FPSObjStats;
typedef struct FPSObjClass {
    uintptr_t vtable;
    unsigned site,used;
    FPSObjStats stats;
} FPSObjClass;
static FPSObjStats fps_obj_totals[FPS_OBJ_SITES];
static FPSObjClass fps_obj_classes[FPS_OBJ_CLASSES];
static unsigned fps_obj_calls,fps_obj_dropped,fps_obj_class_dropped;
static unsigned fps_obj_windows,fps_obj_frames;
static int fps_obj_attempted,fps_obj_installed,fps_obj_active,fps_obj_busy;
static DWORD fps_obj_thread;
/* Test N: independent opt-in shared actor delta. The fixed-logic
 * scheduler opens the scope only around one regular 30Hz update.
 * No global clock writes, native stamps or elapsed accumulators changed. */
static unsigned fps_body_step_mode,fps_body_step_candidate;
typedef struct FPSBodyStepStats {
    unsigned candidates,seen,player,verified,player_verified,applied,player_applied;
    unsigned from1,from3,refused;
} FPSBodyStepStats;
static FPSBodyStepStats fps_body_step_stats;

static uint32_t fps_obj_u32(const void *p,uintptr_t off) {
    return *(const volatile uint32_t *)((uintptr_t)p+off);
}
static uint32_t fps_obj_clock(void) {
    return *(const volatile uint32_t *)(uintptr_t)0x6b4ca8u;
}
static int fps_obj_gated(void) {
    return *(const volatile uint32_t *)(uintptr_t)0x5fae98u!=0u ||
           *(const volatile uint32_t *)(uintptr_t)0x60cfb0u!=0u;
}
static int fps_obj_level(void) {
    static const char name[]="l5a1_t";
    const volatile char *p=(const volatile char *)(uintptr_t)0x68285cu;
    unsigned i;
    for(i=0;i<sizeof(name);++i)if(p[i]!=name[i])return 0;
    return *(const volatile uint32_t *)(uintptr_t)0x6b4668u!=0u;
}
static void fps_obj_count(FPSObjStats *s,int init,int gate,int race,
                          int32_t delta,int stamp_mismatch,int acc_mismatch) {
    ++s->n;
    if(gate){++s->gate;return;}
    if(init){++s->init;return;}
    if(race)++s->race;
    ++s->hist[delta<0?7u:delta>6?8u:(unsigned)delta];
    if(stamp_mismatch)++s->stamp_mismatch;
    if(acc_mismatch)++s->acc_mismatch;
}
static void fps_obj_observe(unsigned site,void *obj,void *edx) {
    uint32_t before_tick,before_stamp,before_acc,after_tick,after_stamp,after_acc;
    uintptr_t vt;
    int init,gate,race,stamp_mismatch,acc_mismatch;
    int32_t delta,expected;
    unsigned i;
    /* Common opt-in diagnostic: observe candidates in control runs,
     * write only when the separate cadence trial is explicitly enabled. */
    if(site==2u && obj && !fps_obj_busy && fps_script_trial_active &&
       (fps_timing_script_trial || (fps_timing_enabled && fps_timing_reports<FPS_TIMING_LIMIT)) &&
       GetCurrentThreadId()==fps_obj_thread)
        fps_script_trial_adjust(obj);
    if(GetCurrentThreadId()!=fps_obj_thread || !fps_obj_active ||
       fps_obj_busy || !obj || !fps_obj_level()){
        fps_obj_original(obj,edx);return;
    }
    if(fps_obj_calls>=FPS_OBJ_CALL_LIMIT){
        if(fps_obj_dropped<UINT32_MAX)++fps_obj_dropped;
        fps_obj_original(obj,edx);return;
    }
    fps_obj_busy=1;++fps_obj_calls;
    /* Native code and verified callers access these live object fields.
     * No pointer is retained to an object across calls. The vtable value is
     * only an opaque class label, not a dereferenced pointer. */
    vt=fps_obj_u32(obj,0);
    init=(*(const volatile uint16_t *)((uintptr_t)obj+0x46u)&4u)!=0u;
    before_stamp=fps_obj_u32(obj,0x7cu);
    before_acc=fps_obj_u32(obj,0x84u);
    gate=fps_obj_gated();before_tick=fps_obj_clock();
    fps_obj_original(obj,edx);
    after_tick=fps_obj_clock();gate|=fps_obj_gated();
    after_stamp=fps_obj_u32(obj,0x7cu);
    delta=(int32_t)fps_obj_u32(obj,0x80u);
    after_acc=fps_obj_u32(obj,0x84u);
    race=before_tick!=after_tick;
    expected=(int32_t)(after_stamp-before_stamp);
    if(expected>6)expected=6;
    stamp_mismatch=!race && expected!=delta;
    acc_mismatch=(after_acc-before_acc)!=(uint32_t)delta;
    if(site==2u && vt==0x53b2e8u && !gate && !race)
        fps_trigger_wait_observe(obj,after_tick,after_stamp,delta,init);
    fps_obj_count(&fps_obj_totals[site],init,gate,race,delta,stamp_mismatch,acc_mismatch);
    for(i=0;i<FPS_OBJ_CLASSES;++i){
        FPSObjClass *c=&fps_obj_classes[i];
        if(!c->used){c->used=1;c->vtable=vt;c->site=site;}
        if(c->vtable==vt && c->site==site){
            fps_obj_count(&c->stats,init,gate,race,delta,stamp_mismatch,acc_mismatch);
            break;
        }
    }
    if(i==FPS_OBJ_CLASSES)++fps_obj_class_dropped;
    fps_obj_busy=0;
}
/* Run the existing native call and all existing observers exactly once.
 * Normalize the shared per-step delta only AFTER their raw timing census
 * and BEFORE either native animation advance or virtual actor update.
 * The persistent timestamp and accumulated elapsed clock stay native. */
static void fps_obj_dispatch(unsigned site,void *obj,void *edx){
    uint32_t tick,stamp,acc,dt;
    unsigned candidate=fps_body_step_candidate,player;
    volatile BYTE *p=(volatile BYTE*)obj;
    FPSBodyStepStats *w=&fps_body_step_stats;
    if(!candidate || !fps_body_step_mode || !obj || fps_obj_busy ||
       GetCurrentThreadId()!=fps_obj_thread || fps_obj_gated() ||
       (site!=0u && site!=2u) ||
       !fps_body_step_eligible(fps_body_step_mode,candidate,site,p[4],p[0x141],
           (*(const volatile uint16_t*)(p+0x46u)&4u)!=0u)){
        fps_obj_observe(site,obj,edx);return;
    }
    player=fps_obj_u32(obj,0)==0x53c464u;
    ++w->seen;w->player+=player;
    tick=fps_obj_clock();stamp=fps_obj_u32(obj,0x7cu);acc=fps_obj_u32(obj,0x84u);
    fps_obj_observe(site,obj,edx);
    dt=fps_obj_u32(obj,0x80u);
    if(!fps_body_step_verified(candidate,tick,fps_obj_clock(),stamp,
        fps_obj_u32(obj,0x7cu),acc,fps_obj_u32(obj,0x84u),dt,fps_obj_gated())){
        ++w->refused;return;
    }
    ++w->verified;w->player_verified+=player;
    if(dt==1u)++w->from1;else ++w->from3;
    if(fps_body_step_mode==2u){
        *(volatile uint32_t*)(p+0x80u)=2u;
        ++w->applied;w->player_applied+=player;
    }
}
#define FPS_OBJ_WRAPPER(n) static void __attribute__((fastcall)) fps_obj_wrap##n(void *p,void *d){fps_obj_dispatch(n,p,d);}
FPS_OBJ_WRAPPER(0)
FPS_OBJ_WRAPPER(1)
FPS_OBJ_WRAPPER(2)
FPS_OBJ_WRAPPER(3)
FPS_OBJ_WRAPPER(4)
#undef FPS_OBJ_WRAPPER
static FPSObjCall const fps_obj_wrappers[FPS_OBJ_SITES]={
    fps_obj_wrap0,fps_obj_wrap1,fps_obj_wrap2,fps_obj_wrap3,fps_obj_wrap4};

static int fps_obj_install(void) {
    SYSTEM_INFO si;
    uintptr_t pages[FPS_OBJ_SITES];
    DWORD protection[FPS_OBJ_SITES];
    unsigned i,j,n=0,opened=0;
    BYTE patch[FPS_OBJ_SITES][5];
    int ok=0;
    if(fps_obj_attempted)return fps_obj_installed;
    fps_obj_attempted=1;
    GetSystemInfo(&si);
    if(!si.dwPageSize)goto finish;
    for(i=0;i<FPS_OBJ_SITES;++i){
        uintptr_t page=fps_obj_site[i]-(fps_obj_site[i]%si.dwPageSize);
        uint32_t rel=(uint32_t)((uintptr_t)fps_obj_wrappers[i]-(fps_obj_site[i]+5u));
        if(!fps_timing_sig(fps_obj_site[i]-16u,fps_obj_context[i],32) ||
           !fps_timing_sig(fps_obj_site[i],fps_obj_expected[i],5) ||
           fps_obj_site[i]+5u>page+si.dwPageSize)goto finish;
        patch[i][0]=0xe8;memcpy(patch[i]+1,&rel,4);
        for(j=0;j<n && pages[j]!=page;++j){}
        if(j==n)pages[n++]=page;
    }
    /* Acquire all pages before changing any instruction. Installation is
     * confined to the game thread at a Flip boundary; no background patcher. */
    for(i=0;i<n;++i){
        if(!VirtualProtect((void *)pages[i],si.dwPageSize,PAGE_EXECUTE_READWRITE,&protection[i]))goto finish;
        ++opened;
    }
    fps_obj_thread=GetCurrentThreadId();
    for(i=0;i<FPS_OBJ_SITES;++i)memcpy((void *)fps_obj_site[i],patch[i],5);
    ok=1;
    for(i=0;i<FPS_OBJ_SITES;++i)
        if(!FlushInstructionCache(GetCurrentProcess(),(void *)fps_obj_site[i],5))ok=0;
    if(!ok){
        for(i=0;i<FPS_OBJ_SITES;++i){
            memcpy((void *)fps_obj_site[i],fps_obj_expected[i],5);
            FlushInstructionCache(GetCurrentProcess(),(void *)fps_obj_site[i],5);
        }
    }
finish:
    while(opened){
        DWORD ignored;--opened;
        if(!VirtualProtect((void *)pages[opened],si.dwPageSize,protection[opened],&ignored))
            fps_timing_log("FPS-OBJECT: WARNING code-page protection restore failed");
    }
    fps_obj_installed=ok;
    fps_timing_log(ok?"FPS-OBJECT: five authenticated CALL observers installed; original calls preserved; Catch Venom only":
                      "FPS-OBJECT: preflight/install refused; no observer sampling");
    return ok;
}
static void fps_obj_reset(void) {
    memset(fps_obj_totals,0,sizeof(fps_obj_totals));
    memset(fps_obj_classes,0,sizeof(fps_obj_classes));
    fps_obj_calls=fps_obj_dropped=fps_obj_class_dropped=fps_obj_frames=0;
}
static void fps_obj_line(long flip,unsigned site,uintptr_t vt,const FPSObjStats *s) {
    char line[512];
    snprintf(line,sizeof(line),
      "FPS-OBJECT: flip=%ld site=%08lX class=%08lX n=%u init=%u gate=%u race=%u "
      "hist=%u,%u,%u,%u,%u,%u,%u,%u,%u stamp_mismatch=%u acc_mismatch=%u",
      flip,(unsigned long)fps_obj_site[site],(unsigned long)vt,s->n,s->init,s->gate,s->race,
      s->hist[0],s->hist[1],s->hist[2],s->hist[3],s->hist[4],s->hist[5],s->hist[6],
      s->hist[7],s->hist[8],s->stamp_mismatch,s->acc_mismatch);
    fps_timing_log(line);
}
static void fps_obj_onflip(long flip,int eligible,int discard,int report) {
    unsigned i;char line[256];
    int was_active=fps_obj_active;
    fps_obj_active=0;
    fps_trigger_wait_flip=flip;
    if(!eligible || discard || !was_active)fps_trigger_wait_reset();
    if(!eligible || discard || !was_active)fps_obj_reset();
    else ++fps_obj_frames;
    if(report && eligible && !discard && fps_obj_calls){
        snprintf(line,sizeof(line),"FPS-OBJECT-WINDOW: flip=%ld frames=%u calls=%u dropped=%u class_dropped=%u",
            flip,fps_obj_frames,fps_obj_calls,fps_obj_dropped,fps_obj_class_dropped);
        fps_timing_log(line);
        for(i=0;i<FPS_OBJ_SITES;++i)
            if(fps_obj_totals[i].n)fps_obj_line(flip,i,0,&fps_obj_totals[i]);
        for(i=0;i<FPS_OBJ_CLASSES;++i)
            if(fps_obj_classes[i].used)fps_obj_line(flip,fps_obj_classes[i].site,
                fps_obj_classes[i].vtable,&fps_obj_classes[i].stats);
        ++fps_obj_windows;fps_obj_reset();
    }
    if(fps_script_trial_active && !fps_obj_install())fps_script_trial_active=0;
    if(eligible && fps_obj_windows<FPS_OBJ_WINDOW_LIMIT && fps_obj_install())
        fps_obj_active=1;
}
#endif
