#ifndef SPIDER_AUDIO_MIX_TRACE_H
#define SPIDER_AUDIO_MIX_TRACE_H
/* Issue #202. Temporary Log=1-only combined positional mixer trial.
 * Restore Dreamcast far distance D instead of PC 2*D at native start/update,
 * and re-enable the previously tested 1024/2048 positional loop coefficients.
 * Independent environment switches retain baseline and isolated trials.
 * Samples, pan, pitch, allocation and game-owned gain fields unchanged.
 * Called only after supported_exe(). Verified CALL sites, never a global
 * DirectSound hook. Native functions are called exactly once. */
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
static BYTE mix_trial_lut[256];
static int mix_trial_ready;
typedef struct { DWORD thread; uint32_t code, coeff; } MixTrialOwner;
static MixTrialOwner mix_trial_pending,mix_trial_voices[32];

static int mix_trace_read(uintptr_t addr,void *dst,SIZE_T len) {
    SIZE_T got=0;
    return ReadProcessMemory(GetCurrentProcess(),(const void*)addr,dst,len,&got) && got==len;
}
static int mix_trace_voice(unsigned slot,uint32_t *code,uint16_t *gain,uint16_t *coeff) {
    uintptr_t base;
    unsigned char active,loop;
    if(slot>=32u)return 0;
    base=0x618746u+40u*slot;
    return mix_trace_read(base+4,&active,1) && active &&
        mix_trace_read(base+5,&loop,1) && loop &&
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
    if(!mix_trace_log || !(code&0x80000000u) || mix_trace_start_count>=256u)return;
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
    MixTrialOwner previous=mix_trial_pending;
    uint32_t result;
    mix_trial_pending.thread=GetCurrentThreadId();
    mix_trial_pending.code=code;mix_trial_pending.coeff=coeff;
    result=((MixStartFn)(uintptr_t)0x472490u)(code,pitch,left,right,param,coeff);
    mix_trial_pending=previous;
    mix_trace_emit_start("START-POS",code,pitch,left,right,param,coeff,result);
    return result;
}
/* This experiment applies the authored coefficient at the final native
 * volume request, leaving stored gain and pan untouched. In the positional
 * path, stored-gain already includes the global SFX scalar. Resume must
 * not apply that scalar a second time. No changes for neutral or boosted
 * coefficients, non-positional voices, or unexpected native calculations.
 * The order (global first, coefficient second) may differ by rounding
 * from the DC arithmetic; this is NOT a calibrated AICA output model. */
enum { MIX_TRIAL_START, MIX_TRIAL_UPDATE, MIX_TRIAL_MUTE, MIX_TRIAL_RESUME };
static int mix_trial_byte(unsigned gain) {
    unsigned index=gain>>5;
    return 255-(int)mix_trial_lut[index>255u?255u:index];
}
static int mix_trial_volume(unsigned slot,int volume,unsigned kind) {
    uint32_t code,packed;
    uint16_t gain,coeff,global;
    DWORD thread=GetCurrentThreadId();
    MixTrialOwner *owner;
    unsigned adjusted;
    if(slot>=32u)return volume;
    owner=&mix_trial_voices[slot];
    /* Every original start-volume site clears any previous slot identity. */
    if(kind==MIX_TRIAL_START)memset(owner,0,sizeof(*owner));
    if(!mix_trial_ready || kind==MIX_TRIAL_MUTE ||
       !mix_trace_voice(slot,&code,&gain,&coeff) ||
       !(code&0x80000000u) || gain>0x3fffu ||
       (coeff!=1024u && coeff!=2048u))return volume;
    if(kind==MIX_TRIAL_START) {
        if(mix_trial_pending.thread!=thread || mix_trial_pending.code!=code ||
           mix_trial_pending.coeff!=coeff || volume!=mix_trial_byte(gain))return volume;
        *owner=mix_trial_pending;
    } else {
        if(owner->thread!=thread || owner->code!=code || owner->coeff!=coeff ||
           !mix_trace_read(0x61909cu+4u*slot,&packed,4) || (packed>>16)!=coeff)return volume;
    }
    adjusted=((unsigned)gain*coeff)>>12;
    if(kind==MIX_TRIAL_RESUME) {
        if(!mix_trace_read(0x6b482cu,&global,2) || global>0x3fffu ||
           volume!=mix_trial_byte((adjusted*global)>>14))return volume;
    } else if(volume!=mix_trial_byte(gain))return volume;
    return mix_trial_byte(adjusted);
}
/* Read back the live secondary buffer, on the same thread immediately
 * after the original SetVolume wrapper. No vtable patch, no cursor or
 * playback changes. Never report GetVolume as measured speaker output. */
