#ifndef SPIDER_NATIVE_TEXT_ENTRY_TRACE_H
#define SPIDER_NATIVE_TEXT_ENTRY_TRACE_H
/* Experimental CHEATS-only controller editor. Native save callers remain
 * diagnostic only. Install after exact SHA verification, with Log=1.
 * Original text buffers, edit/validation/sound code stay game-owned. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ddraw.h>
#include "native_text_entry_api.h"
#include "text_editor_adapter.h"

typedef int (__cdecl *SpiderNativeTextFn)(char *,int,int,const char *);
typedef void (__cdecl *SpiderNativeTextUpdateFn)(void);
static void (*native_text_report)(const char *);
static unsigned native_text_depth,native_text_iterations,native_text_sessions;
static DWORD native_text_thread;
static int native_text_installed;
static unsigned native_text_site,native_text_pad_ready,native_text_grid_ready;
static unsigned native_text_held,native_text_map_checked,native_text_reports;
static uint32_t native_text_pad_id;
static HWND native_text_hwnd;
static SpiderTextSelector native_text_selector;
static SpiderTextEditorAdapter native_text_adapter;
static SpiderTextEditorMap native_text_map;

int SpiderTextEntry_Active(void) {
    return native_text_installed && native_text_depth==1u &&
        native_text_thread==GetCurrentThreadId() &&
        (native_text_site==0x49e5b3u || native_text_site==0x49e609u);
}
void SpiderTextEntry_ResetPad(void) {
    native_text_pad_id=0;native_text_hwnd=NULL;
    native_text_pad_ready=native_text_grid_ready=0;
    spider_text_reset(&native_text_selector);
    spider_text_editor_clear(&native_text_adapter);
}
static void native_text_begin_frame(void) {
    native_text_pad_ready=native_text_grid_ready=0;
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
static void native_text_prepare_iteration(void) {
    BYTE latch[256];unsigned i;int physical=0;
    SpiderTextCommand command;
    if(!native_text_eligible() || !native_text_read(0x6b792cu,latch,sizeof(latch))) {
        SpiderTextEntry_ResetPad();return;
    }
    for(i=0;i<256u;i++)if(latch[i]==0xffu){physical=1;break;}
    command=spider_text_update(&native_text_selector,1,native_text_sessions,native_text_held,physical);
    spider_text_editor_prepare(&native_text_adapter,1,native_text_sessions,
        native_text_iterations,physical,&native_text_map,command);
}

/* Provisional in-backbuffer UI, inside the existing centered 4:3 canvas.
 * No external HWND, message loop, font-table writes or native asset edits.
 * A failed draw keeps the editor on its original keyboard input path. */
static RECT native_text_rect(const RECT *content,int l,int t,int r,int b) {
    RECT q;
    int w=content->right-content->left,h=content->bottom-content->top;
    q.left=content->left+MulDiv(l,w,640);q.right=content->left+MulDiv(r,w,640);
    q.top=content->top+MulDiv(t,h,480);q.bottom=content->top+MulDiv(b,h,480);
    return q;
}
static void native_text_draw(IDirectDrawSurface7 *surface,const RECT *content) {
    static const char glyphs[]="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    static const char *const actions[]={"SPACE","BACK","OK"};
    HDC dc=NULL;HFONT font;int saved,ok=1;unsigned i;
    HBRUSH brush=(HBRUSH)GetStockObject(DC_BRUSH);
    RECT panel;
    if(!SpiderTextEntry_Active() || !native_text_pad_ready || !surface || !content ||
       content->right-content->left<320 || content->bottom-content->top<240 ||
       GetForegroundWindow()!=native_text_hwnd)return;
    if(FAILED(IDirectDrawSurface7_GetDC(surface,&dc)) || !dc)return;
    saved=SaveDC(dc);
    if(!saved){IDirectDrawSurface7_ReleaseDC(surface,dc);return;}
    font=CreateFontA(-MulDiv(19,content->bottom-content->top,480),0,0,0,FW_BOLD,
        FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,
        ANTIALIASED_QUALITY,DEFAULT_PITCH|FF_SWISS,"Arial");
    if(!font)ok=0;
    if(ok) {
        HGDIOBJ previous=SelectObject(dc,font);
        if(!previous || previous==HGDI_ERROR || !brush)ok=0;
    }
    if(ok) {
        SetBkMode(dc,TRANSPARENT);
        panel=native_text_rect(content,140,96,500,304);
        SetDCBrushColor(dc,RGB(12,21,39));
        if(!FillRect(dc,&panel,brush))ok=0;
        for(i=0;i<39u && ok;i++) {
            int row=i<36u?(int)(i/6u):6;
            int column=i<36u?(int)(i%6u):(int)(2u*(i-36u));
            int x=150+column*57,y=102+row*28,width=i<36u?53:110;
            RECT cell=native_text_rect(content,x,y,x+width,y+25);
            char letter[2]={i<36u?glyphs[i]:0,0};
            const char *label=i<36u?letter:actions[i-36u];
            int selected=native_text_selector.cell==i;
            SetDCBrushColor(dc,selected?RGB(158,45,38):RGB(36,52,77));
            if(!FillRect(dc,&cell,brush))ok=0;
            SetTextColor(dc,selected?RGB(255,230,158):RGB(232,237,251));
            if(!DrawTextA(dc,label,-1,&cell,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX))ok=0;
        }
    }
    RestoreDC(dc,saved);
    if(font)DeleteObject(font);
    if(FAILED(IDirectDrawSurface7_ReleaseDC(surface,dc)))ok=0;
    if(ok)native_text_grid_ready=1;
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

/* All eight original relative CALLs must agree before the first write.
 * Protect each distinct page exactly once.
 * Abort without writing if any preflight/protection acquisition fails. */
static int native_text_trace_install(void (*logger)(const char *)) {
    static const uintptr_t sites[]={0x49e5b3u,0x49e609u,0x4a02b5u,0x4a04e0u,0x48dfe5u,0x48e032u,0x48e111u,0x48e301u};
    static const BYTE expected[][5]={
        {0xe8,0x58,0xf6,0xfe,0xff},{0xe8,0x02,0xf6,0xfe,0xff},
        {0xe8,0x56,0xd9,0xfe,0xff},{0xe8,0x2b,0xd7,0xfe,0xff},
        {0xe8,0x36,0x77,0x07,0x00},
        {0xe8,0x19,0xc6,0x07,0x00},{0xe8,0x6a,0xe0,0x07,0x00},
        {0xe8,0x7a,0xde,0x07,0x00}
    };
    const uintptr_t hooks[]={(uintptr_t)native_text_cheats1,(uintptr_t)native_text_cheats2,
                             (uintptr_t)native_text_save1,(uintptr_t)native_text_save2,
                             (uintptr_t)native_text_update,(uintptr_t)native_text_key,
                             (uintptr_t)native_text_action,(uintptr_t)native_text_action};
    uintptr_t pages[8];
    DWORD old[8],discard;
    BYTE patches[8][5];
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
    GetSystemInfo(&si);
    if(!si.dwPageSize || (si.dwPageSize&(si.dwPageSize-1u)))return 0;
    for(i=0;i<8u;i++) {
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
    for(i=0;i<8u;i++)memcpy((void*)sites[i],patches[i],5u);
    for(i=0;i<8u;i++)
        if(memcmp((const void*)sites[i],patches[i],5u)!=0 ||
           !FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5u))ok=0;
    if(!ok) {
        for(i=0;i<8u;i++) {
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
    logger("TEXT-OWNER: verified eight CALLs; experimental CHEATS controller input, saves diagnostic only");
    return 1;
}
#endif
