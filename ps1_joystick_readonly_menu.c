/*
 * Experimental read-only native Joystick Configuration screen.
 * This module is deliberately separate from gamepad_ui_profile.c:
 * the DS4/DirectInput bridge never edits original game code or vtables.
 *
 * The installer is shared by two exclusively identified profiles:
 * Sony DS4+PS1 preview (manually opt-in) or Xbox360-compatible
 * (automatic after the original config bootstrap). Both use the same
 * immutable, SHA-pinned joystick-only capture lock. Never installs
 * twice or changes keyboard editing. No on-disk EXE, gameplay
 * mapping, or user INI preferences are modified by this module.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "ps1_joystick_readonly_menu.h"
#include "sdl3_controller_setup.h"
#include "virtual_spidey_cfg.h"
#include "sdl3_gamepad_probe.h"
#include "controller_guide_footer.h"

static void (*ps1_menu_logger)(const char *)=NULL;
/* The native machine-code patch is immutable during this process.
 * 1 = Sony/PS1 labels, 2 = Xbox A/B with numeric fallback. */
static unsigned readonly_installed_mode=0;
static unsigned readonly_label_mode=0;
static void report(const char *msg) {
  if(ps1_menu_logger)ps1_menu_logger(msg);
}
/* Optional bypass of the OLD action-list submenu: the original
 * PCSHELL_DoControllerConfig(bool) begins at exact EXE VA 0x0050CE70.
 * The original 2001 title loads it for both Keyboard and Joystick, so
 * do NOT patch the native function entry itself: Keyboard must still
 * execute its full untouched original implementation.
 *
 * Instead, locate the original x86 direct CALLs to that exact native
 * function in executable .text, verify uniqueness and their targets,
 * and patch only their 5-byte relative CALL destinations. Our wrapper
 * forwards native-mode=1 Keyboard directly to ORIGINAL 0x50CE70 and
 * opens SDL3 directly for native-mode=0 Joystick. It never changes menu state, action
 * assignments or original joystick/keyboard data tables. On any
 * ambiguous signature or write failure, FAIL CLOSED to the existing
 * old-menu -> SDL3 TEST PREVIEW row path.
 *
 * In-game hardware must verify which boolean is Joystick before this
 * optional experimental redirect is considered final. */
#define SPIDER_NATIVE_CONTROLLER_CONFIG_VA 0x0050CE70u
enum { SPIDER_DIRECT_ENTRY_MAX_CALLS=4u };
static int direct_entry_attempted=0,direct_entry_installed=0;
typedef void (__cdecl *SpiderNativeControllerConfigFn)(int);

/* These five exact CALL instructions are verified against the retail
 * function archives for 0x50CE70, 0x50D2F0 and 0x4401B0. Keep native
 * CMenu::Display (including expanding-box animation), but suppress its
 * text only during the two Joystick-owned calls. Keyboard is untouched.
 * Back is the separate original trigger at 0x50D397, never redirected. */