static void mix_trace_readback(const char *kind,unsigned slot,uint32_t code,int volume) {
    IDirectSoundBuffer *buf=NULL,*primary=NULL;
    LONG actual=0,pan=0;
    DWORD status=0;
    HRESULT hv,hs,hp;
    char line[256];
    if(slot>=32u ||
       !mix_trace_read(0x6bbd50u+12u*slot,&buf,sizeof(buf)) ||
       !mix_trace_read(0x6bbf1cu,&primary,sizeof(primary)) ||
       !buf || buf==primary)return;
    hv=buf->lpVtbl->GetVolume(buf,&actual);
    hs=buf->lpVtbl->GetStatus(buf,&status);
    hp=buf->lpVtbl->GetPan(buf,&pan);
    snprintf(line,sizeof(line),
        "AUDIO-MIX-DS: %s slot=%u code=%08lX expected=%d actual=%ld volume-hr=%08lX status=%08lX status-hr=%08lX pan=%ld pan-hr=%08lX",
        kind,slot,(unsigned long)code,(volume-255)*39,(long)actual,
        (unsigned long)(uint32_t)hv,(unsigned long)status,(unsigned long)(uint32_t)hs,
        (long)pan,(unsigned long)(uint32_t)hp);
    mix_trace_log(line);
}

static void mix_trace_emit_volume(const char *kind,unsigned slot,int volume,int original,int throttle) {
    uint32_t code;uint16_t gain,coeff;
    char line[240];DWORD now;
    if(!mix_trace_log || slot>=32u || mix_trace_volume_count>=800u ||
       !mix_trace_voice(slot,&code,&gain,&coeff))return;
    now=GetTickCount();
    if(throttle && mix_trace_volume_seen[slot] &&
       (DWORD)(now-mix_trace_last_volume[slot])<2000u)return;
    mix_trace_volume_seen[slot]=1;mix_trace_last_volume[slot]=now;
    ++mix_trace_volume_count;
    snprintf(line,sizeof(line),
        "AUDIO-MIX: %s slot=%u code=%08lX stored-gain=%d coeff=%u global=%u original-volume-byte=%d volume-byte=%d requested-ds-hundredths-dB=%d",
        kind,slot,(unsigned long)code,(int)(int16_t)gain,(unsigned)coeff,
        mix_trace_global(),original,volume, (volume>=0 && volume<=255)?(volume-255)*39:0);
    mix_trace_log(line);
    mix_trace_readback(kind,slot,code,volume);
}
#define MIX_VOLUME_WRAPPER(name,kind,throttle,mode) \
static void __cdecl name(unsigned slot,int volume) { \
    int applied=mix_trial_volume(slot,volume,mode); \
    ((MixVolumeFn)(uintptr_t)0x5042f0u)(slot,applied); \
    mix_trace_emit_volume(kind,slot,applied,volume,throttle); \
}
MIX_VOLUME_WRAPPER(mix_trace_volume_start,"VOLUME-START",0,MIX_TRIAL_START)
MIX_VOLUME_WRAPPER(mix_trace_volume_update,"VOLUME-UPDATE",1,MIX_TRIAL_UPDATE)
MIX_VOLUME_WRAPPER(mix_trace_volume_mute,"VOLUME-MUTE",0,MIX_TRIAL_MUTE)
MIX_VOLUME_WRAPPER(mix_trace_volume_resume,"VOLUME-RESUME",0,MIX_TRIAL_RESUME)
#undef MIX_VOLUME_WRAPPER

