#ifndef SPIDER_FPS_BANK_GLASS_WAIT_H
#define SPIDER_FPS_BANK_GLASS_WAIT_H
#include "bank_glass_wait_model.h"

/* Bank Approach: authenticated class 402 command-list CALL only.
 * Capture the native freshly initialized wait before 0x469510 can
 * consume elapsed ticks. The original interpreter still runs once.
 * No player inputs, animation, asset bytes, auxiliary clock or shatter
 * function are modified. No actor pointer survives the call. */
typedef void (__attribute__((fastcall)) *FPSBankGlassCall)(void *,void *,const void *);
static FPSBankGlassCall const fps_bank_glass_original=(FPSBankGlassCall)(uintptr_t)0x404fd0u;
static int fps_bank_glass_attempted,fps_bank_glass_installed,fps_bank_glass_active;
static DWORD fps_bank_glass_thread;
static long fps_bank_glass_flip;
static unsigned fps_bank_glass_reports;
static uint32_t fps_bank_glass_resource;
typedef struct FPSBankGlassCandidate {
    uint32_t resource,node,start,end,arena_low,arena_high;
} FPSBankGlassCandidate;

static uint32_t fps_bank_glass_u32(const BYTE *p){
    uint32_t v;memcpy(&v,p,4);return v;
}
static uint16_t fps_bank_glass_u16(const BYTE *p){
    uint16_t v;memcpy(&v,p,2);return v;
}
static int fps_bank_glass_candidate(uint32_t resource,FPSBankGlassCandidate *out){
    FPSBankGlassCandidate c={0};
    uint32_t bounds[4],trg[3],head[3],pair[2],offset,hash=2166136261u;
    BYTE raw[50];
    unsigned i;
    if(!resource || !fps_timing_read(0x6b4668u,trg,sizeof(trg)) ||
       trg[0]!=resource || !spider_bank_glass_node(trg[2],&c.node,&offset) ||
       !fps_timing_read(0x60d214u,bounds,sizeof(bounds)) ||
       bounds[2]>=bounds[3] || bounds[3]-bounds[2]>0x2000000u ||
       resource<bounds[2] || resource>=bounds[3] || (resource&3u) ||
       bounds[3]-resource<offset+sizeof(raw) || trg[1]!=resource+12u ||
       !fps_timing_read(resource,head,sizeof(head)) ||
       head[0]!=0x4752545fu || head[1]!=0x10002u || head[2]!=trg[2] ||
       !fps_timing_read(trg[1]+4u*c.node,pair,sizeof(pair)) ||
       pair[0]!=resource+offset || pair[1]!=pair[0]+sizeof(raw) ||
       !fps_timing_read(pair[0],raw,sizeof(raw)))return 0;
    for(i=0;i<sizeof(raw);++i)hash=(hash^raw[i])*16777619u;
    /* Whole-node fingerprint of the original shared glass object;
     * no game node bytes are included in this patch. */
    if(hash!=0xcc85ae90u)return 0;
    c.resource=resource;c.start=pair[0];c.end=pair[1];
    c.arena_low=bounds[2];c.arena_high=bounds[3];*out=c;
    return 1;
}
static int fps_bank_glass_actor(const FPSBankGlassCandidate *c,uintptr_t actor,BYTE body[0x2b8]){
    uint32_t mode=1,g1=1,g2=1;
    BYTE skip=1;
    if(actor<c->arena_low || actor>=c->arena_high || (actor&31u) ||
       c->arena_high-actor<0x2b8u ||
       !fps_timing_read(0x60cfa4u,&mode,4) || mode ||
       !fps_timing_read(0x5fae98u,&g1,4) || g1 ||
       !fps_timing_read(0x60cfb0u,&g2,4) || g2 ||
       !fps_timing_read(0x60cfc4u,&skip,1) || skip ||
       !fps_timing_read(actor,body,0x2b8u) ||
       fps_bank_glass_u32(body)!=0x53bc10u ||
       fps_bank_glass_u16(body+0x38u)!=402u ||
       fps_bank_glass_u16(body+0xdeu)!=c->node ||
       body[0x20cu]!=1u)return 0;
    return 1;
}
static void fps_bank_glass_log(const char *event,uint32_t node,uint32_t frames,
    uint32_t ticks,uint32_t applied){
    uint32_t tick=0;char line[256];
    if(!fps_timing_enabled || fps_bank_glass_reports>=64u)return;
    ++fps_bank_glass_reports;
    fps_timing_read(0x6b4ca8u,&tick,4);
    snprintf(line,sizeof(line),"FPS-BANK-GLASS: %s node=%u flip_before=%ld tick=%u frame_wait=%u tick_wait=%u applied=%u mode=%s",
        event,node,fps_bank_glass_flip,tick,frames,ticks,applied,
        fps_timing_script_trial?"adjust":"observe");
    fps_timing_log(line);
}
static void __attribute__((fastcall)) fps_bank_glass_hook(void *p,void *d,const void *commands){
    FPSBankGlassCandidate before,after;
    BYTE body[0x2b8];
    uintptr_t actor=(uintptr_t)p,ip=(uintptr_t)commands,field;
    uint32_t replacement=0,current=0;
    MEMORY_BASIC_INFORMATION mbi;
    int eligible=0;
    if(fps_bank_glass_active && GetCurrentThreadId()==fps_bank_glass_thread &&
       fps_bank_glass_candidate(fps_bank_glass_resource,&before) &&
       fps_bank_glass_actor(&before,actor,body) &&
       ip>=before.start && ip<=before.end-8u && !(ip&1u) &&
       fps_bank_glass_u32(body+0x24cu)==ip &&
       !fps_bank_glass_u32(body+0x230u) &&
       !fps_bank_glass_u32(body+0x2b0u) &&
       !fps_bank_glass_u32(body+0x2b4u)){
        eligible=ip<before.end-8u;
        if(!eligible)fps_bank_glass_log("shatter-dispatch",before.node,0,0,0);
    }
    fps_bank_glass_original(p,d,commands);
    if(!eligible ||
       !fps_bank_glass_candidate(before.resource,&after) ||
       memcmp(&before,&after,sizeof(before)) ||
       !fps_bank_glass_actor(&after,actor,body) ||
       fps_bank_glass_u32(body+0x24cu)!=after.end-8u ||
       !spider_bank_glass_wait_plan(fps_bank_glass_u32(body+0x230u),
           fps_bank_glass_u32(body+0x2b0u),fps_bank_glass_u32(body+0x2b4u),&replacement))
        return;
    if(!fps_timing_script_trial){
        fps_bank_glass_log("wait-init",after.node,50,140,50);
        return;
    }
    field=actor+0x230u;
    /* Only the fresh frame countdown may be changed. Preserve the native
     * auxiliary elapsed-time counter and the original interpreter cursor. */
    if(!fps_timing_read(field,&current,4) || current!=50u ||
       VirtualQuery((void*)field,&mbi,sizeof(mbi))!=sizeof(mbi) ||
       mbi.State!=MEM_COMMIT || mbi.Protect!=PAGE_READWRITE ||
       field<(uintptr_t)mbi.BaseAddress || mbi.RegionSize<4u ||
       field-(uintptr_t)mbi.BaseAddress>mbi.RegionSize-4u){
        fps_bank_glass_log("wait-refused",after.node,50,140,50);
        return;
    }
    *(volatile uint32_t*)field=replacement;
    fps_bank_glass_log("wait-init",after.node,50,140,replacement);
}
static int fps_bank_glass_install(void){
    static const BYTE context[32]={
        0x86,0x30,0x02,0x00,0x00,0xeb,0x0e,0x8b,0x96,0x4c,0x02,0x00,0x00,0x8b,0xce,0x52,
        0xe8,0xca,0xbd,0xf9,0xff,0xf6,0x86,0x18,0x02,0x00,0x00,0x01,0x0f,0x84,0xff,0x00};
    static const BYTE entry[16]={
        0x8b,0x44,0x24,0x04,0x56,0x8b,0xf1,0x57,0x89,0x86,0x4c,0x02,0x00,0x00,0x66,0x81};
    static const BYTE frame_wait[22]={
        0x8b,0x86,0x30,0x02,0x00,0x00,0x3b,0xc3,0x74,0x09,0x48,0x89,0x86,0x30,0x02,0x00,0x00,0xeb,0x0e,0x8b,0x96,0x4c};
    static const BYTE bank_wait[32]={
        0xe8,0x63,0x85,0x0d,0x00,0x3d,0x02,0x01,0x00,0x00,0x75,0x19,0x66,0x81,0x7e,0x38,
        0x92,0x01,0x75,0x11,0x8d,0x44,0x3f,0x28,0x89,0x86,0xb0,0x02,0x00,0x00,0x33,0xc0};
    static const BYTE elapsed_wait[32]={
        0x8b,0x86,0xb0,0x02,0x00,0x00,0x3b,0xc5,0x74,0x38,0x8b,0x8e,0x80,0x00,0x00,0x00,
        0x3b,0xc8,0x73,0x19,0x39,0xae,0x30,0x02,0x00,0x00,0x74,0x11,0x2b,0xc1,0x5f,0x89};
    static const BYTE wait_store[16]={
        0x89,0xbe,0x30,0x02,0x00,0x00,0xe8,0xa2,0x87,0x0d,0x00,0x3d,0x03,0x08,0x00,0x00};
    static const BYTE wait_clear[16]={
        0x89,0xae,0x30,0x02,0x00,0x00,0x89,0xae,0xb0,0x02,0x00,0x00,0x5f,0x5e,0x5d,0x83};
    static const BYTE shatter_call[17]={
        0x53,0x53,0x56,0xe8,0xdd,0x34,0x02,0x00,0x83,0xc4,0x0c,0x33,0xc0,0x5f,0x5e,0x5b,0x83};
    const uintptr_t site=0x469201u;
    DWORD protection,ignored;uint32_t rel;
    BYTE patch[5]={0xe8,0,0,0,0};
    int ok=0;
    if(fps_bank_glass_attempted)return fps_bank_glass_installed;
    fps_bank_glass_attempted=1;
    if(!fps_timing_sig(site-16u,context,sizeof(context)) ||
       !fps_timing_sig(0x404fd0u,entry,sizeof(entry)) ||
       !fps_timing_sig(0x4691e5u,frame_wait,sizeof(frame_wait)) ||
       !fps_timing_sig(0x406208u,bank_wait,sizeof(bank_wait)) ||
       !fps_timing_sig(0x404d6eu,elapsed_wait,sizeof(elapsed_wait)) ||
       !fps_timing_sig(0x405fc3u,wait_store,sizeof(wait_store)) ||
       !fps_timing_sig(0x404d9bu,wait_clear,sizeof(wait_clear)) ||
       !fps_timing_sig(0x469b0bu,shatter_call,sizeof(shatter_call)))goto done;
    rel=(uint32_t)((uintptr_t)fps_bank_glass_hook-(site+5u));
    memcpy(patch+1,&rel,4);
    if(!VirtualProtect((void*)site,5,PAGE_EXECUTE_READWRITE,&protection))goto done;
    fps_bank_glass_thread=GetCurrentThreadId();
    memcpy((void*)site,patch,5);
    ok=FlushInstructionCache(GetCurrentProcess(),(void*)site,5)!=0;
    if(!ok){
        memcpy((void*)site,context+16,5);
        FlushInstructionCache(GetCurrentProcess(),(void*)site,5);
    }
    if(!VirtualProtect((void*)site,5,protection,&ignored))
        fps_timing_log("FPS-BANK-GLASS: warning: page protection not restored");
done:
    fps_bank_glass_installed=ok;
    fps_timing_log(ok?"FPS-BANK-GLASS: authenticated class-402 CALL installed":
        "FPS-BANK-GLASS: refused native signatures/install; glass wait unchanged");
    return ok;
}
static void fps_bank_glass_onflip(long flip,int eligible,uint32_t resource){
    FPSBankGlassCandidate c;
    fps_bank_glass_active=0;fps_bank_glass_flip=flip;
    if(!eligible || fps_timing_heading_trial ||
       (!fps_timing_script_trial && (!fps_timing_enabled || fps_bank_glass_reports>=64u)) ||
       (fps_bank_glass_attempted && !fps_bank_glass_installed))return;
    /* A reused resource address is NOT proof of identity. The actual
     * CALL hook always authenticates the current live node again. */
    if(fps_bank_glass_installed && resource==fps_bank_glass_resource){
        fps_bank_glass_active=1;return;
    }
    if(fps_bank_glass_candidate(resource,&c) && fps_bank_glass_install()){
        fps_bank_glass_resource=resource;fps_bank_glass_active=1;
    }
}
#endif