static int guide_hide_rows=0;
typedef void (__thiscall *SpiderGuideMenuMethod)(void *);
typedef int (__cdecl *SpiderGuideText)(int,int,const char *,int,unsigned);
typedef unsigned char (__cdecl *SpiderGuideTriggers)(unsigned,int,int);
static int __cdecl spider_guide_menu_text(int x,int y,const char *s,int a,unsigned b) {
  if(guide_hide_rows)return 0;
  return ((SpiderGuideText)(uintptr_t)0x00458700u)(x,y,s,a,b);
}
static void spider_guide_footer_button(int x,int y,unsigned position,const char *label) {
  const COLORREF color=SpiderSDL3ControllerSetup_GuideButtonColor(position);
  const unsigned char r=GetRValue(color),g=GetGValue(color),b=GetBValue(color);
  ((void (__cdecl *)(unsigned char,unsigned char,unsigned char,int))
      (uintptr_t)0x00458640u)(r,g,b,0);
  ((void (__cdecl *)(unsigned char,unsigned char,unsigned char))
      (uintptr_t)0x00458670u)(r*3/4,g*3/4,b*3/4);
  ((SpiderGuideText)(uintptr_t)0x00458700u)(x,y,label,0,0x1000u);
  ((void (__cdecl *)(unsigned char,unsigned char,unsigned char,int))
      (uintptr_t)0x00458640u)(255,255,255,0);
  ((void (__cdecl *)(unsigned char,unsigned char,unsigned char))
      (uintptr_t)0x00458670u)(190,185,255);
}
static void spider_guide_footer(const char *toggle,const char *back) {
  int (__cdecl *width)(const char *)=(void *)(uintptr_t)0x004586C0u;
  const char *south=SpiderSDL3ControllerSetup_GuideButton(0);
  const char *east=SpiderSDL3ControllerSetup_GuideButton(1);
  SpiderGuideFooterLayout layout;
  if(spider_guide_footer_layout(width(south),width("TOGGLE"),width(east),
                                width("RETURN"),width(" "),&layout)) {
    ((void (__cdecl *)(unsigned char))(uintptr_t)0x00458610u)(1);
    spider_guide_footer_button(layout.toggle_button,210,0,south);
    ((SpiderGuideText)(uintptr_t)0x00458700u)(layout.toggle_action,210,"TOGGLE",0,0x1000u);
    spider_guide_footer_button(layout.return_button,210,1,east);
    ((SpiderGuideText)(uintptr_t)0x00458700u)(layout.return_action,210,"RETURN",0,0x1000u);
  } else {
    /* Keep a readable single line if native font metrics are unavailable. */
    ((void (__cdecl *)(unsigned char))(uintptr_t)0x00458610u)(0);
    ((SpiderGuideText)(uintptr_t)0x00458700u)(128,210,toggle,0,0x1000u);
    ((SpiderGuideText)(uintptr_t)0x00458700u)(384,210,back,0,0x1000u);
  }
}
static void spider_guide_native_labels(void) {
  /* One immutable action map, presentation only. The selected SDL
   * controller supplies the physical face labels for this exact frame. */
  unsigned family,i;
  char punch[32],web[32],kick[32],jump[32],toggle[48],back[48];
  const int vibration_on=SpiderCfg_VibrationsEnabled();
  struct {int x,y; const char *s;} labels[]={
    {25,80,"AIM"},
    {390,64,"SWING"}, {390,80,"ZIPLINE"},
    {25,112,"D PAD MOVE"}, {25,134,"STICK MOVE"},
    {186,56,"BACK PAUSE"},
    {390,97,web}, {390,113,kick}, {390,129,jump}, {390,144,punch}
  };
  SpiderSDL3ControllerSetup_RefreshGuide();
  family=SpiderSDL3ControllerSetup_GuideFamily();
  if(family==1) {
    labels[0].s="L1 AIM";labels[1].s="R2 SWING";
    labels[2].s="R1 ZIPLINE";labels[5].s="SHARE PAUSE";
  } else if(family==2) {
    labels[0].s="LB AIM";labels[1].s="RT SWING";
    labels[2].s="RB ZIPLINE";labels[5].s="BACK PAUSE";
  } else if(family==3) {
    labels[0].s="L AIM";labels[1].s="ZR SWING";
    labels[2].s="R ZIPLINE";labels[5].s="MINUS PAUSE";
  } else {
    labels[0].s="LB AIM";labels[1].s="RT SWING";
    labels[2].s="RB ZIPLINE";labels[5].s="BACK PAUSE";
  }
  if(family==2 || family==3) {
    labels[3].s="STICK MOVE";labels[4].s="D PAD MOVE";
  }
  snprintf(punch,sizeof(punch),"%s PUNCH",SpiderSDL3ControllerSetup_GuideButton(2));
  snprintf(web,sizeof(web),"%s WEB",SpiderSDL3ControllerSetup_GuideButton(3));
  snprintf(kick,sizeof(kick),"%s KICK",SpiderSDL3ControllerSetup_GuideButton(1));
  snprintf(jump,sizeof(jump),"%s JUMP",SpiderSDL3ControllerSetup_GuideButton(0));
  snprintf(toggle,sizeof(toggle),"%s TOGGLE",SpiderSDL3ControllerSetup_GuideButton(0));
  snprintf(back,sizeof(back),"%s RETURN",SpiderSDL3ControllerSetup_GuideButton(1));
  ((void (__cdecl *)(void))(uintptr_t)0x0047A370u)(); /* PShell_NormalFont */
  ((void (__cdecl *)(unsigned char))(uintptr_t)0x00458610u)(1);
  ((void (__cdecl *)(int))(uintptr_t)0x00458620u)(140);
  ((void (__cdecl *)(unsigned char,unsigned char,unsigned char,int))
     (uintptr_t)0x00458640u)(255,255,255,0);
  ((void (__cdecl *)(unsigned char,unsigned char,unsigned char))
     (uintptr_t)0x00458670u)(190,185,255);
  for(i=0;i<sizeof(labels)/sizeof(labels[0]);++i)
    ((SpiderGuideText)(uintptr_t)0x00458700u)(
       labels[i].x,labels[i].y,labels[i].s,0,0x1000u);
  /* Retail Mess_SetJustification(0) selects centered text: the underlying
   * font renderer subtracts half the actual glyph advance from x.
   * Center at x=256 on its original 512-unit canvas, not by guessing
   * character widths for different button labels. */
  ((void (__cdecl *)(unsigned char))(uintptr_t)0x00458610u)(0);
  if(vibration_on) {
    ((void (__cdecl *)(unsigned char,unsigned char,unsigned char,int))
      (uintptr_t)0x00458640u)(150,230,156,0);
    ((void (__cdecl *)(unsigned char,unsigned char,unsigned char))
      (uintptr_t)0x00458670u)(105,185,121);
  }
  ((SpiderGuideText)(uintptr_t)0x00458700u)(
      256,181,vibration_on?"VIBRATION ON":"VIBRATION OFF",0,0x1000u);
  ((void (__cdecl *)(unsigned char,unsigned char,unsigned char,int))
      (uintptr_t)0x00458640u)(255,255,255,0);
  ((void (__cdecl *)(unsigned char,unsigned char,unsigned char))
      (uintptr_t)0x00458670u)(190,185,255);
  if(SpiderSDL3ControllerSetup_VibrationSaveFailed())
    ((SpiderGuideText)(uintptr_t)0x00458700u)(256,192,"SAVE FAILED",0,0x1000u);
  spider_guide_footer(toggle,back);
  /* Leave the native font in exactly the original guide's final state. */
  ((void (__cdecl *)(unsigned char))(uintptr_t)0x00458610u)(1);
  ((void (__cdecl *)(int))(uintptr_t)0x00458620u)(256);
}
static void __fastcall spider_guide_display_left(void *menu,void *unused) {
  int old=guide_hide_rows;
  (void)unused;
  guide_hide_rows=SpiderSDL3ControllerSetup_IsNativeActive();
  ((SpiderGuideMenuMethod)(uintptr_t)0x004401B0u)(menu);
  guide_hide_rows=old;
}
static void __fastcall spider_guide_display_right(void *menu,void *unused) {
  spider_guide_display_left(menu,unused);
  if(SpiderSDL3ControllerSetup_IsNativeActive()) {
    spider_guide_native_labels();
    SpiderSDL3ControllerSetup_OnNativeFrame();
  }
}
static void __fastcall spider_guide_update(void *menu,void *unused) {
  (void)unused;
  if(!SpiderSDL3ControllerSetup_IsNativeActive())
    ((SpiderGuideMenuMethod)(uintptr_t)0x00440600u)(menu);
}
static unsigned char __cdecl spider_guide_confirm(unsigned mask,int a,int b) {
  if(SpiderSDL3ControllerSetup_IsNativeActive()) {
    SpiderSDL3ControllerSetup_PollVibration();
    return 0; /* keep the original action editor blocked */
  }
  return ((SpiderGuideTriggers)(uintptr_t)0x0050C180u)(mask,a,b);
}
static void __cdecl spider_sdl3_direct_controller_menu(int native_mode) {
  static unsigned logs=0u;
  char line[180];
  /* Proven in hardware: the original PCShell config selector uses 0
   * for Joystick, 1 for Keyboard. The former wrapper assumed the
   * opposite: 2026-11-01 GE-Proton build 7862a25 logged "Keyboard
   * configuration forwarded" when user selected the Joystick menu.
   * Never forward an inverted argument to the original game. */
  const int is_joystick=(native_mode==0);
  if(logs++<16u) {
    snprintf(line,sizeof(line),
      "SDL3-DIRECT-ENTRY: INVOKED native-mode=%d interpreted=%s",
      native_mode,native_mode==0?"Joystick":
      native_mode==1?"Keyboard":"unknown/fallback");
    report(line);
  }
  if(is_joystick && SpiderSDL3ControllerSetup_Enabled()) {
    /* Open the ORIGINAL game's Joystick configuration screen. Its mapping
     * mutation/capture is disabled by our SHA-guarded native patch, while
     * the controller guide is composited on the game's DirectDraw surface.
     * If the native guard is unavailable, do not expose writable bindings. */
    if(!SpiderSDL3_InstallGenericReadOnlyJoystick(ps1_menu_logger)) {
      report("SDL3-NATIVE-GUIDE: REFUSED unsafe writable Joystick menu; original options screen preserved");
      return;
    }
    SpiderSDL3ControllerSetup_OnNativeEnter();
    report("SDL3-DIRECT-ENTRY: Joystick selected (mode=0); enter native read-only controller menu with in-game guide");
    ((SpiderNativeControllerConfigFn)(uintptr_t)
      SPIDER_NATIVE_CONTROLLER_CONFIG_VA)(native_mode);
    /* Retail function contains the entire native controller-screen loop.
     * Its return is the authoritative exit, not the persistent mode flag. */
    SpiderSDL3ControllerSetup_OnNativeExit();
    return;
  } else if(native_mode==1) {
    if(logs<18u)
      report("SDL3-DIRECT-ENTRY: Keyboard selected (mode=1); original game configuration preserved");
  } else if(!is_joystick) {
    report("SDL3-DIRECT-ENTRY: unexpected native mode; forwarding unchanged to original game");
  }
  ((SpiderNativeControllerConfigFn)(uintptr_t)
    SPIDER_NATIVE_CONTROLLER_CONFIG_VA)(native_mode);
}
static int spider_sdl3_patch_native_call(BYTE *site,const BYTE *replacement,
                                        BYTE old_bytes[5]) {
  DWORD old=0,ignored=0;
  if(!site || !replacement || !old_bytes)return 0;
  if(!VirtualProtect(site,5u,PAGE_EXECUTE_READWRITE,&old))return 0;
  memcpy(old_bytes,site,5u);
  memcpy(site,replacement,5u);
  FlushInstructionCache(GetCurrentProcess(),site,5u);
  if(!VirtualProtect(site,5u,old,&ignored)) {
    /* Restore the original machine call when page protection fails. */
    memcpy(site,old_bytes,5u);
    FlushInstructionCache(GetCurrentProcess(),site,5u);
    VirtualProtect(site,5u,old,&ignored);
    return 0;
  }
  return 1;
}
int SpiderSDL3_InstallDirectJoystickEntry(void (*logger)(const char *)) {
  BYTE *base=(BYTE *)GetModuleHandleA(NULL);
  IMAGE_DOS_HEADER *dos;
  IMAGE_NT_HEADERS32 *nt;
  IMAGE_SECTION_HEADER *section;
  BYTE *found[SPIDER_DIRECT_ENTRY_MAX_CALLS+5u]={NULL};
  BYTE old_bytes[SPIDER_DIRECT_ENTRY_MAX_CALLS+5u][5]={{0}};
  const struct {uintptr_t va; BYTE bytes[5]; uintptr_t replacement;} guide_sites[]={
    {0x0050CFBFu,{0xE8,0xEC,0x31,0xF3,0xFF},(uintptr_t)&spider_guide_display_left},
    {0x0050CFCAu,{0xE8,0xE1,0x31,0xF3,0xFF},(uintptr_t)&spider_guide_display_right},
    {0x00440486u,{0xE8,0x75,0x82,0x01,0x00},(uintptr_t)&spider_guide_menu_text},
    {0x0050D338u,{0xE8,0xC3,0x32,0xF3,0xFF},(uintptr_t)&spider_guide_update},
    {0x0050D3DBu,{0xE8,0xA0,0xED,0xFF,0xFF},(uintptr_t)&spider_guide_confirm}
  };
  unsigned i,j,count=0u,written=0u,entry_count=0u;
  char line[192];
  if(!SpiderSDL3ControllerSetup_Enabled())return 0;
  if(direct_entry_installed)return 1;
  if(direct_entry_attempted)return 0;
  direct_entry_attempted=1;
  if(logger)ps1_menu_logger=logger;
  report("SDL3-DIRECT-ENTRY: INSTALL attempt on original game flip thread");
  if(!base || (uintptr_t)base!=0x00400000u) {
    report("SDL3-DIRECT-ENTRY: REFUSED unexpected EXE image base");
    return 0;
  }
  dos=(IMAGE_DOS_HEADER *)(void *)base;
  if(dos->e_magic!=IMAGE_DOS_SIGNATURE ||
     dos->e_lfanew<0x40 || dos->e_lfanew>0x1000) {
    report("SDL3-DIRECT-ENTRY: REFUSED invalid DOS header");
    return 0;
  }
  nt=(IMAGE_NT_HEADERS32 *)(void *)(base+dos->e_lfanew);
  if(nt->Signature!=IMAGE_NT_SIGNATURE ||
     nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
     nt->OptionalHeader.ImageBase!=0x00400000u ||
     /* Original retail SHA-256-verified SpideyPC.exe has SizeOfImage
      * 0x02A0D000 (42.05 MiB), measured in GE-Proton's PE header.
      * The previous arbitrary 32 MiB upper bound rejected this exact
      * supported image and silently retained the legacy Joystick menu.
      * Demand the exact expected size rather than widening a loose cap;
      * mismatched binaries fail closed. */
     nt->OptionalHeader.SizeOfImage!=0x02A0D000u ||
     nt->FileHeader.NumberOfSections==0 ||
     nt->FileHeader.NumberOfSections>32) {
    snprintf(line,sizeof(line),
      "SDL3-DIRECT-ENTRY: REFUSED PE header magic=%04X base=%08lX size=%08lX sections=%u",
      (unsigned)nt->OptionalHeader.Magic,
      (unsigned long)nt->OptionalHeader.ImageBase,
      (unsigned long)nt->OptionalHeader.SizeOfImage,
      (unsigned)nt->FileHeader.NumberOfSections);
    report(line);
    return 0;
  }
  snprintf(line,sizeof(line),"SDL3-DIRECT-ENTRY: valid PE size=%08lX sections=%u",
    (unsigned long)nt->OptionalHeader.SizeOfImage,
    (unsigned)nt->FileHeader.NumberOfSections);
  report(line);
  /* Scan original code, never data and never a DLL. Match direct
   * CALL+rel32 exactly targeting 0x50CE70 in executable PE section(s).
   * Calls outside PCShell/options code are rejected. */
  section=IMAGE_FIRST_SECTION(nt);
  for(i=0;i<nt->FileHeader.NumberOfSections;i++) {
    BYTE *start;
    uint32_t length,va;
    if(!(section[i].Characteristics&IMAGE_SCN_MEM_EXECUTE))continue;
    va=section[i].VirtualAddress;
    length=section[i].Misc.VirtualSize;
    if(va>=nt->OptionalHeader.SizeOfImage ||
       length>nt->OptionalHeader.SizeOfImage-va) {
      snprintf(line,sizeof(line),
        "SDL3-DIRECT-ENTRY: REFUSED section=%u bounds RVA=%08lX len=%08lX image=%08lX",
        i,(unsigned long)va,(unsigned long)length,
        (unsigned long)nt->OptionalHeader.SizeOfImage);
      report(line);
      return 0;
    }
    if(length<5u)continue;
    start=base+va;
    for(j=0;j+5u<=length;j++) {
      uint32_t relative,target;
      uintptr_t call_va=(uintptr_t)(start+j);
      if(start[j]!=0xE8u)continue;
      memcpy(&relative,start+j+1u,4u);
      target=(uint32_t)(call_va+5u)+(uint32_t)relative;
      if(target!=SPIDER_NATIVE_CONTROLLER_CONFIG_VA)continue;
      if(call_va<0x00480000u || call_va>=0x00530000u ||
         count>=SPIDER_DIRECT_ENTRY_MAX_CALLS) {
        report("SDL3-DIRECT-ENTRY: REFUSED unexpected/excess caller of native config function");
        return 0;
      }
      found[count++]=start+j;
    }
  }
  if(count==0u) {
    report("SDL3-DIRECT-ENTRY: REFUSED no direct CALL rel32 to 0x0050CE70; possible indirect call; old menu preserved");
    return 0;
  }
  entry_count=count;
  /* All five native guide CALLs must match before any patch is written.
   * The original direct-entry CALLs and guide hooks share one rollback. */
  for(i=0;i<sizeof(guide_sites)/sizeof(guide_sites[0]);++i) {
    BYTE *site=(BYTE *)guide_sites[i].va;
    MEMORY_BASIC_INFORMATION mbi;
    if(VirtualQuery(site,&mbi,sizeof(mbi))!=sizeof(mbi) ||
       mbi.State!=MEM_COMMIT || (mbi.Protect&(PAGE_NOACCESS|PAGE_GUARD)) ||
       memcmp(site,guide_sites[i].bytes,5u)!=0) {
      report("SDL3-NATIVE-GUIDE: REFUSED original draw/update/confirm CALL mismatch; no guide hooks written");
      return 0;
    }
    found[count++]=site;
  }
  for(i=0;i<count;i++) {
    BYTE patch[5];
    uintptr_t replacement=i<entry_count?
      (uintptr_t)&spider_sdl3_direct_controller_menu:
      guide_sites[i-entry_count].replacement;
    uint32_t rel=(uint32_t)replacement-
      ((uint32_t)(uintptr_t)found[i]+5u);
    patch[0]=0xE8u;
    memcpy(patch+1,&rel,sizeof(rel));
    /* No patch until every original native CALL has been verified. */
    if(found[i][0]!=0xE8u)return 0;
    if(!spider_sdl3_patch_native_call(found[i],patch,old_bytes[i]))break;
    written++;
  }
  if(written!=count) {
    while(written) {
      DWORD old,unused;
      BYTE *site=found[--written];
      if(VirtualProtect(site,5u,PAGE_EXECUTE_READWRITE,&old)) {
        memcpy(site,old_bytes[written],5u);
        FlushInstructionCache(GetCurrentProcess(),site,5u);
        VirtualProtect(site,5u,old,&unused);
      }
    }
    report("SDL3-DIRECT-ENTRY: REFUSED partial install; rollback attempted; native menu preserved");
    return 0;
  }
  direct_entry_installed=1;
  snprintf(line,sizeof(line),
    "SDL3-DIRECT-ENTRY: ACTIVE intercepted original PCSHELL_DoControllerConfig CALL(s)=%u, function=0x%08X; Keyboard passthrough, Joystick -> SDL3",
    entry_count,SPIDER_NATIVE_CONTROLLER_CONFIG_VA);
  report(line);
  report("SDL3-NATIVE-GUIDE: verified five native CALL hooks; old rows hidden at source, selection/confirm disabled, original Back and expanding boxes retained");
  return 1;
}

