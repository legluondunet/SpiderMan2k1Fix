#ifndef SPIDER_STARTUP_INTRO_DELAY_H
#define SPIDER_STARTUP_INTRO_DELAY_H
/* Exactly one authenticated startup CALL, before Bink opens movie 0.
 * Run the readiness callback synchronously on the native game thread,
 * outside loader lock; no fixed wait and no extra game frames. Notify
 * the hotkey owner of the actual first-movie call's lifetime. */
typedef BYTE (__cdecl *SpiderFirstIntroFn)(DWORD,DWORD,DWORD,DWORD);
static volatile LONG spider_first_intro_prepared;
static void (*spider_first_intro_log)(const char *);
static int (*spider_first_intro_prepare)(void);
static void (*spider_first_intro_phase)(int);

static BYTE __cdecl spider_first_intro_call(DWORD movie,DWORD arg1,DWORD arg2,DWORD gain_bits){
    SpiderFirstIntroFn native=(SpiderFirstIntroFn)(uintptr_t)0x470750u;
    if(movie==0u && InterlockedCompareExchange(&spider_first_intro_prepared,1,0)==0){
        BYTE result;
        DWORD began=GetTickCount();
        char line[180];
        int ready;
        spider_first_intro_log("INTRO-READY: BEGIN movie_id=0; awaiting startup preparation");
        ready=spider_first_intro_prepare();
        snprintf(line,sizeof(line),"INTRO-READY: %s movie_id=0 elapsed_ms=%lu; opening first video",
                 ready?"COMPLETE":"FALLBACK",(unsigned long)(DWORD)(GetTickCount()-began));
        spider_first_intro_log(line);
        spider_first_intro_phase(1);
        result=native(movie,arg1,arg2,gain_bits);
        spider_first_intro_phase(0);
        return result;
    }
    /* Preserve all four raw stack arguments and native AL result. */
    return native(movie,arg1,arg2,gain_bits);
}

static void SpiderFirstIntroGate_Init(void (*logger)(const char *),
        int (*prepare)(void),void (*phase)(int)){
    static const BYTE startup[]={0xe8,0x2c,0xdf,0xfe,0xff,0xe8,0xb7,0xb0,0x0b,0x00,0x68,0x00,0x00,0x20,0x40,0x57,0x57,0x53,0xe8,0x5a,0xaa,0x01,0x00,0x68,0x00,0x00,0x80,0x3f,0x57,0x57,0x57,0xe8};
    static const BYTE player[]={0x56,0xe8,0xda,0x96,0x00,0x00,0x8b,0x74,0x24,0x08,0xb8,0x01,0x00,0x00,0x00,0x81,0xe6,0xff,0x00,0x00,0x00,0x8b,0xce,0xd3,0xe0,0x8b,0x0d,0xe0,0x28,0x68,0x00,0x0b};
    static const BYTE open_call[]={0x8b,0x04,0xd5,0xe8,0xf2,0x54,0x00,0x51,0x50,0xe8,0x9d,0xa9,0x09,0x00,0x83,0xc4,0x08,0x84,0xc0,0x0f,0x84,0xdb,0x00,0x00,0x00,0xc7,0x05,0xf8,0x51,0x61,0x00,0x01};
    static const BYTE original[]={0xe8,0x5a,0xaa,0x01,0x00};
    BYTE *site=(BYTE *)(uintptr_t)0x455cf1u,replacement[5]={0xe8,0,0,0,0};
    DWORD protection,ignored;
    uint32_t relative;
    int patched;
    if(!logger || !prepare || !phase)return;
    if(sizeof(void *)!=4 || (uintptr_t)GetModuleHandleA(NULL)!=0x400000u ||
       !fps_timing_sig(0x455cdfu,startup,sizeof(startup)) ||
       !fps_timing_sig(0x470750u,player,sizeof(player)) ||
       !fps_timing_sig(0x4707b5u,open_call,sizeof(open_call)) ||
       !fps_timing_sig((uintptr_t)site,original,sizeof(original))){
        logger("INTRO-READY: refused; original first-movie signatures differ");return;
    }
    spider_first_intro_log=logger;
    spider_first_intro_prepare=prepare;
    spider_first_intro_phase=phase;
    relative=(uint32_t)((uintptr_t)spider_first_intro_call-((uintptr_t)site+5u));
    memcpy(replacement+1,&relative,4);
    if(!VirtualProtect(site,sizeof(original),PAGE_EXECUTE_READWRITE,&protection)){
        logger("INTRO-READY: refused; first-movie code page is not writable");return;
    }
    memcpy(site,replacement,sizeof(replacement));
    patched=FlushInstructionCache(GetCurrentProcess(),site,sizeof(replacement))!=0;
    if(!patched){
        memcpy(site,original,sizeof(original));
        FlushInstructionCache(GetCurrentProcess(),site,sizeof(original));
    }
    if(!VirtualProtect(site,sizeof(original),protection,&ignored))
        logger("INTRO-READY: warning; code-page protection restoration failed");
    logger(patched?"INTRO-READY: ACTIVE first native video readiness gate; no fixed delay":
                   "INTRO-READY: refused; instruction-cache flush failed; call restored");
}
#endif
