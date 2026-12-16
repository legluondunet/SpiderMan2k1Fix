#ifndef SPIDER_NATIVE_TEXT_ENTRY_TRACE_H
#define SPIDER_NATIVE_TEXT_ENTRY_TRACE_H
/* Experimental shared CHEATS and SAVE NAME controller editor.
 * Install after exact SHA verification, with Log=1.
 * Original text buffers, edit/validation/sound code stay game-owned. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "sdl3_gamepad_probe.h"
#include "native_text_entry_api.h"
#include "text_editor_adapter.h"

typedef int (__cdecl *SpiderNativeTextFn)(char *,int,int,const char *);
typedef void (__cdecl *SpiderNativeTextUpdateFn)(void);
static void (*native_text_report)(const char *);
static unsigned native_text_depth,native_text_iterations,native_text_sessions;
static DWORD native_text_thread;
static int native_text_installed,native_text_move_sound_verified,native_text_cheat_sound_verified;
static unsigned native_text_move_sounds;
static unsigned native_text_site,native_text_pad_ready,native_text_grid_ready,native_text_drawn;
static unsigned native_text_held,native_text_map_checked,native_text_reports;
static uint32_t native_text_pad_id;
static HWND native_text_hwnd;
static SpiderTextSelector native_text_selector;
static SpiderTextEditorAdapter native_text_adapter;
static SpiderTextEditorMap native_text_map;

int SpiderTextEntry_Active(void) {
    return native_text_installed && native_text_depth==1u &&
        native_text_thread==GetCurrentThreadId() &&
        (native_text_site==0x49e5b3u || native_text_site==0x49e609u ||
         native_text_site==0x4a02b5u || native_text_site==0x4a04e0u);
}
void SpiderTextEntry_ResetPad(void) {
    native_text_pad_id=0;native_text_hwnd=NULL;
    native_text_pad_ready=native_text_grid_ready=native_text_drawn=0;
    spider_text_reset(&native_text_selector);
    spider_text_editor_clear(&native_text_adapter);
}
static void native_text_begin_frame(void) {
    native_text_grid_ready=native_text_drawn;
    native_text_drawn=0;
    native_text_pad_ready=0;
}
static int native_text_read(uintptr_t address,void *out,SIZE_T length) {
    SIZE_T n=0;
    return ReadProcessMemory(GetCurrentProcess(),(const void*)address,out,length,&n) && n==length;
}
static int native_text_resolve_map(void) {
    uint32_t pointers[256];
    unsigned scan;
    memset(&native_text_map,0,sizeof(native_text_map));
    if(!native_text_read(0x562ff4u,pointers,sizeof(pointers)))return 0;
    for(scan=0;scan<256u;scan++) {
        char label[6];unsigned index;
        if(!pointers[scan] || !native_text_read(pointers[scan],label,sizeof(label)) ||
           !memchr(label,0,sizeof(label)))continue;
        if(label[0] && !label[1] && label[0]>='A' && label[0]<='Z')
            index=(unsigned)(label[0]-'A');
        else if(label[0] && !label[1] && label[0]>='0' && label[0]<='9')
            index=26u+(unsigned)(label[0]-'0');
        else if(!strcmp(label,"SPACE"))index=36u;
        else if(!strcmp(label,"BACK"))index=37u;
        else continue;
        if(!scan || native_text_map.scans[index])return 0;
        native_text_map.scans[index]=scan;
    }
    return spider_text_editor_map_valid(&native_text_map);
}
void SpiderTextEntry_StagePad(HWND hwnd,uint32_t id,unsigned held) {
    if(!SpiderTextEntry_Active() || !hwnd || !id || GetForegroundWindow()!=hwnd)return;
    if(!native_text_map_checked) {
        native_text_map_checked=native_text_resolve_map()?1u:2u;
        native_text_report(native_text_map_checked==1u?
            "TEXT-PAD: effective native character map verified (38 unique labels)":
            "TEXT-PAD: refused effective character map; keyboard unchanged");
    }
    if(native_text_map_checked!=1u)return;
    if(native_text_pad_id!=id)SpiderTextEntry_ResetPad();
    native_text_pad_id=id;native_text_hwnd=hwnd;
    native_text_held=held;native_text_pad_ready=1;
}
static int native_text_eligible(void) {
    return SpiderTextEntry_Active() && native_text_pad_ready &&
        native_text_grid_ready && native_text_pad_id && native_text_hwnd &&
        GetForegroundWindow()==native_text_hwnd;
}
static void native_text_delivered(const char *kind) {
    if(native_text_reports++<96u) {
        char line[120];
        snprintf(line,sizeof(line),"TEXT-PAD: delivered %s session=%u iteration=%u",
                 kind,native_text_sessions,native_text_iterations);
        native_text_report(line);
    }
}
static DWORD __cdecl native_text_key(DWORD scan,DWORD fresh) {
    DWORD original=((DWORD (__cdecl *)(DWORD,DWORD))(uintptr_t)0x50a650u)(scan,fresh);
    int result;
    if(!native_text_adapter.pending)return original;
    result=spider_text_editor_key_result(&native_text_adapter,native_text_eligible(),
        native_text_sessions,native_text_iterations,scan,(int)fresh,(int)original);
    if(!original && result)native_text_delivered("character/edit");
    return (DWORD)result;
}
static BYTE __cdecl native_text_action(DWORD mask,DWORD fresh,DWORD once) {
    BYTE original=((BYTE (__cdecl *)(DWORD,DWORD,DWORD))(uintptr_t)0x50c180u)(mask,fresh,once);
    int result;
    if(!native_text_adapter.pending)return original;
    result=spider_text_editor_action_result(&native_text_adapter,native_text_eligible(),
        native_text_sessions,native_text_iterations,mask,(int)fresh,(int)once,(int)original);
    if(!original && result)native_text_delivered(mask==SPIDER_TEXT_CONFIRM_MASK?"accept":"cancel");
    return (BYTE)result;
}
/* Same sound, volume and third argument as the original MainMenu
 * selection-change path at 0x49403D..0x49404D. The original audio engine
 * owns playback and sound volume. No new sample or mixer. */