/* Original callsite 0x50D4A9 invokes the zero-argument void native
 * PCINPUT_RestoreDefaultControllerSettings(). Replacing CALL with five
 * NOPs made it impossible to determine whether the menu actually took
 * this path. Use a normal cdecl void no-op instead, preserving the
 * original caller's CALL/RET control flow. No native mappings are
 * restored and the on-disk joystick preferences remain untouched.
 * Rate-limit logging because this may be reached repeatedly if the
 * original menu is stuck awaiting a selection release. */
static void __cdecl spider_joystick_restore_denied(void) {
  static LONG blocked=0;
  /* This exact callsite is inside original Joystick Configuration.
   * In the experimental user-wizard mode it becomes a safe menu command,
   * NEVER the original restore-defaults action. Native seven-action
   * assignments stay locked until SDL3 gameplay bridge is validated. */
  LONG n=InterlockedIncrement(&blocked);
  if(n<=8 || n%64==0) {
    char line[195];
    snprintf(line,sizeof(line),
      "GAMEPAD-READONLY: RESTORE-DEFAULT intercepted count=%ld at original 0x50D4A9; no controller bindings changed [CALL/RET preserved]",
      (long)n);
    report(line);
  }
}

/* Native initActionMaps (0x50D0F0) appends "restore default settings"
 * after 14 action rows. Replacing the native Restore handler with a no-op
 * leaves that selectable row and still enters the game's refresh path.
 * Remove the ROW instead, only for Joystick; Keyboard stays untouched.
 *
 * x86 ABI: original CMenu::AddEntry is thiscall (this in ECX and one
 * stack argument, callee pops 4 bytes). A __fastcall function with one
 * dummy EDX argument matches that ABI, including RET 4. */
