#ifndef SPIDER_STARTUP_INTRO_DELAY_H
#define SPIDER_STARTUP_INTRO_DELAY_H
/* The caller has verified the original retail EXE SHA-256. This single
 * native CALL is the first of four opening movies, AFTER native startup
 * initialization and BEFORE Bink opens movie 0. No other callers of the
 * movie player are changed. Installation never waits in initialization
 * or DllMain; the one-shot wait occurs on the original game thread. */
#include "startup_intro_delay_policy.h"

typedef BYTE (__cdecl *SpiderFirstIntroFn)(DWORD,DWORD,DWORD,DWORD);
static volatile LONG spider_first_intro_waited;
static void (*spider_first_intro_log)(const char *);

static uint32_t spider_first_intro_clock(void){return GetTickCount();}
static void spider_first_intro_sleep(uint32_t ms){Sleep(ms);}
static BYTE __cdecl spider_first_intro_call(DWORD movie,DWORD arg1,DWORD arg2,DWORD gain_bits){
    SpiderFirstIntroFn native=(SpiderFirstIntroFn)(uintptr_t)0x470750u;
    if(movie==0u && InterlockedCompareExchange(&spider_first_intro_waited,1,0)==0){
        uint32_t elapsed;
        char line[180];
        spider_first_intro_log("INTRO-DELAY: BEGIN movie_id=0 target_ms=2000 before native Bink open");
        elapsed=spider_intro_delay_wait(spider_first_intro_clock,spider_first_intro_sleep);
        snprintf(line,sizeof(line),"INTRO-DELAY: COMPLETE movie_id=0 target_ms=2000 elapsed_ms=%lu; forwarding original request",
                 (unsigned long)elapsed);
        spider_first_intro_log(line);
    }
    /* Preserve all four raw stack arguments, including the native float bits,
     * and the original AL result. Other native movie calls are untouched. */
    return native(movie,arg1,arg2,gain_bits);
}

static void SpiderFirstIntroDelay_Init(void (*logger)(const char *)){
    static const BYTE startup[]={0xe8,0x2c,0xdf,0xfe,0xff,0xe8,0xb7,0xb0,0x0b,0x00,0x68,0x00,0x00,0x20,0x40,0x57,0x57,0x53,0xe8,0x5a,0xaa,0x01,0x00,0x68,0x00,0x00,0x80,0x3f,0x57,0x57,0x57,0xe8};
    static const BYTE player[]={0x56,0xe8,0xda,0x96,0x00,0x00,0x8b,0x74,0x24,0x08,0xb8,0x01,0x00,0x00,0x00,0x81,0xe6,0xff,0x00,0x00,0x00,0x8b,0xce,0xd3,0xe0,0x8b,0x0d,0xe0,0x28,0x68,0x00,0x0b};
    static const BYTE open_call[]={0x8b,0x04,0xd5,0xe8,0xf2,0x54,0x00,0x51,0x50,0xe8,0x9d,0xa9,0x09,0x00,0x83,0xc4,0x08,0x84,0xc0,0x0f,0x84,0xdb,0x00,0x00,0x00,0xc7,0x05,0xf8,0x51,0x61,0x00,0x01};
    static const BYTE original[]={0xe8,0x5a,0xaa,0x01,0x00};
    BYTE *site=(BYTE *)(uintptr_t)0x455cf1u,replacement[5]={0xe8,0,0,0,0};
    DWORD protection,ignored;
    uint32_t relative;
    int patched;
    if(!logger)return;
    if(sizeof(void *)!=4 || (uintptr_t)GetModuleHandleA(NULL)!=0x400000u ||
       !fps_timing_sig(0x455cdfu,startup,sizeof(startup)) ||
       !fps_timing_sig(0x470750u,player,sizeof(player)) ||
       !fps_timing_sig(0x4707b5u,open_call,sizeof(open_call)) ||
       !fps_timing_sig((uintptr_t)site,original,sizeof(original))){
        logger("INTRO-DELAY: refused; original first-movie signatures differ");return;
    }
    spider_first_intro_log=logger;
    relative=(uint32_t)((uintptr_t)spider_first_intro_call-((uintptr_t)site+5u));
    memcpy(replacement+1,&relative,4);
    if(!VirtualProtect(site,sizeof(original),PAGE_EXECUTE_READWRITE,&protection)){
        logger("INTRO-DELAY: refused; first-movie code page is not writable");return;
    }
    memcpy(site,replacement,sizeof(replacement));
    patched=FlushInstructionCache(GetCurrentProcess(),site,sizeof(replacement))!=0;
    if(!patched){
        memcpy(site,original,sizeof(original));
        FlushInstructionCache(GetCurrentProcess(),site,sizeof(original));
    }
    if(!VirtualProtect(site,sizeof(original),protection,&ignored))
        logger("INTRO-DELAY: warning; code-page protection restoration failed");
    logger(patched?"INTRO-DELAY: ACTIVE first native video only; 2000ms before playback, independent of logging":
                   "INTRO-DELAY: refused; instruction-cache flush failed; call restored");
}
#endif