static void native_text_move_sound(void) {
    if(!native_text_move_sound_verified)return;
    ((int (__cdecl *)(unsigned,unsigned,unsigned))(uintptr_t)0x471c50u)(0x29u,0x3fffu,0u);
    ++native_text_move_sounds;
}
/* Both verified Shell_Cheats result branches use the original effects.
 * Raise only their request gain; keep one native playback per result. */
static int __cdecl native_text_cheat_result_sound(unsigned effect,unsigned volume,unsigned pan) {
    typedef int (__cdecl *SoundFn)(unsigned,unsigned,unsigned);
    SoundFn original=(SoundFn)(uintptr_t)0x471c50u;
    if(native_text_cheat_sound_verified && (effect==0x1du || effect==0x1bu) && volume==0x2000u && pan==0u) {
        volume=0x2fffu; /* 75% of native maximum request gain. */
        native_text_report(effect==0x1du?
            "TEXT-PAD: valid cheat sound 0x1D volume 0x2000 -> 0x2FFF":
            "TEXT-PAD: invalid cheat sound 0x1B volume 0x2000 -> 0x2FFF");
    }
    return original(effect,volume,pan);
}
static void native_text_prepare_iteration(void) {
    BYTE latch[256];unsigned i,previous_cell,previous_session;int physical=0;
    SpiderTextCommand command;
    if(!native_text_eligible() || !native_text_read(0x6b792cu,latch,sizeof(latch))) {
        /* The first SDL3 sample must survive until the next native draw.
         * Never deliver an action before its grid has been rendered. */
        spider_text_reset(&native_text_selector);
        spider_text_editor_clear(&native_text_adapter);
        return;
    }
    for(i=0;i<256u;i++)if(latch[i]==0xffu){physical=1;break;}
    previous_cell=native_text_selector.cell;
    previous_session=native_text_selector.session;
    command=spider_text_update(&native_text_selector,1,native_text_sessions,native_text_held,physical,GetTickCount());
    /* Directional repeats also pass here, once per actual movement.
     * No sound on neutral, blocked directions, owner reset or edits:
     * original native editor already handles its own edit sounds. */
    if(previous_session==native_text_sessions && previous_cell<=SPIDER_TEXT_CELL_OK &&
       native_text_selector.cell!=previous_cell && command.action==SPIDER_TEXT_NONE &&
       !physical && native_text_held && native_text_held<=SPIDER_TEXT_RIGHT &&
       !(native_text_held&(native_text_held-1u)))
        native_text_move_sound();
    spider_text_editor_prepare(&native_text_adapter,1,native_text_sessions,
        native_text_iterations,physical,&native_text_map,command);
}

