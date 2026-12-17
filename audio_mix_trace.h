#ifndef SPIDER_AUDIO_MIX_TRACE_H
#define SPIDER_AUDIO_MIX_TRACE_H
/* Issue #202: opt-in passive native mixer observation.
 * All original arguments and return values preserved. No gain, distance,
 * coefficient, allocation, pan, pitch or sample modifications. */
#include <windows.h>
#include <mmsystem.h>
#include <dsound.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint32_t (__cdecl *MixStartFn)(uint32_t,uint32_t,int,int,uint32_t,uint32_t);
typedef void (__cdecl *MixVolumeFn)(unsigned,int);
typedef void (__cdecl *MixUpdateFn)(uint32_t,int,int);
static void (*mix_trace_log)(const char *);
static unsigned mix_trace_start_count,mix_trace_volume_count,mix_trace_spatial_count;
static DWORD mix_trace_last_volume[32],mix_trace_last_spatial[32];
static unsigned mix_trace_volume_seen[32],mix_trace_spatial_seen[32];
static uint32_t mix_trace_last_code[32],mix_trace_spatial_code[32];
static unsigned mix_trace_update_count,mix_trace_other_count;
static int mix_trace_read(uintptr_t addr,void *dst,SIZE_T len) {
    SIZE_T got=0;
    return ReadProcessMemory(GetCurrentProcess(),(const void*)addr,dst,len,&got) && got==len;
}
static int mix_trace_voice(unsigned slot,uint32_t *code,uint16_t *gain,uint16_t *coeff) {
    uintptr_t base;
    unsigned char active;
    if(slot>=32u)return 0;
    base=0x618746u+40u*slot;
    return mix_trace_read(base+4,&active,1) && active &&
        mix_trace_read(base,gain,2) && mix_trace_read(base+2,coeff,2) &&
        mix_trace_read(base+14,code,4);
}
static unsigned mix_trace_global(void) {
    uint16_t global=0;
    mix_trace_read(0x6b482cu,&global,2);
    return global;
}
static void mix_trace_emit_start(const char *kind,uint32_t code,uint32_t pitch,
                                 int left,int right,uint32_t param,uint32_t coeff,uint32_t result) {
    char line[256];
    if(!mix_trace_log || mix_trace_start_count>=512u)return;
    ++mix_trace_start_count;
    snprintf(line,sizeof(line),
        "AUDIO-MIX: %s code=%08lX pitch=%lu L=%d R=%d param=%08lX coeff=%lu global=%u result=%08lX",
        kind,(unsigned long)code,(unsigned long)pitch,left,right,(unsigned long)param,
        (unsigned long)coeff,mix_trace_global(),(unsigned long)result);
    mix_trace_log(line);
}
static uint32_t __cdecl mix_trace_start_plain(uint32_t code,uint32_t pitch,int left,int right,uint32_t param,uint32_t coeff) {
    uint32_t result=((MixStartFn)(uintptr_t)0x472490u)(code,pitch,left,right,param,coeff);
    mix_trace_emit_start("START-PLAIN",code,pitch,left,right,param,coeff,result);
    return result;
}
static uint32_t __cdecl mix_trace_start_pos(uint32_t code,uint32_t pitch,int left,int right,uint32_t param,uint32_t coeff) {
    uint32_t result=((MixStartFn)(uintptr_t)0x472490u)(code,pitch,left,right,param,coeff);
    mix_trace_emit_start("START-POS",code,pitch,left,right,param,coeff,result);
    return result;
}
/* Read back the live secondary buffer, on the same thread immediately
 * after the original SetVolume wrapper. No vtable patch, no cursor or
 * playback changes. Never report GetVolume as measured speaker output. */
static void mix_trace_readback(const char *kind,unsigned slot,uint32_t code,int volume) {
    IDirectSoundBuffer *buf=NULL,*primary=NULL;
    LONG actual=0,pan=0;
    DWORD status=0,cursor=0,write=0;
    HRESULT hv,hs,hp,hc;
    char line[320];
    if(slot>=32u ||
       !mix_trace_read(0x6bbd50u+12u*slot,&buf,sizeof(buf)) ||
       !mix_trace_read(0x6bbf1cu,&primary,sizeof(primary)) ||
       !buf || buf==primary)return;
    hv=buf->lpVtbl->GetVolume(buf,&actual);
    hs=buf->lpVtbl->GetStatus(buf,&status);
    hp=buf->lpVtbl->GetPan(buf,&pan);
    hc=buf->lpVtbl->GetCurrentPosition(buf,&cursor,&write);
    snprintf(line,sizeof(line),
        "AUDIO-MIX-DS: %s slot=%u code=%08lX expected=%d actual=%ld volume-hr=%08lX status=%08lX status-hr=%08lX pan=%ld pan-hr=%08lX cursor=%lu cursor-hr=%08lX",
        kind,slot,(unsigned long)code,(volume-255)*39,(long)actual,
        (unsigned long)(uint32_t)hv,(unsigned long)status,(unsigned long)(uint32_t)hs,
        (long)pan,(unsigned long)(uint32_t)hp,(unsigned long)cursor,(unsigned long)(uint32_t)hc);
    mix_trace_log(line);
}

