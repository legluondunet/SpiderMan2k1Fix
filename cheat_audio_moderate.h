#ifndef SPIDER_CHEAT_AUDIO_MODERATE_H
#define SPIDER_CHEAT_AUDIO_MODERATE_H
/* Issue #202: isolated full native CHEATS gain trial. Only two result callers.
 * No WAV, distance, pan, pitch or other mixer changes. Debug Log=1 only.
 * Install after EXE SHA verification. Original comparison via environment. */
#include <windows.h>
#include <mmsystem.h>
#include <dsound.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint32_t (__cdecl *CheatAudioNative)(uint32_t,int,int);
static void (*cheat_audio_log)(const char *);
static unsigned cheat_audio_count;
static int cheat_gain_original=0;
static int cheat_audio_read(uintptr_t address,void *dst,SIZE_T length) {
    SIZE_T got=0;
    return ReadProcessMemory(GetCurrentProcess(),(const void*)address,dst,length,&got) && got==length;
}
static uint32_t __cdecl cheat_audio_observe(uint32_t effect,int gain,int argument) {
    uint16_t global=0;
    uint32_t descriptor[3]={0};
    unsigned index=0,slot=0;
    BYTE attenuation=0;
    int known=0,expected=0;
    int applied=gain;
    int match=(effect==0x1bu || effect==0x1du) && gain==0x2000 && argument==0;
    uint32_t mask;
    char line[420];
    if(match && !cheat_gain_original)applied=0x3fff;
    if(cheat_audio_log && cheat_audio_count<64 && match &&
       cheat_audio_read(0x6b482cu,&global,sizeof(global)) && global<=0x3fffu &&
       cheat_audio_read(0x54f6f0u+12u*(effect-1u),descriptor,sizeof(descriptor))) {
        index=((unsigned)applied*global>>14)>>5;
        if(index>255u)index=255u;
        known=cheat_audio_read(0x54f9f0u+index,&attenuation,1);
        expected=-(int)attenuation*39;
    }
    /* Forward once; only the guarded result gain may change. */
    mask=((CheatAudioNative)(uintptr_t)0x471c50u)(effect,applied,argument);
    if(!known)return mask;
    ++cheat_audio_count;
    snprintf(line,sizeof(line),
        "CHEAT-GAIN: effect=%02lX requested=%d applied=%d arg=%d global=%u code=%08lX pitch=%u coeff=%u LUT-index=%u LUT-atten=%u predicted-ds=%d mask=%08lX",
        (unsigned long)effect,gain,applied,argument,(unsigned)global,(unsigned long)descriptor[0],
        (unsigned)(descriptor[1]&0xffffu),(unsigned)(descriptor[1]>>16),index,
        (unsigned)attenuation,expected,(unsigned long)mask);
    cheat_audio_log(line);
    if(!mask || mask==UINT32_MAX || (mask&(mask-1u)))return mask;
    while(slot<32u && !(mask&(UINT32_C(1)<<slot)))++slot;
    if(slot<32u) {
        IDirectSoundBuffer *buf=NULL,*primary=NULL;
        uint32_t live_code=0;
        BYTE active=0;
        uint16_t live_gain=0;
        LONG volume=0,pan=0;
        DWORD status=0,frequency=0;
        DSBCAPS caps;
        WAVEFORMATEX fmt;
        HRESULT hv,hp,hs,hf,hc,hw;
        uintptr_t voice=0x618746u+40u*slot;
        if(!cheat_audio_read(voice+4,&active,1) || !active ||
           !cheat_audio_read(voice+14,&live_code,4) || live_code!=descriptor[0] ||
           !cheat_audio_read(voice,&live_gain,2) ||
           !cheat_audio_read(0x6bbd50u+12u*slot,&buf,sizeof(buf)) ||
           !cheat_audio_read(0x6bbf1cu,&primary,sizeof(primary)) ||
           !buf || buf==primary) {
            cheat_audio_log("CHEAT-GAIN: voice identity unavailable; no buffer readback");
            return mask;
        }
        memset(&caps,0,sizeof(caps));caps.dwSize=sizeof(caps);
        memset(&fmt,0,sizeof(fmt));
        hv=buf->lpVtbl->GetVolume(buf,&volume);
        hp=buf->lpVtbl->GetPan(buf,&pan);
        hs=buf->lpVtbl->GetStatus(buf,&status);
        hf=buf->lpVtbl->GetFrequency(buf,&frequency);
        hc=buf->lpVtbl->GetCaps(buf,&caps);
        hw=buf->lpVtbl->GetFormat(buf,&fmt,sizeof(fmt),NULL);
        snprintf(line,sizeof(line),
          "CHEAT-GAIN-DS: slot=%u code=%08lX stored=%u volume=%ld pan=%ld status=%08lX frequency=%lu bytes=%lu format=%u channels=%u rate=%lu bits=%u hr=%08lX/%08lX/%08lX/%08lX/%08lX/%08lX",
          slot,(unsigned long)live_code,(unsigned)live_gain,(long)volume,(long)pan,
          (unsigned long)status,(unsigned long)frequency,(unsigned long)caps.dwBufferBytes,
          (unsigned)fmt.wFormatTag,(unsigned)fmt.nChannels,(unsigned long)fmt.nSamplesPerSec,
          (unsigned)fmt.wBitsPerSample,(unsigned long)(uint32_t)hv,(unsigned long)(uint32_t)hp,
          (unsigned long)(uint32_t)hs,(unsigned long)(uint32_t)hf,(unsigned long)(uint32_t)hc,
          (unsigned long)(uint32_t)hw);
        cheat_audio_log(line);
    }
    return mask;
}
static int cheat_audio_install(void (*logger)(const char *)) {
    static const uintptr_t sites[]={0x49e5ddu,0x49e5f0u};
    static const BYTE expected[][5]={{0xe8,0x6e,0x36,0xfd,0xff},
      {0xe8,0x5b,0x36,0xfd,0xff}};
    static const BYTE success_branch[]={0x83,0xfe,0xff,0x6a,0x00,
      0x68,0x00,0x20,0x00,0x00,0x74,0x13,0x6a,0x1d,
      0xe8,0x6e,0x36,0xfd,0xff};
    static const BYTE rejection_branch[]={0x6a,0x1b,0xe8,0x5b,0x36,0xfd,0xff,0x83,0xc4,0x0c};
    static const BYTE sound_entry[]={0x53,0x56,0x8b,0x74,0x24,0x0c,0x57,0x8b,0xde,0x8b,0xd6};
    BYTE actual[sizeof(success_branch)],patch[2][5];
    char opt[3]={0};
    SYSTEM_INFO si;
    uintptr_t pages[2];
    DWORD old[2],discard;
    unsigned i,j,n=0,protected_count=0;
    int ok=1;
    if(!logger || sizeof(void*)!=4 || (uintptr_t)GetModuleHandleA(NULL)!=0x400000u)return 0;
    GetSystemInfo(&si);
    if(!si.dwPageSize || (si.dwPageSize&(si.dwPageSize-1u)))return 0;
    if(!cheat_audio_read(0x49e5cfu,actual,sizeof(success_branch)) ||
       memcmp(actual,success_branch,sizeof(success_branch)) ||
       !cheat_audio_read(0x49e5eeu,actual,sizeof(rejection_branch)) ||
       memcmp(actual,rejection_branch,sizeof(rejection_branch)) ||
       !cheat_audio_read(0x471c50u,actual,sizeof(sound_entry)) ||
       memcmp(actual,sound_entry,sizeof(sound_entry))) {
        logger("CHEAT-GAIN: original result branch or sound entry refused; unchanged");return 0;
    }
    cheat_gain_original=GetEnvironmentVariableA("SPIDERMAN2K1FIX_CHEAT_GAIN_ORIGINAL",opt,sizeof(opt))==1u && opt[0]=='1';
    for(i=0;i<2;i++) {
        uintptr_t page=sites[i]&~((uintptr_t)si.dwPageSize-1u);
        uint32_t rel=(uint32_t)((uintptr_t)cheat_audio_observe-(sites[i]+5u));
        if(sites[i]+4u-page>=si.dwPageSize ||
           !cheat_audio_read(sites[i],actual,5) || memcmp(actual,expected[i],5)) {
            logger("CHEAT-GAIN: original CALL preflight refused; unchanged");return 0;
        }
        patch[i][0]=0xe8;memcpy(patch[i]+1,&rel,4);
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
        logger("CHEAT-GAIN: page protection refused; unchanged");return 0;
    }
    for(i=0;i<2;i++)memcpy((void*)sites[i],patch[i],5);
    for(i=0;i<2;i++)
        if(memcmp((const void*)sites[i],patch[i],5) ||
           !FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5))ok=0;
    if(!ok)for(i=0;i<2;i++) {
        memcpy((void*)sites[i],expected[i],5);
        FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5);
    }
    for(i=n;i>0;i--)
        if(!VirtualProtect((void*)pages[i-1u],si.dwPageSize,old[i-1u],&discard))
            logger("CHEAT-GAIN: warning restoring code-page protection");
    if(!ok){logger("CHEAT-GAIN: verification failed; original calls restored");return 0;}
    cheat_audio_log=logger;
    logger(cheat_gain_original?"CHEAT-GAIN: two original result CALLs verified; ORIGINAL baseline":"CHEAT-GAIN: two original result CALLs verified; FULL NATIVE GAIN ACTIVE 8192 -> 16383");
    return 1;
}
#endif
