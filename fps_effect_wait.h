#ifndef SPIDER_FPS_EFFECT_WAIT_H
#define SPIDER_FPS_EFFECT_WAIT_H
#include "effect_wait_x86.h"
#include "effect_wait_policy.h"

/* Install both native corrections together before gameplay, independent
 * of timing diagnostics and the class-203 30 FPS correction. No per-level identity or asset is involved.
 * Open both pages before writing either instruction and restore both
 * original instructions if the instruction-cache flush fails. */
static int fps_effect_wait_install(void (*logger)(const char *)){
    static const BYTE wait_init[32]={
        0xe8,0x63,0x85,0x0d,0x00,0x3d,0x02,0x01,0x00,0x00,0x75,0x19,0x66,0x81,0x7e,0x38,
        0x92,0x01,0x75,0x11,0x8d,0x44,0x3f,0x28,0x89,0x86,0xb0,0x02,0x00,0x00,0x33,0xc0};
    static const BYTE frame_wait[22]={
        0x8b,0x86,0x30,0x02,0x00,0x00,0x3b,0xc3,0x74,0x09,0x48,0x89,0x86,0x30,0x02,0x00,0x00,0xeb,0x0e,0x8b,0x96,0x4c};
    static const BYTE elapsed_wait[32]={
        0x8b,0x86,0xb0,0x02,0x00,0x00,0x3b,0xc5,0x74,0x38,0x8b,0x8e,0x80,0x00,0x00,0x00,
        0x3b,0xc8,0x73,0x19,0x39,0xae,0x30,0x02,0x00,0x00,0x74,0x11,0x2b,0xc1,0x5f,0x89};
    static const BYTE wait_clear[16]={
        0x89,0xae,0x30,0x02,0x00,0x00,0x89,0xae,0xb0,0x02,0x00,0x00,0x5f,0x5e,0x5d,0x83};
    static const BYTE effect_update[30]={
        0x8b,0x8e,0xb0,0x02,0x00,0x00,0x66,0x89,0x50,0x04,0x8b,0x86,0xb4,0x02,0x00,0x00,
        0x0b,0xc1,0x74,0x10,0x6a,0x00,0x8b,0xce,0xe8,0x02,0xb7,0xf9,0xff,0x5f};
    static const BYTE ordinary_wait[14]={
        0x8d,0x0c,0x3f,0x89,0x8e,0xb0,0x02,0x00,0x00,0x33,0xc0,0xe9,0x83,0x08};
    const uintptr_t init_site=0x406220u,dec_site=0x4691efu;
    BYTE init_patch[6]={0xe8,0,0,0,0,0x90};
    BYTE dec_patch[7]={0xe8,0,0,0,0,0x90,0x90};
    DWORD init_prot,dec_prot,ignored;
    uint32_t rel;
    static int attempted,installed;
    int a=0,b=0;
    if(attempted)return installed;
    attempted=1;
    if(!fps_timing_native_supported() ||
       !fps_timing_sig(0x406208u,wait_init,sizeof(wait_init)) ||
       !fps_timing_sig(0x40622du,ordinary_wait,sizeof(ordinary_wait)) ||
       !fps_timing_sig(0x4691e5u,frame_wait,sizeof(frame_wait)) ||
       !fps_timing_sig(0x404d6eu,elapsed_wait,sizeof(elapsed_wait)) ||
       !fps_timing_sig(0x404d9bu,wait_clear,sizeof(wait_clear)) ||
       !fps_timing_sig(0x469531u,effect_update,sizeof(effect_update)))goto done;
    rel=(uint32_t)((uintptr_t)spider_effect_wait_extended-(init_site+5u));
    memcpy(init_patch+1,&rel,4);
    rel=(uint32_t)((uintptr_t)spider_effect_wait_decrement-(dec_site+5u));
    memcpy(dec_patch+1,&rel,4);
    if(!VirtualProtect((void*)init_site,sizeof(init_patch),PAGE_EXECUTE_READWRITE,&init_prot))goto done;
    if(!VirtualProtect((void*)dec_site,sizeof(dec_patch),PAGE_EXECUTE_READWRITE,&dec_prot))goto restore_init;
    memcpy((void*)init_site,init_patch,sizeof(init_patch));
    memcpy((void*)dec_site,dec_patch,sizeof(dec_patch));
    a=FlushInstructionCache(GetCurrentProcess(),(void*)init_site,sizeof(init_patch))!=0;
    b=FlushInstructionCache(GetCurrentProcess(),(void*)dec_site,sizeof(dec_patch))!=0;
    if(!a || !b){
        memcpy((void*)init_site,wait_init+24,sizeof(init_patch));
        memcpy((void*)dec_site,frame_wait+10,sizeof(dec_patch));
        FlushInstructionCache(GetCurrentProcess(),(void*)init_site,sizeof(init_patch));
        FlushInstructionCache(GetCurrentProcess(),(void*)dec_site,sizeof(dec_patch));
    }else installed=1;
    if(!VirtualProtect((void*)dec_site,sizeof(dec_patch),dec_prot,&ignored))
        logger("FPS-EFFECT-WAIT: warning: decrement page protection not restored");
restore_init:
    if(!VirtualProtect((void*)init_site,sizeof(init_patch),init_prot,&ignored))
        logger("FPS-EFFECT-WAIT: warning: init page protection not restored");
done:
    logger(installed?"FPS-EFFECT-WAIT: native stationary dual-clock correction installed (>20 FPS or uncapped)":
        "FPS-EFFECT-WAIT: refused native signatures/install; original waits unchanged");
    return installed;
}
/* Use the exact validated limit passed to the actual DirectDraw limiter. */
static int SpiderEffectWait_Init(unsigned fps_limit,void (*logger)(const char *)){
    if(!logger)return 0;
    if(!spider_effect_wait_requested(fps_limit)){
        logger("FPS-EFFECT-WAIT: disabled; native stationary waits unchanged (cap <=20 FPS)");
        return 0;
    }
    return fps_effect_wait_install(logger);
}
#endif
