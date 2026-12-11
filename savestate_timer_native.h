#ifndef SPIDER_SAVESTATE_TIMER_NATIVE_H
#define SPIDER_SAVESTATE_TIMER_NATIVE_H
#include "savestate_timer_lease.h"
/* Opt-in only. Imported fix.dll is process-lifetime in the supported
 * unified launcher. The launcher checks the retail SHA before resuming.
 * Never redirect a registered multimedia callback at runtime. */
static SpiderTimerLease spider_state_timer_gate;
static int spider_state_timer_requested,spider_state_timer_installed;
typedef void (CALLBACK *SpiderStateTimerCallback)(UINT,UINT,DWORD_PTR,DWORD_PTR,DWORD_PTR);
static SpiderStateTimerCallback const spider_state_timer_original=
    (SpiderStateTimerCallback)(uintptr_t)0x511130u;

static void CALLBACK spider_state_timer_callback(UINT id,UINT msg,DWORD_PTR user,
                                                DWORD_PTR one,DWORD_PTR two){
    if(!spider_timer_callback_begin(&spider_state_timer_gate))return;
    spider_state_timer_original(id,msg,user,one,two);
    spider_timer_callback_end(&spider_state_timer_gate);
}

/* Deliberate, minimal exception to the inert unified DllMain policy.
 * No INI/files/logs, no module loads, no threads, no waiting. The
 * child-only marker is set by the hash-checking launcher. Exact retail
 * signatures and zero timer ID/pointer must still pass locally.
 * Patch ONLY the immediate callback address before native registration. */
static inline void spider_state_timer_early_attach(void){
#ifdef SPIDER_UNIFIED_FIX
    static const BYTE setup[32]={
        0x89,0x0d,0x9c,0xb4,0xad,0x00,0xc7,0x05,0xa8,0xb4,0xad,0x00,0x30,0x11,0x51,0x00,
        0x76,0x1c,0x68,0x28,0x8f,0x56,0x00,0x6a,0x00,0xe8,0x04,0x05,0xef,0xff,0xa1,0xa0};
    static const BYTE callback[32]={
        0xa1,0xd8,0xb4,0xad,0x00,0x83,0xec,0x08,0x85,0xc0,0x56,0x75,0x72,0x8b,0x44,0x24,
        0x18,0xc7,0x44,0x24,0x08,0x00,0x00,0x00,0x00,0x8b,0x48,0x04,0x89,0x4c,0x24,0x04};
    static const BYTE registration[32]={
        0x8b,0x15,0xa8,0xb4,0xad,0x00,0x6a,0x01,0x68,0x98,0xb4,0xad,0x00,0x52,0x50,0x51,
        0xff,0x15,0xd8,0xb1,0x53,0x00,0xa3,0x98,0xb4,0xad,0x00,0xa1,0x9c,0xb4,0xad,0x00};
    const uintptr_t operand=0x51109au;
    char opt[2]={0};
    DWORD protection,ignored;
    uint32_t timer_id=1,registered=1;
    const uint32_t original=0x511130u;
    const uint32_t replacement=(uint32_t)(uintptr_t)spider_state_timer_callback;
    if(GetEnvironmentVariableA("SPIDERMAN2K1FIX_STATE_TIMER_GATE",opt,sizeof(opt))!=1 ||
       opt[0]!='1')return;
    spider_state_timer_requested=1;
    if(sizeof(void*)!=4 || (uintptr_t)GetModuleHandleA(NULL)!=0x400000u ||
       !fps_timing_sig(0x51108eu,setup,sizeof(setup)) ||
       !fps_timing_sig(0x511130u,callback,sizeof(callback)) ||
       !fps_timing_sig(0x5110bcu,registration,sizeof(registration)) ||
       !fps_timing_read(0xadb498u,&timer_id,4) || timer_id ||
       !fps_timing_read(0xadb4a8u,&registered,4) || registered)return;
    if(!VirtualProtect((void*)operand,4,PAGE_EXECUTE_READWRITE,&protection))return;
    memcpy((void*)operand,&replacement,4);
    if(!FlushInstructionCache(GetCurrentProcess(),(void*)operand,4)){
        memcpy((void*)operand,&original,4);
        FlushInstructionCache(GetCurrentProcess(),(void*)operand,4);
        VirtualProtect((void*)operand,4,protection,&ignored);
        return;
    }
    if(!VirtualProtect((void*)operand,4,protection,&ignored)){
        memcpy((void*)operand,&original,4);
        FlushInstructionCache(GetCurrentProcess(),(void*)operand,4);
        VirtualProtect((void*)operand,4,protection,&ignored);
        return;
    }
    spider_state_timer_installed=1;
#endif
}
static int spider_state_timer_ready(void){
    uint32_t id=0,registered=0;
    return spider_state_timer_installed &&
        fps_timing_read(0xadb498u,&id,4) && id &&
        fps_timing_read(0xadb4a8u,&registered,4) &&
        registered==(uint32_t)(uintptr_t)spider_state_timer_callback &&
        spider_timer_load(&spider_state_timer_gate.entered)!=0;
}
/* Compare launcher/attach intent against the validated runtime INI.
 * A request from either side forbids silent fallback to an unleased
 * copy. Startup reporting is observational; never install a late hook. */
static void spider_state_timer_report_startup(int ini_requested){
    char line[256];
    int early_requested=spider_state_timer_requested;
    if(ini_requested)spider_state_timer_requested=1;
    snprintf(line,sizeof(line),
        "SAVESTATE-TIMER: startup ini_requested=%d early_requested=%d installed=%d ready=%d; %s",
        ini_requested,early_requested,spider_state_timer_installed,spider_state_timer_ready(),
        spider_state_timer_requested?"guarded copies require active lease":"unleased diagnostic copies only");
    fps_timing_log(line);
}
#endif