typedef void (__thiscall *SpiderCMenuAddEntry)(void *,const char *);
static void __fastcall spider_joystick_restore_row_addentry(
    void *native_menu,void *unused_edx,const char *label) {
  (void)unused_edx;
  if(*(const volatile DWORD *)(uintptr_t)0x00AC129Cu!=0u) {
    static LONG suppressed=0;
    if(SpiderSDL3ControllerSetup_Enabled()) {
      /* Keep left/right CMenu rows aligned; no altered action indexes.
       * The original RestoreDefaults call is already replaced above. */
      const void *left=*(void *const volatile *)(uintptr_t)0x00AC11B4u;
      const char *text=" "; /* no extra selectable setup action */
      (void)left;
      ((SpiderCMenuAddEntry)(uintptr_t)0x0043FFF0u)(native_menu,text);
      if(InterlockedIncrement(&suppressed)==1)
        report("SDL3-NATIVE-GUIDE: obsolete Restore Defaults row neutralized in original Joystick menu; keyboard unchanged");
    } else {
      if(InterlockedIncrement(&suppressed)==1)
        report("GAMEPAD-READONLY: Restore Default ROW OMITTED in Joystick (and matching placeholder); 14 action entries kept, Keyboard restore preserved");
    }
    return;
  }
  ((SpiderCMenuAddEntry)(uintptr_t)0x0043FFF0u)(native_menu,label);
}