/* Use the game's own FINISH label render call, in its original native
 * render queue. Coordinate space: 512x240. The message at y=55 and
 * the native entry at y=196 remain untouched. No opaque panel or GDI. */
typedef int (__cdecl *SpiderNativeTextDrawFn)(int,int,const char *,int,int);
typedef void (__cdecl *SpiderNativeTextColorFn)(unsigned,unsigned,unsigned);
static int __cdecl native_text_draw(int x,int y,const char *label,int arg4,int arg5) {
    static const char glyphs[26][2]={
        "A","B","C","D","E","F","G","H","I","J","K","L","M",
        "N","O","P","Q","R","S","T","U","V","W","X","Y","Z"
    };
    SpiderNativeTextDrawFn draw=(SpiderNativeTextDrawFn)(uintptr_t)0x458700u;
    SpiderNativeTextColorFn color=(SpiderNativeTextColorFn)(uintptr_t)0x458640u;
    unsigned rgb[3],i,labels[4]={0};
    uint16_t vid=0;uint32_t id=0;
    const char *guide="SOUTH SELECT   EAST BACK";
    int result;
    if(!SpiderTextEntry_Active() || !native_text_pad_ready ||
       !native_text_hwnd || GetForegroundWindow()!=native_text_hwnd ||
       y!=167 || !native_text_read(0x60d24cu,rgb,sizeof(rgb)))
        return draw(x,y,label,arg4,arg5);
    for(i=0;i<26u;i++) {
        unsigned selected=native_text_selector.cell==i;
        color(selected?128u:78u,selected?128u:68u,selected?128u:115u);
        draw(x-188+(int)(i%13u)*31,y-95+(int)(i/13u)*30,glyphs[i],arg4,arg5);
    }
    for(i=SPIDER_TEXT_CELL_SPACE;i<=SPIDER_TEXT_CELL_BACK;i++) {
        unsigned selected=native_text_selector.cell==i;
        color(selected?128u:78u,selected?128u:68u,selected?128u:115u);
        draw(x,y-36+(int)(i-SPIDER_TEXT_CELL_SPACE)*18,
             i==SPIDER_TEXT_CELL_SPACE?"SPACE":"BACKSPACE",arg4,arg5);
    }
    /* Keep the native localized FINISH string, render it only once. */
    i=native_text_selector.cell==SPIDER_TEXT_CELL_OK;
    color(i?128u:78u,i?128u:68u,i?128u:115u);
    result=draw(x,y,label,arg4,arg5);
    /* Native font guide, based on the actual SDL face labels.
     * Text-only approximation of the Dreamcast button icons. */
    if(SpiderSDL3Probe_SelectedGuideLabels(labels,&vid,&id) && id==native_text_pad_id) {
        if(!labels[0] && !labels[1]) {
            if(vid==0x054cu){labels[0]=5;labels[1]=6;}
            else if(vid==0x045eu){labels[0]=1;labels[1]=2;}
        }
        if(labels[0]==5 && labels[1]==6)guide="CROSS SELECT   CIRCLE BACK";
        else if(labels[0]==1 && labels[1]==2)guide="A SELECT   B BACK";
        else if(labels[0]==2 && labels[1]==1)guide="B SELECT   A BACK";
    }
    color(128u,128u,128u);
    draw(x,y+56,guide,arg4,arg5);
    color(rgb[0],rgb[1],rgb[2]);
    native_text_drawn=1;
    return result;
}

