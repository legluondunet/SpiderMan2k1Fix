#ifndef SPIDER_GAMEPAD_HINT_NATIVE_H
#define SPIDER_GAMEPAD_HINT_NATIVE_H
/* Supported SHA-verified retail image. Redirect ONLY the original trigger
 * notification creation call after native keyboard formatting. The game
 * retains the text pointer and computes the background width at creation.
 * All replacements therefore have immutable process-lifetime storage. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "gamepad_hint_policy.h"
#include "sdl3_universal_gameplay.h"
typedef void *(__cdecl *SpiderHintNativeCreate)(const char *,unsigned,unsigned,unsigned);
static SpiderHintNativeCreate const spider_hint_native_create=(SpiderHintNativeCreate)(uintptr_t)0x458850u;
static char spider_hint_messages[SPIDER_HINT_FAMILY_COUNT][SPIDER_HINT_COUNT][SPIDER_HINT_CAPACITY];
static unsigned spider_hint_reports;
static void (*spider_hint_log)(const char *);
static int spider_hint_read(uintptr_t address,void *out,SIZE_T length) {
    SIZE_T got=0;
    return ReadProcessMemory(GetCurrentProcess(),(LPCVOID)address,out,length,&got) && got==length;
}
static int spider_hint_verify(uintptr_t address,const void *expected,SIZE_T length) {
    BYTE found[108];
    return length<=sizeof(found) && spider_hint_read(address,found,length) && !memcmp(found,expected,length);
}
static void *__cdecl spider_gamepad_hint_create(const char *text,unsigned x,unsigned y,unsigned time) {
    int slot=spider_hint_slot((uintptr_t)text);
    if(slot>=0){
        unsigned labels[4],family;
        uint16_t vendor=0;
        if(SpiderSDL3Universal_HintLabels(labels,&vendor)){
            family=spider_hint_family(labels,vendor);
            if(spider_hint_messages[family][slot][0]){
                text=spider_hint_messages[family][slot];
                if(spider_hint_log && spider_hint_reports++<32u){
                    char line[180];
                    snprintf(line,sizeof(line),"SDL3-HINT: native trigger slot=%d family=%u text=%s",slot,family,text);
                    spider_hint_log(line);
                }
            }
        }
    }
    /* Preserve native positioning, background size, lifetime and return. */
    return spider_hint_native_create(text,x,y,time);
}
static void spider_gamepad_hint_install(void (*logger)(const char *)){
    static const BYTE ctx[]={0x50,0x8b,0x44,0x24,0x70,0x25,0xff,0xff,0x00,0x00,0x50,0x8b,0x44,0x24,0x24,0x25,0xff,0xff,0x00,0x00,0x50,0x56,0xe8,0xd3,0x77,0xf7,0xff,0x83,0xc4,0x18,0xe9,0xba,0x1a,0x00,0x00};
    static const BYTE entry[]={0x56,0x57,0x33,0xff,0x6a,0x01,0x57,0x6a,0x01,0x57,0x6a,0x24,0xe8,0x3f,0xf9,0xff,0xff,0x8b,0xf0,0xa1,0xa0,0xd5,0x60,0x00,0x83,0xc4,0x14,0x89,0x46,0x1c,0x89,0x7e};
    static const uint32_t table[SPIDER_HINT_COUNT][2]={
        {0x558268u,0x55824cu},{0x55823cu,0x55822cu},{0x558214u,0x558200u},
        {0x5581ecu,0x5581d8u},{0x5581b8u,0x5581a0u},{0x55817cu,0x558164u},
        {0x558148u,0x55812cu},{0x558114u,0x558104u},{0x5580e4u,0x5580c4u}
    };
    static const uint16_t masks[SPIDER_HINT_COUNT][2]={
        {0x40u,0x20u},{0x80u,0},{0x400u,0},{0,0},{0x100u,0},
        {0x200u,0},{0x40u,0},{0x100u,0},{0x10u,0}
    };
    const uintptr_t site=0x4e1078u;
    BYTE patch[5]={0xe8,0,0,0,0};uint32_t rel;
    DWORD protection,ignored;unsigned i,f;int ok=0;
    spider_hint_log=logger;
    if(sizeof(void*)!=4 || (uintptr_t)GetModuleHandleA(NULL)!=0x400000u ||
       !spider_hint_verify(0x4e1062u,ctx,sizeof(ctx)) ||
       !spider_hint_verify(0x458850u,entry,sizeof(entry)) ||
       !spider_hint_verify(0x558054u,table,sizeof(table)) ||
       !spider_hint_verify(0x55809cu,masks,sizeof(masks)))goto done;
    for(i=0;i<SPIDER_HINT_COUNT;++i){
        char fmt[64];
        if(!masks[i][0])continue; /* native second line; no input token */
        if(!spider_hint_read(table[i][1],fmt,sizeof(fmt)) || !memchr(fmt,0,sizeof(fmt)))goto done;
        for(f=0;f<SPIDER_HINT_FAMILY_COUNT;++f){
            const char *a=spider_hint_label(f,masks[i][0]);
            const char *b=masks[i][1]?spider_hint_label(f,masks[i][1]):NULL;
            if(!a || (masks[i][1]&&!b) ||
               !spider_hint_format(spider_hint_messages[f][i],SPIDER_HINT_CAPACITY,fmt,a,b))goto done;
        }
    }
    rel=(uint32_t)((uintptr_t)spider_gamepad_hint_create-(site+5u));
    memcpy(patch+1,&rel,4);
    if(!VirtualProtect((void*)site,sizeof(patch),PAGE_EXECUTE_READWRITE,&protection))goto done;
    memcpy((void*)site,patch,sizeof(patch));
    ok=FlushInstructionCache(GetCurrentProcess(),(void*)site,sizeof(patch))!=0;
    if(!ok){memcpy((void*)site,ctx+(site-0x4e1062u),sizeof(patch));FlushInstructionCache(GetCurrentProcess(),(void*)site,sizeof(patch));}
    if(!VirtualProtect((void*)site,sizeof(patch),protection,&ignored) && logger)
        logger("SDL3-HINT: page protection restore warning");
done:
    if(logger)logger(ok?"SDL3-HINT: ACTIVE eight native action hints use current SDL3 owner; keyboard fallback retained":
        "SDL3-HINT: preflight/install refused; original hints retained");
}
#endif