static void mix_trace_emit_volume(const char *kind,unsigned slot,int volume,int throttle) {
    uint32_t code;uint16_t gain,coeff;
    char line[330];DWORD now;unsigned char loop=0;
    if(!mix_trace_log || slot>=32u || (throttle?mix_trace_update_count>=1800u:mix_trace_other_count>=900u) ||
       !mix_trace_voice(slot,&code,&gain,&coeff))return;
    now=GetTickCount();
    if(throttle && mix_trace_volume_seen[slot] && mix_trace_last_code[slot]==code &&
       (DWORD)(now-mix_trace_last_volume[slot])<1000u)return;
    mix_trace_volume_seen[slot]=1;mix_trace_last_volume[slot]=now;
    mix_trace_last_code[slot]=code;
    if(throttle)++mix_trace_update_count;else ++mix_trace_other_count;
    mix_trace_read(0x61874bu+40u*slot,&loop,1);
    ++mix_trace_volume_count;
    snprintf(line,sizeof(line),
        "AUDIO-MIX: %s slot=%u code=%08lX stored-gain=%d coeff=%u global=%u volume-byte=%d requested-ds-hundredths-dB=%d ms=%lu loop=%u",
        kind,slot,(unsigned long)code,(int)(int16_t)gain,(unsigned)coeff,
        mix_trace_global(),volume, (volume>=0 && volume<=255)?(volume-255)*39:0,(unsigned long)now,(unsigned)loop);
    mix_trace_log(line);
    mix_trace_readback(kind,slot,code,volume);
}
#define MIX_VOLUME_WRAPPER(name,kind,throttle) \
static void __cdecl name(unsigned slot,int volume) { \
    ((MixVolumeFn)(uintptr_t)0x5042f0u)(slot,volume); \
    mix_trace_emit_volume(kind,slot,volume,throttle); \
}
MIX_VOLUME_WRAPPER(mix_trace_volume_start,"VOLUME-START",0)
MIX_VOLUME_WRAPPER(mix_trace_volume_update,"VOLUME-UPDATE",1)
MIX_VOLUME_WRAPPER(mix_trace_volume_mute,"VOLUME-MUTE",0)
MIX_VOLUME_WRAPPER(mix_trace_volume_resume,"VOLUME-RESUME",0)
#undef MIX_VOLUME_WRAPPER

static void __cdecl mix_trace_spatial(uint32_t mask,int left,int right) {
    unsigned slot;
    ((MixUpdateFn)(uintptr_t)0x471d40u)(mask,left,right);
    if(!mix_trace_log || mix_trace_spatial_count>=1200u)return;
    for(slot=0;slot<32u;slot++)if(mask&(UINT32_C(1)<<slot)) {
        uint32_t code,packed;uint16_t gain,coeff;DWORD now;char line[240];
        if(!mix_trace_voice(slot,&code,&gain,&coeff) ||
           !mix_trace_read(0x61909cu+4u*slot,&packed,4))continue;
        now=GetTickCount();
        if(mix_trace_spatial_seen[slot] && mix_trace_spatial_code[slot]==code && (DWORD)(now-mix_trace_last_spatial[slot])<1000u)continue;
        mix_trace_spatial_code[slot]=code;
        mix_trace_spatial_seen[slot]=1;mix_trace_last_spatial[slot]=now;
        if(mix_trace_spatial_count++>=1200u)break;
        snprintf(line,sizeof(line),
            "AUDIO-MIX: SPATIAL slot=%u code=%08lX L=%d R=%d voice-coeff=%u positional-coeff=%u distance-param=%u global=%u ms=%lu",
            slot,(unsigned long)code,left,right,(unsigned)coeff,(unsigned)(packed>>16),
            (unsigned)(packed&0xffffu),mix_trace_global(),(unsigned long)now);
        mix_trace_log(line);
    }
}

/* Observe original near/far and native calculated L/R, not a DC trial.
 * The next SPATIAL update on the same thread may identify the slot;
 * these sampled distance rows alone do not identify a source. */
typedef uint32_t (__cdecl *MixDistanceFn)(const int32_t *,int,int);
static DWORD mix_distance_last[2];
static unsigned mix_distance_count[2];
static uint32_t mix_distance_call(const int32_t *position,int near_distance,
                                  int far_distance,unsigned phase) {
    uint32_t result=((MixDistanceFn)(uintptr_t)0x4e6d90u)(position,near_distance,far_distance);
    DWORD now=GetTickCount();
    if(mix_trace_log && mix_distance_count[phase]<256u &&
       (!mix_distance_count[phase] || (DWORD)(now-mix_distance_last[phase])>=1000u)) {
        char line[240];
        mix_distance_count[phase]++;
        mix_distance_last[phase]=now;
        snprintf(line,sizeof(line),
            "AUDIO-MIX-DISTANCE: %s ms=%lu near=%d far=%d L=%u R=%u",
            phase?"UPDATE":"START",(unsigned long)now,near_distance,far_distance,
            (unsigned)(result&0xffffu),(unsigned)(result>>16));
        mix_trace_log(line);
    }
    return result;
}
static uint32_t __cdecl mix_distance_start(const int32_t *position,int near_distance,int far_distance) {
    return mix_distance_call(position,near_distance,far_distance,0u);
}
static uint32_t __cdecl mix_distance_update(const int32_t *position,int near_distance,int far_distance) {
    return mix_distance_call(position,near_distance,far_distance,1u);
}