static void __cdecl mix_trace_spatial(uint32_t mask,int left,int right) {
    unsigned slot;
    ((MixUpdateFn)(uintptr_t)0x471d40u)(mask,left,right);
    if(!mix_trace_log || mix_trace_spatial_count>=400u)return;
    for(slot=0;slot<32u;slot++)if(mask&(UINT32_C(1)<<slot)) {
        uint32_t code,packed;uint16_t gain,coeff;DWORD now;char line[240];
        if(!mix_trace_voice(slot,&code,&gain,&coeff) ||
           !mix_trace_read(0x61909cu+4u*slot,&packed,4))continue;
        now=GetTickCount();
        if(mix_trace_spatial_seen[slot] && (DWORD)(now-mix_trace_last_spatial[slot])<2000u)continue;
        mix_trace_spatial_seen[slot]=1;mix_trace_last_spatial[slot]=now;
        if(mix_trace_spatial_count++>=400u)break;
        snprintf(line,sizeof(line),
            "AUDIO-MIX: SPATIAL slot=%u code=%08lX L=%d R=%d voice-coeff=%u positional-coeff=%u distance-param=%u global=%u",
            slot,(unsigned long)code,left,right,(unsigned)coeff,(unsigned)(packed>>16),
            (unsigned)(packed&0xffffu),mix_trace_global());
        mix_trace_log(line);
    }
}

/* The original PC calls construct near=D/4 and far=2*D from the
 * unchanged bank parameter D. DC passes near=D/4 and far=D.
 * Preserve the original native distance/panning routine and every other
 * argument. Refuse unexpected caller geometry. Do not change global
 * distance functions or game camera/visibility. */
typedef uint32_t (__cdecl *MixDistanceFn)(const int32_t *,int,int);
static int mix_distance_original;
static DWORD mix_distance_last[2];
static unsigned mix_distance_count[2];
static int mix_distance_far(int near_distance,int far_distance) {
    if(mix_distance_original || far_distance<=0 || far_distance>131070 ||
       (far_distance&1) || near_distance!=far_distance/8)return far_distance;
    return far_distance/2;
}
static uint32_t mix_distance_call(const int32_t *position,int near_distance,
                                  int far_distance,unsigned phase) {
    int applied=mix_distance_far(near_distance,far_distance);
    uint32_t result=((MixDistanceFn)(uintptr_t)0x4e6d90u)(position,near_distance,applied);
    DWORD now=GetTickCount();
    if(mix_trace_log && mix_distance_count[phase]<128u &&
       (!mix_distance_count[phase] || (DWORD)(now-mix_distance_last[phase])>=1000u)) {
        char line[200];
        mix_distance_count[phase]++;
        mix_distance_last[phase]=now;
        snprintf(line,sizeof(line),
            "AUDIO-MIX-DISTANCE: %s near=%d original-far=%d applied-far=%d L=%u R=%u",
            phase?"UPDATE":"START",near_distance,far_distance,applied,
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
    {
        char value[8]={0};
        int coefficient_original;
        int lut_ready;
        mix_distance_original=GetEnvironmentVariableA("SPIDERMAN2K1FIX_AUDIO_DISTANCE_ORIGINAL",
            value,sizeof(value))==1 && value[0]=='1';
        value[0]=0;
        coefficient_original=GetEnvironmentVariableA("SPIDERMAN2K1FIX_AUDIO_COEFFICIENT_ORIGINAL",
            value,sizeof(value))==1 && value[0]=='1';
        lut_ready=mix_trace_read(0x54f9f0u,mix_trial_lut,sizeof(mix_trial_lut));
        mix_trial_ready=!coefficient_original && lut_ready;
        logger(mix_distance_original?
            "AUDIO-MIX: eleven CALLs verified; original PC distance BASELINE":
            "AUDIO-MIX: eleven CALLs verified; Dreamcast positional distance D ACTIVE");
        logger(mix_trial_ready?
            "AUDIO-MIX: positional loop 25/50 percent coefficient restoration ACTIVE":
            coefficient_original?"AUDIO-MIX: coefficient trial OFF (baseline switch)":
            "AUDIO-MIX: coefficient trial OFF (LUT unavailable)");
    }
    return 1;
}
#endif