/* Original initActionMaps assembly validated from 5296368.bin:
 *   0x50D2BB mov ecx,[0x54B7B4]   (pointer to restore string)
 *   0x50D2C1 push ecx
 *   0x50D2C2 mov ecx,[0xAC11B4]   (left menu)
 *   0x50D2C8 call 0x43FFF0       (restore row)
 *   0x50D2CD mov ecx,[0xAC12A0]   (right menu)
 *   0x50D2D3 push 0x56EB54       (placeholder string)
 *   0x50D2D8 call 0x43FFF0       (matching placeholder row)
 * Both sites have exact SHA-pinned 5-byte instruction signatures in
 * ps1_joystick_readonly_menu.h and run through all-site preflight. */
/* Called instead of just the one original joystick-only sprintf at
 * 0x50D28C. The native CMenu::AddEntry that follows keeps ownership of
 * its own text and drawing, so we do not need a custom renderer. */
static int __cdecl spider_ps1_joystick_name(char *destination,
                                            const char *original_format,
                                            unsigned button) {
  (void)original_format;
  if(!destination)return 0;
  /* No manufacturer or model is assumed from DirectInput button index. */
  if(button==0x4000u)return snprintf(destination,
    SPIDER_PS1_JOYSTICK_LABEL_CAPACITY,"NONE");
  return snprintf(destination,SPIDER_PS1_JOYSTICK_LABEL_CAPACITY,
                  "button %u",button);
}