/* All eleven original rel32 CALLs are preflighted before any write.
 * Protect each distinct page exactly once and roll back on failure. */
static int mix_trace_install(void (*logger)(const char *)) {
    static const uintptr_t sites[]={0x471d2fu,0x471fc7u,0x472094u,0x471e5du,
        0x4721d1u,0x4722d9u,0x472817u,0x47283bu,0x472856u,0x471f4au,0x47204du};
    static const BYTE expected[][5]={
        {0xe8,0x5c,0x07,0x00,0x00},{0xe8,0xc4,0x04,0x00,0x00},
        {0xe8,0xa7,0xfc,0xff,0xff},{0xe8,0x8e,0x24,0x09,0x00},
        {0xe8,0x1a,0x21,0x09,0x00},{0xe8,0x12,0x20,0x09,0x00},
        {0xe8,0xd4,0x1a,0x09,0x00},{0xe8,0xb0,0x1a,0x09,0x00},
        {0xe8,0x95,0x1a,0x09,0x00},{0xe8,0x41,0x4e,0x07,0x00},{0xe8,0x3e,0x4d,0x07,0x00}};
    const uintptr_t hooks[]={(uintptr_t)mix_trace_start_plain,(uintptr_t)mix_trace_start_pos,
        (uintptr_t)mix_trace_spatial,(uintptr_t)mix_trace_volume_update,
        (uintptr_t)mix_trace_volume_mute,(uintptr_t)mix_trace_volume_resume,
        (uintptr_t)mix_trace_volume_start,(uintptr_t)mix_trace_volume_start,(uintptr_t)mix_trace_volume_start,
        (uintptr_t)mix_distance_start,(uintptr_t)mix_distance_update};
    uintptr_t pages[11];DWORD old[11],discard;BYTE patches[11][5],actual[5];
    SYSTEM_INFO si;unsigned i,j,n=0,protected_count=0;int ok=1;
    if(!logger || sizeof(void*)!=4 || (uintptr_t)GetModuleHandleA(NULL)!=0x400000u)return 0;
    GetSystemInfo(&si);
    if(!si.dwPageSize || (si.dwPageSize&(si.dwPageSize-1u)))return 0;
    for(i=0;i<11u;i++) {
        uintptr_t page=sites[i]&~((uintptr_t)si.dwPageSize-1u);
        uint32_t relative=(uint32_t)(hooks[i]-(sites[i]+5u));
        if(sites[i]+4u-page>=si.dwPageSize ||
           !mix_trace_read(sites[i],actual,5) || memcmp(actual,expected[i],5)) {
            logger("AUDIO-MIX: refused original CALL signature; native audio unchanged");
            return 0;
        }
        patches[i][0]=0xe8;memcpy(patches[i]+1,&relative,4);
        for(j=0;j<n && pages[j]!=page;j++){}
        if(j==n)pages[n++]=page;
    }
    for(i=0;i<n;i++) {
        if(!VirtualProtect((void*)pages[i],si.dwPageSize,PAGE_EXECUTE_READWRITE,&old[i]))break;
        ++protected_count;
    }
    if(protected_count!=n) {
        while(protected_count) {
            --protected_count;
            VirtualProtect((void*)pages[protected_count],si.dwPageSize,old[protected_count],&discard);
        }
        logger("AUDIO-MIX: refused page protection; native audio unchanged");
        return 0;
    }
    for(i=0;i<11u;i++)memcpy((void*)sites[i],patches[i],5);
    for(i=0;i<11u;i++)
        if(memcmp((const void*)sites[i],patches[i],5) ||
           !FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5))ok=0;
    if(!ok)for(i=0;i<11u;i++) {
        memcpy((void*)sites[i],expected[i],5);
        FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5);
    }
    for(i=n;i>0;i--)
        if(!VirtualProtect((void*)pages[i-1u],si.dwPageSize,old[i-1u],&discard))
            logger("AUDIO-MIX: warning restoring code-page protection");
    if(!ok) {
        logger("AUDIO-MIX: verification failed; original calls restored");
        return 0;
    }
    mix_trace_log=logger;
    logger("AUDIO-MIX: PASSIVE eleven CALLs verified; original PC gain and distance unchanged; 1800 updates, 900 other volume events");
    return 1;
}
#endif
