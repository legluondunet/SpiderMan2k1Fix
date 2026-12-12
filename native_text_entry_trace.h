#ifndef SPIDER_NATIVE_TEXT_ENTRY_TRACE_H
#define SPIDER_NATIVE_TEXT_ENTRY_TRACE_H
/* Diagnostic only: original retail editor ownership and update cadence.
 * Install exclusively after the exact EXE SHA check, before game startup.
 * Neither input results nor the caller's text buffer are modified/read. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef int (__cdecl *SpiderNativeTextFn)(char *,int,int,const char *);
typedef void (__cdecl *SpiderNativeTextUpdateFn)(void);
static void (*native_text_report)(const char *);
static unsigned native_text_depth,native_text_iterations,native_text_sessions;
static DWORD native_text_thread;
static int native_text_installed;

static int native_text_call(unsigned site,char *buffer,int first,int second,const char *label) {
    SpiderNativeTextFn original=(SpiderNativeTextFn)(uintptr_t)0x48dc10u;
    int result;
    unsigned outer=native_text_depth==0;
    char line[160];
    if(!native_text_installed)return original(buffer,first,second,label);
    if(outer) {
        native_text_thread=GetCurrentThreadId();
        native_text_iterations=0;
        ++native_text_sessions;
        if(native_text_sessions<=32u) {
            snprintf(line,sizeof(line),"TEXT-OWNER: enter session=%u site=%08lX kind=%s",
                     native_text_sessions,(unsigned long)site,site<0x4a0000u?"cheats":"save");
            native_text_report(line);
        }
    }
    ++native_text_depth;
    result=original(buffer,first,second,label);
    --native_text_depth;
    if(outer) {
        if(native_text_sessions<=32u) {
            snprintf(line,sizeof(line),"TEXT-OWNER: exit session=%u result=%d updates=%u",
                     native_text_sessions,result,native_text_iterations);
            native_text_report(line);
        }
        native_text_thread=0;
    }
    return result;
}
#define SPIDER_TEXT_OWNER_WRAPPER(name,address) \
static int __cdecl name(char *buffer,int first,int second,const char *label) { \
    return native_text_call(address,buffer,first,second,label); \
}
SPIDER_TEXT_OWNER_WRAPPER(native_text_cheats1,0x49e5b3u)
SPIDER_TEXT_OWNER_WRAPPER(native_text_cheats2,0x49e609u)
SPIDER_TEXT_OWNER_WRAPPER(native_text_save1,0x4a02b5u)
SPIDER_TEXT_OWNER_WRAPPER(native_text_save2,0x4a04e0u)
#undef SPIDER_TEXT_OWNER_WRAPPER

static void __cdecl native_text_update(void) {
    SpiderNativeTextUpdateFn original=(SpiderNativeTextUpdateFn)(uintptr_t)0x505720u;
    original();
    if(native_text_installed && native_text_depth==1u &&
       native_text_thread==GetCurrentThreadId()) {
        ++native_text_iterations;
        if(native_text_sessions<=32u && native_text_iterations==1u)
            native_text_report("TEXT-OWNER: first native editor input update returned");
    }
}

/* All five original relative CALLs must agree before the first write.
 * Protect each distinct page exactly once (two save sites share a page).
 * Abort without writing if any preflight/protection acquisition fails. */
static int native_text_trace_install(void (*logger)(const char *)) {
    static const uintptr_t sites[]={0x49e5b3u,0x49e609u,0x4a02b5u,0x4a04e0u,0x48dfe5u};
    static const BYTE expected[][5]={
        {0xe8,0x58,0xf6,0xfe,0xff},{0xe8,0x02,0xf6,0xfe,0xff},
        {0xe8,0x56,0xd9,0xfe,0xff},{0xe8,0x2b,0xd7,0xfe,0xff},
        {0xe8,0x36,0x77,0x07,0x00}
    };
    const uintptr_t hooks[]={(uintptr_t)native_text_cheats1,(uintptr_t)native_text_cheats2,
                             (uintptr_t)native_text_save1,(uintptr_t)native_text_save2,
                             (uintptr_t)native_text_update};
    uintptr_t pages[5];
    DWORD old[5],discard;
    BYTE patches[5][5];
    SYSTEM_INFO si;
    unsigned i,j,n=0,protected_count=0;
    int ok=1;
    if(native_text_installed)return 1;
    if(!logger || sizeof(void*)!=4 || (uintptr_t)GetModuleHandleA(NULL)!=0x400000u)return 0;
    GetSystemInfo(&si);
    if(!si.dwPageSize || (si.dwPageSize&(si.dwPageSize-1u)))return 0;
    for(i=0;i<5u;i++) {
        uintptr_t page=sites[i]&~((uintptr_t)si.dwPageSize-1u);
        uint32_t relative=(uint32_t)(hooks[i]-(sites[i]+5u));
        if(sites[i]+4u-page>=si.dwPageSize ||
           memcmp((const void*)sites[i],expected[i],5u)!=0) {
            logger("TEXT-OWNER: refused native CALL signature or page boundary");
            return 0;
        }
        patches[i][0]=0xe8;
        memcpy(patches[i]+1,&relative,4);
        for(j=0;j<n && pages[j]!=page;j++){}
        if(j==n)pages[n++]=page;
    }
    for(i=0;i<n;i++) {
        if(!VirtualProtect((void*)pages[i],si.dwPageSize,PAGE_EXECUTE_READWRITE,&old[i]))
            break;
        ++protected_count;
    }
    if(protected_count!=n) {
        while(protected_count) {
            --protected_count;
            VirtualProtect((void*)pages[protected_count],si.dwPageSize,old[protected_count],&discard);
        }
        logger("TEXT-OWNER: refused code-page protection change");
        return 0;
    }
    for(i=0;i<5u;i++)memcpy((void*)sites[i],patches[i],5u);
    for(i=0;i<5u;i++)
        if(memcmp((const void*)sites[i],patches[i],5u)!=0 ||
           !FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5u))ok=0;
    if(!ok) {
        for(i=0;i<5u;i++) {
            memcpy((void*)sites[i],expected[i],5u);
            FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5u);
        }
    }
    for(i=n;i>0;i--)
        if(!VirtualProtect((void*)pages[i-1u],si.dwPageSize,old[i-1u],&discard))
            logger("TEXT-OWNER: warning restoring code-page protection");
    if(!ok) {
        logger("TEXT-OWNER: patch verification failed; original calls restored");
        return 0;
    }
    native_text_report=logger;
    native_text_installed=1;
    logger("TEXT-OWNER: verified four editor callers and native input update; diagnostic only");
    return 1;
}
#endif