/* Native processControllerScreen at 0x50D2F0 has two distinct
 * joystick-assignment branches and an original per-frame cleanup at
 * 0x50D852. Jumping to the original cleanup at the two *post-poll*
 * assignment-entry sites makes controller key presses inert, but does
 * not change the menu's existing normal navigation and Escape/Back.
 *
 * The verified restore-defaults site is replaced with a cdecl no-op
 * CALL (retaining the native CALL/RET shape and logging activation);
 * the original setter is NOP'd as defense in depth. The 7-entry virtual profile and
 * persistent user mapping are independent of these menu-only edits.
 * All sites are verified BEFORE any code memory is written. */
static int ps1_patch_readonly_site(BYTE *address,const BYTE *replacement,
                                   unsigned n,BYTE *saved) {
  DWORD old,ignored;
  if(!address || !replacement || n<5u || n>6u)return 0;
  if(!VirtualProtect(address,n,PAGE_EXECUTE_READWRITE,&old))return 0;
  memcpy(saved,address,n);
  memcpy(address,replacement,n);
  FlushInstructionCache(GetCurrentProcess(),address,n);
  if(!VirtualProtect(address,n,old,&ignored)){
    /* Even a protection-restore failure must not leave an unknown
     * partial joystick menu patch installed. */
    memcpy(address,saved,n);
    FlushInstructionCache(GetCurrentProcess(),address,n);
    VirtualProtect(address,n,old,&ignored);
    return 0;
  }
  return 1;
}
static int spider_install_readonly_joystick(unsigned mode,
                                           void (*logger)(const char *)) {
  ps1_menu_logger=logger;
  if(mode!=1u && mode!=2u && mode!=3u)return 0;
  if(readonly_installed_mode) {
    /* Sony and Xbox share the SAME validated eight native patch sites;
     * only the on-screen physical button names differ. A pad swap may
     * change the display profile without re-patching machine code or
     * modifying the current game's seven action bindings. */
    if(readonly_label_mode!=mode) {
      readonly_label_mode=mode;
      report(mode==1u?
        "GAMEPAD-READONLY: live controller labels changed to DS4 (native action mapping unchanged)":
        mode==2u?"GAMEPAD-READONLY: live controller labels changed to Xbox360 (native action mapping unchanged)":
        "SDL3-SETUP: generic button numbers for unknown/absent native joystick (read-only)");
    }
    return 1;
  }
  static const BYTE nop5[5]={0x90u,0x90u,0x90u,0x90u,0x90u};
  SpiderPS1JoystickReadOnlySite live_sites[SPIDER_PS1_JOYSTICK_READONLY_SITE_COUNT];
  BYTE replacements[SPIDER_PS1_JOYSTICK_READONLY_SITE_COUNT][6]={{0}};
  BYTE backups[SPIDER_PS1_JOYSTICK_READONLY_SITE_COUNT][6]={{0}};
  BYTE *base=(BYTE *)GetModuleHandleA(NULL);
  IMAGE_DOS_HEADER *dos;
  IMAGE_NT_HEADERS32 *nt;
  unsigned i,installed=0;
  BYTE *capture_thunk=NULL;
  char line[220];
  if(!base || (uintptr_t)base!=0x00400000u)return 0;
  dos=(IMAGE_DOS_HEADER *)(void *)base;
  if(dos->e_magic!=IMAGE_DOS_SIGNATURE ||
     dos->e_lfanew<0x40 || dos->e_lfanew>0x1000)return 0;
  nt=(IMAGE_NT_HEADERS32 *)(void *)(base+dos->e_lfanew);
  if(nt->Signature!=IMAGE_NT_SIGNATURE ||
     nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
     nt->OptionalHeader.ImageBase!=0x00400000u ||
     nt->OptionalHeader.SizeOfImage<0x00110000u ||
     nt->OptionalHeader.SizeOfImage>0x10000000u)return 0;
  memcpy(live_sites,spider_ps1_readonly_sites,sizeof(live_sites));

  /* Verify every exact original machine instruction and writable text
   * window, including the original input branch/callsite signatures.
   * This strict preflight prevents patches on unknown binaries. */
  for(i=0;i<SPIDER_PS1_JOYSTICK_READONLY_SITE_COUNT;i++){
    const SpiderPS1JoystickReadOnlySite *p=&live_sites[i];
    const BYTE *location=(const BYTE *)(uintptr_t)p->virtual_address;
    MEMORY_BASIC_INFORMATION mbi;
    uintptr_t addr=(uintptr_t)location,region;
    DWORD prot;
    if(p->virtual_address<0x00400000u ||
       p->virtual_address-0x00400000u>nt->OptionalHeader.SizeOfImage-p->size ||
       VirtualQuery(location,&mbi,sizeof(mbi))!=sizeof(mbi) ||
       mbi.State!=MEM_COMMIT || (mbi.Protect&(PAGE_NOACCESS|PAGE_GUARD))) {
      report("GAMEPAD-PS1: JOYSTICK-READONLY REFUSED invalid native instruction memory");
      return 0;
    }
    prot=mbi.Protect&0xffu;
    region=(uintptr_t)mbi.BaseAddress;
    if(addr<region || addr-region>=mbi.RegionSize ||
       mbi.RegionSize-(addr-region)<p->size ||
       !(prot==PAGE_EXECUTE || prot==PAGE_EXECUTE_READ ||
         prot==PAGE_EXECUTE_READWRITE || prot==PAGE_EXECUTE_WRITECOPY) ||
       memcmp(location,p->original,p->size)!=0) {
      snprintf(line,sizeof(line),
        "GAMEPAD-PS1: JOYSTICK-READONLY REFUSED unexpected original bytes/protection at VA=0x%08lX",
        (unsigned long)p->virtual_address);
      report(line);
      return 0;
    }
  }

  /* The original controller screen has a pre-capture transition
   * at 0x50D3FA (before its PRESS-A-BUTTON prompt). Merely neutralizing
   * the mapping setter still allows that prompt to appear.
   *
   * This tiny original-x86 thunk checks native gActionMapRelated at
   * 0xAC129C. A nonzero value means Joystick Configuration: jump to
   * 0x50D872 (the ORIGINAL function cleanup/return). When zero
   * (Keyboard Configuration), replay the two overwritten original
   * PUSH instructions and jump back to 0x50D400. We never change
   * keyboard remapping, existing CMenu navigation or exit ownership.
   *
   * Assembly: push eax; mov eax,[0xAC129C]; test eax,eax; pop eax;
   *           jnz game_end; push ebp; push 0x2000; jmp game_resume.
   * The binary is static except the two verified rel32 displacements.
   */
  {
    static const BYTE code[]={
      0x50u,0xA1u,0x9Cu,0x12u,0xACu,0x00u,
      0x85u,0xC0u,0x58u,
      0x0Fu,0x85u,0u,0u,0u,0u,
      0x55u,0x68u,0x00u,0x20u,0x00u,0x00u,
      0xE9u,0u,0u,0u,0u};
    DWORD old,unused;
    uint32_t joystick_end,keyboard_continue;
    capture_thunk=(BYTE *)VirtualAlloc(NULL,sizeof(code),
                        MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if(!capture_thunk){
      report("GAMEPAD-PS1: JOYSTICK-READONLY REFUSED could not allocate native capture gate");
      return 0;
    }
    memcpy(capture_thunk,code,sizeof(code));
    joystick_end=0x0050D872u-
       ((uint32_t)(uintptr_t)capture_thunk+15u);
    keyboard_continue=0x0050D400u-
       ((uint32_t)(uintptr_t)capture_thunk+sizeof(code));
    memcpy(capture_thunk+11,&joystick_end,sizeof(joystick_end));
    memcpy(capture_thunk+22,&keyboard_continue,sizeof(keyboard_continue));
    if(!VirtualProtect(capture_thunk,sizeof(code),PAGE_EXECUTE_READ,&old)){
      VirtualFree(capture_thunk,0,MEM_RELEASE);
      report("GAMEPAD-PS1: JOYSTICK-READONLY REFUSED cannot protect capture gate executable memory");
      return 0;
    }
    FlushInstructionCache(GetCurrentProcess(),capture_thunk,sizeof(code));
    (void)unused;
  }
  replacements[1][0]=0xE8u; /* original CALL/RET; safe no-op logger */
  {
    uint32_t rel=(uint32_t)(uintptr_t)&spider_joystick_restore_denied-
       (spider_ps1_readonly_sites[1].virtual_address+5u);
    memcpy(&replacements[1][1],&rel,sizeof(rel));
  }
  memcpy(replacements[4],nop5,5u); /* native controller action setter */
  replacements[0][0]=0xE8u; /* CALL joystick-only name formatter */
  {
    uint32_t rel=(uint32_t)(uintptr_t)&spider_ps1_joystick_name-
                 (spider_ps1_readonly_sites[0].virtual_address+5u);
    memcpy(&replacements[0][1],&rel,sizeof(rel));
  }
  /* CRITICAL KEYBOARD REGRESSION FIX: original processControllerScreen
   * 0x50D51C is inside the KEYBOARD-only branch (the native test at
   * 0x50D4D7 jumps to JOYSTICK branch 0x50D683). Our earlier unconditional
   * JMP at 0x50D51C prevented keyboard capture from completing.
   * Keep this original instruction UNCHANGED (verified in the 8-site
   * preflight), while the guarded 0x50D3FA capture gate still blocks
   * Joystick and permits Keyboard's normal PRESS A KEY process. */
  memcpy(replacements[2],live_sites[2].original,live_sites[2].size);
  {
    const SpiderPS1JoystickReadOnlySite *p=&live_sites[3];
    uint32_t rel=0x0050D852u-(p->virtual_address+5u);
    replacements[3][0]=0xE9u; /* joystick-only mapping branch */
    memcpy(&replacements[3][1],&rel,sizeof(rel));
    if(p->size==6u)replacements[3][5]=0x90u;
  }
  {
    /* The last site replaces the entire six-byte capture-mode entry
     * with a jump to our checked mode-specific thunk. */
    const SpiderPS1JoystickReadOnlySite *p=&live_sites[5u];
    uint32_t rel=(uint32_t)(uintptr_t)capture_thunk-
      (p->virtual_address+5u);
    BYTE *replacement=replacements[5u];
    replacement[0]=0xE9u;
    memcpy(replacement+1,&rel,sizeof(rel));
    replacement[5]=0x90u;
  }
  /* The game adds TWO final CMenu rows, one Restore Default entry
   * and a corresponding empty value-column placeholder. Suppress both
   * when Joystick is active so indices/counts remain synchronized. */
  for(i=SPIDER_PS1_JOYSTICK_RESTORE_ROW_SLOT;
      i<=SPIDER_PS1_JOYSTICK_EMPTY_ROW_SLOT;i++) {
    const SpiderPS1JoystickReadOnlySite *p=&live_sites[i];
    uint32_t rel=(uint32_t)(uintptr_t)&spider_joystick_restore_row_addentry-
      (p->virtual_address+5u);
    replacements[i][0]=0xE8u;
    memcpy(&replacements[i][1],&rel,sizeof(rel));
  }
  for(i=0;i<SPIDER_PS1_JOYSTICK_READONLY_SITE_COUNT;i++){
    const SpiderPS1JoystickReadOnlySite *p=&live_sites[i];
    BYTE *location=(BYTE *)(uintptr_t)p->virtual_address;
    if(!ps1_patch_readonly_site(location,replacements[i],p->size,
                               backups[i]))break;
    installed++;
  }
  if(installed!=SPIDER_PS1_JOYSTICK_READONLY_SITE_COUNT){
    while(installed>0u){
      const SpiderPS1JoystickReadOnlySite *p=&live_sites[--installed];
      BYTE *location=(BYTE *)(uintptr_t)p->virtual_address;
      DWORD old,ignored;
      if(VirtualProtect(location,p->size,PAGE_EXECUTE_READWRITE,&old)){
        memcpy(location,backups[installed],p->size);
        FlushInstructionCache(GetCurrentProcess(),location,p->size);
        VirtualProtect(location,p->size,old,&ignored);
      }
    }
    report("GAMEPAD-PS1: JOYSTICK-READONLY REFUSED install failed; rollback attempted, original menu remains editable");
    return 0;
  }
  readonly_label_mode=mode;
  readonly_installed_mode=mode;
  snprintf(line,sizeof(line),
    SpiderSDL3ControllerSetup_Enabled()?
      "SDL3-SETUP: Joystick Restore Default replaced by preview row; native left AddEntry VA=0x%08lX; Keyboard untouched":
      "GAMEPAD-READONLY: Restore Default and matching placeholder rows disabled in Joystick only; native left AddEntry VA=0x%08lX; Keyboard restore preserved",
    (unsigned long)live_sites[SPIDER_PS1_JOYSTICK_RESTORE_ROW_SLOT].virtual_address);
  report(line);
  if(mode==2u)
    report("GAMEPAD-XBOX360: JOYSTICK-READONLY ACTIVE native joystick rebind/restore and press-a-button capture disabled; Keyboard editable; A/B labels, remaining buttons numeric; bindings untouched");
  else
    report("GAMEPAD-PS1: JOYSTICK-READONLY EXPERIMENT ACTIVE native capture entry blocked for Joystick only, Keyboard editable; native CMenu intact; seven PS1 button names displayed, game rebind/restore calls blocked; RAM-only, requires in-game validation");
  return 1;
}
int SpiderPS1_InstallReadOnlyJoystick(void (*logger)(const char *)) {
  return spider_install_readonly_joystick(1u,logger);
}
int SpiderXbox360_InstallReadOnlyJoystick(void (*logger)(const char *)) {
  return spider_install_readonly_joystick(2u,logger);
}

/* Generic entry when no known Sony/Xbox device is selected. The guarded
 * runtime patch still blocks game-owned native remapping, but lets any
 * keyboard user open the opt-in SDL3 gamepad preview. */
int SpiderSDL3_InstallGenericReadOnlyJoystick(void (*logger)(const char *)) {
  if(!SpiderSDL3ControllerSetup_Enabled())return 0;
  return spider_install_readonly_joystick(3u,logger);
}
