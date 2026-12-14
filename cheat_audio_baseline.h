#ifndef SPIDER_CHEAT_AUDIO_BASELINE_H
#define SPIDER_CHEAT_AUDIO_BASELINE_H
/* Issue #202: fresh, passive diagnostic on the original CHEATS and menu navigation caller paths.
 * No distance, coefficient, volume, pan, frequency or asset modifications.
 * Install only after original EXE SHA verification; four exact CALL sites. */
#include <windows.h>
#include <mmsystem.h>
#include <dsound.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint32_t (__cdecl *CheatAudioNative)(uint32_t,int,int);
static void (*cheat_audio_log)(const char *);
static unsigned cheat_audio_count, menu_audio_count;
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
    int menu=(effect==0x29u && gain==0x3fff);
    unsigned *count=menu?&menu_audio_count:&cheat_audio_count;
    uint32_t mask;
    char line[420];
    if(cheat_audio_log && *count<64 &&
       (menu || ((effect==0x1bu || effect==0x1du || effect==0x23u) &&
       gain==0x2000)) && argument==0 &&
       cheat_audio_read(0x6b482cu,&global,sizeof(global)) && global<=0x3fffu &&
       cheat_audio_read(0x54f6f0u+12u*(effect-1u),descriptor,sizeof(descriptor))) {
        index=((unsigned)gain*global>>14)>>5;
        if(index>255u)index=255u;
        known=cheat_audio_read(0x54f9f0u+index,&attenuation,1);
        expected=-(int)attenuation*39;
    }
    /* Always forward the three original arguments exactly once. */
    mask=((CheatAudioNative)(uintptr_t)0x471c50u)(effect,gain,argument);
    if(!known)return mask;
    ++*count;
    snprintf(line,sizeof(line),
        "CHEAT-AUDIO: effect=%02lX requested=%d arg=%d global=%u code=%08lX pitch=%u coeff=%u LUT-index=%u LUT-atten=%u predicted-ds=%d mask=%08lX",
        (unsigned long)effect,gain,argument,(unsigned)global,(unsigned long)descriptor[0],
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
            cheat_audio_log("CHEAT-AUDIO: voice identity unavailable; no buffer readback");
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
          "CHEAT-AUDIO-DS: slot=%u code=%08lX stored=%u volume=%ld pan=%ld status=%08lX frequency=%lu bytes=%lu format=%u channels=%u rate=%lu bits=%u hr=%08lX/%08lX/%08lX/%08lX/%08lX/%08lX",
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
    static const uintptr_t sites[]={0x49e5ddu,0x49e5f0u,0x49e61fu,0x494046u};
    static const BYTE expected[][5]={{0xe8,0x6e,0x36,0xfd,0xff},
      {0xe8,0x5b,0x36,0xfd,0xff},{0xe8,0x2c,0x36,0xfd,0xff},
      {0xe8,0x05,0xdc,0xfd,0xff}};
    static const BYTE menu_signature[]={0x6a,0x00,0x68,0xff,0x3f,0x00,0x00,0x6a,0x29,
      0xe8,0x05,0xdc,0xfd,0xff,0x83,0xc4,0x0c};
    BYTE actual[sizeof(menu_signature)],patch[4][5];
    SYSTEM_INFO si;
    uintptr_t pages[4];
    DWORD old[4],discard;
    unsigned i,j,n=0,protected_count=0;
    int ok=1;
    if(!logger || sizeof(void*)!=4 || (uintptr_t)GetModuleHandleA(NULL)!=0x400000u)return 0;
    GetSystemInfo(&si);
    if(!si.dwPageSize || (si.dwPageSize&(si.dwPageSize-1u)))return 0;
    if(!cheat_audio_read(0x49403du,actual,sizeof(menu_signature)) ||
       memcmp(actual,menu_signature,sizeof(menu_signature))) {
        logger("CHEAT-AUDIO: original navigation signature refused; unchanged");return 0;
    }
    for(i=0;i<4;i++) {
        uintptr_t page=sites[i]&~((uintptr_t)si.dwPageSize-1u);
        uint32_t rel=(uint32_t)((uintptr_t)cheat_audio_observe-(sites[i]+5u));
        if(sites[i]+4u-page>=si.dwPageSize ||
           !cheat_audio_read(sites[i],actual,5) || memcmp(actual,expected[i],5)) {
            logger("CHEAT-AUDIO: original CALL preflight refused; unchanged");return 0;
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
        logger("CHEAT-AUDIO: page protection refused; unchanged");return 0;
    }
    for(i=0;i<4;i++)memcpy((void*)sites[i],patch[i],5);
    for(i=0;i<4;i++)
        if(memcmp((const void*)sites[i],patch[i],5) ||
           !FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5))ok=0;
    if(!ok)for(i=0;i<4;i++) {
        memcpy((void*)sites[i],expected[i],5);
        FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5);
    }
    for(i=n;i>0;i--)
        if(!VirtualProtect((void*)pages[i-1u],si.dwPageSize,old[i-1u],&discard))
            logger("CHEAT-AUDIO: warning restoring code-page protection");
    if(!ok){logger("CHEAT-AUDIO: verification failed; original calls restored");return 0;}
    cheat_audio_log=logger;
    logger("CHEAT-AUDIO: four original CALLs verified; CHEATS + navigation passive baseline ACTIVE (no mix change)");
    return 1;
}
#endif