static int native_text_call(unsigned site,char *buffer,int first,int second,const char *label) {
    SpiderNativeTextFn original=(SpiderNativeTextFn)(uintptr_t)0x48dc10u;
    int result;
    unsigned outer=native_text_depth==0;
    char line[160];
    if(!native_text_installed)return original(buffer,first,second,label);
    if(outer) {
        native_text_thread=GetCurrentThreadId();
        native_text_site=site;
        native_text_map_checked=0;
        SpiderTextEntry_ResetPad();
        native_text_iterations=0;
        native_text_move_sounds=0;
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
            snprintf(line,sizeof(line),"TEXT-OWNER: exit session=%u result=%d updates=%u move-sound-calls=%u",
                     native_text_sessions,result,native_text_iterations,native_text_move_sounds);
            native_text_report(line);
        }
        SpiderTextEntry_ResetPad();
        native_text_site=0;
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
        if(SpiderTextEntry_Active())native_text_prepare_iteration();
        if(native_text_sessions<=32u && native_text_iterations==1u)
            native_text_report("TEXT-OWNER: first native editor input update returned");
    }
}

/* All eleven original relative CALLs must agree before the first write.
 * Protect each distinct page exactly once.
 * Abort without writing if any preflight/protection acquisition fails. */
static int native_text_trace_install(void (*logger)(const char *)) {
    static const uintptr_t sites[]={0x49e5b3u,0x49e609u,0x4a02b5u,0x4a04e0u,0x48dfe5u,0x48e032u,0x48e111u,0x48e301u,0x48de90u,0x49e5ddu,0x49e5f0u};
    static const BYTE expected[][5]={
        {0xe8,0x58,0xf6,0xfe,0xff},{0xe8,0x02,0xf6,0xfe,0xff},
        {0xe8,0x56,0xd9,0xfe,0xff},{0xe8,0x2b,0xd7,0xfe,0xff},
        {0xe8,0x36,0x77,0x07,0x00},
        {0xe8,0x19,0xc6,0x07,0x00},{0xe8,0x6a,0xe0,0x07,0x00},
        {0xe8,0x7a,0xde,0x07,0x00},{0xe8,0x6b,0xa8,0xfc,0xff},
        {0xe8,0x6e,0x36,0xfd,0xff},{0xe8,0x5b,0x36,0xfd,0xff}
    };
    const uintptr_t hooks[]={(uintptr_t)native_text_cheats1,(uintptr_t)native_text_cheats2,
                             (uintptr_t)native_text_save1,(uintptr_t)native_text_save2,
                             (uintptr_t)native_text_update,(uintptr_t)native_text_key,
                             (uintptr_t)native_text_action,(uintptr_t)native_text_action,(uintptr_t)native_text_draw,
                             (uintptr_t)native_text_cheat_result_sound,(uintptr_t)native_text_cheat_result_sound};
    uintptr_t pages[11];
    DWORD old[11],discard;
    BYTE patches[11][5];
    SYSTEM_INFO si;
    unsigned i,j,n=0,protected_count=0;
    int ok=1;
    if(native_text_installed)return 1;
    if(!logger || sizeof(void*)!=4 || (uintptr_t)GetModuleHandleA(NULL)!=0x400000u)return 0;
    /* Independently authenticate the keyboard latch reader before
     * treating a snapshot of its 256 bytes as physical-key precedence. */
    {
        static const BYTE reader[]={0x8b,0x44,0x24,0x04,0x25,0xff,0x00,0x00,0x00,
                                    0x8a,0x80,0x2c,0x79,0x6b,0x00,0xc3};
        if(memcmp((const void*)(uintptr_t)0x501cb0u,reader,sizeof(reader))!=0) {
            logger("TEXT-OWNER: refused native keyboard latch reader signature");
            return 0;
        }
    }
    /* Native font entry and RGB setter are original retail code. */
    {
        static const BYTE draw_sig[]={0xa1,0xa8,0xd5,0x60,0x00,0x25,0xff,0x00,0x00,0x00};
        static const BYTE color_sig[]={0x8b,0x44,0x24,0x04,0x8b,0x4c,0x24,0x08,0x8b,0x54,0x24,0x0c};
        if(memcmp((const void*)(uintptr_t)0x458700u,draw_sig,sizeof(draw_sig)) ||
           memcmp((const void*)(uintptr_t)0x458640u,color_sig,sizeof(color_sig))) {
            logger("TEXT-OWNER: refused native font signature");return 0;
        }
    }
    /* Optional audio addition: verify both original menu call+arguments
     * and native callee entry. A mismatch leaves text input functional. */
    {
        static const BYTE menu_sound[]={0x6a,0x00,0x68,0xff,0x3f,0x00,0x00,0x6a,0x29,
                                       0xe8,0x05,0xdc,0xfd,0xff,0x83,0xc4,0x0c};
        static const BYTE sound_entry[]={0x53,0x56,0x8b,0x74,0x24,0x0c,0x57,0x8b,0xde,0x8b,0xd6};
        native_text_move_sound_verified=
            !memcmp((const void*)(uintptr_t)0x49403du,menu_sound,sizeof(menu_sound)) &&
            !memcmp((const void*)(uintptr_t)0x471c50u,sound_entry,sizeof(sound_entry));
        /* Original CMP/JE distinguishes an accepted cheat from failure.
         * Authenticate both result branches and retain the original
         * shared volume immediate and all other callers. */
        {
            static const BYTE success_branch[]={0x83,0xfe,0xff,0x6a,0x00,
                0x68,0x00,0x20,0x00,0x00,0x74,0x13,0x6a,0x1d,
                0xe8,0x6e,0x36,0xfd,0xff};
            static const BYTE rejection_branch[]={0x6a,0x1b,0xe8,0x5b,0x36,0xfd,0xff,0x83,0xc4,0x0c};
            native_text_cheat_sound_verified=
                !memcmp((const void*)(uintptr_t)0x49e5cfu,success_branch,sizeof(success_branch)) &&
                !memcmp((const void*)(uintptr_t)0x49e5eeu,rejection_branch,sizeof(rejection_branch)) &&
                !memcmp((const void*)(uintptr_t)0x471c50u,sound_entry,sizeof(sound_entry));
            logger(native_text_cheat_sound_verified?
                "TEXT-PAD: cheat result volume boost verified (0x1D and 0x1B)":
                "TEXT-PAD: cheat result volume boost refused; native volume retained");
        }
        logger(native_text_move_sound_verified?
            "TEXT-PAD: original menu navigation sound verified (0x29)":
            "TEXT-PAD: navigation sound signature mismatch; silent navigation preserved");
    }
    GetSystemInfo(&si);
    if(!si.dwPageSize || (si.dwPageSize&(si.dwPageSize-1u)))return 0;
    for(i=0;i<11u;i++) {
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
    for(i=0;i<11u;i++)memcpy((void*)sites[i],patches[i],5u);
    for(i=0;i<11u;i++)
        if(memcmp((const void*)sites[i],patches[i],5u)!=0 ||
           !FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5u))ok=0;
    if(!ok) {
        for(i=0;i<11u;i++) {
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
    logger("TEXT-OWNER: verified eleven CALLs; Dreamcast-style native CHEATS and SAVE NAME letters with directional repeat");
    return 1;
}
#endif
