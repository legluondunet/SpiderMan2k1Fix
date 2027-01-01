/* SDL3 generic controller -> original Spider-Man keyboard-action bridge.
 * Enabled by default for SDL3-mapped controllers; explicit INI opt-out.
 * No VID/PID-dependent button arrays.
 *
 * All physical gamepad buttons are read from one SDL3 selected sample, with
 * profile-defined gameplay actions and normalized stick/D-pad directions.
 * The retail game's independently driven DirectInput joystick is temporarily
 * removed from its one game-owned pointer slot to avoid DOUBLE input.
 * This is a borrowed pointer, not a COM Release/Unacquire or a vtable hook.
 * It is restored on focus loss, loss of selected identity or game shutdown.
 *
 * Both hardware and software are strictly game-thread and foreground-only.
 * SendInput keyboard events may not reach every Wine/Windows game keyboard
 * reader: GE-Proton Xbox 360, PS3 and DS4 have passed hardware tests;
 * native Windows hardware coverage remains deferred.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "sdl3_universal_gameplay.h"
#include "sdl3_universal_policy.h"
#include "sdl3_gamepad_probe.h"
#include "virtual_spidey_cfg.h"
#include "input_notacquired_retry.h"
#include "native_text_entry_api.h"
#include "text_selector.h"

#define SPIDER_UNIVERSAL_DI_SLOT ((PVOID volatile *)(uintptr_t)0x006B7A2Cu)
#define SPIDER_UNIVERSAL_KEY_TABLE 0x00568398u

static int requested=0,suspended=0,active=0;
/* Universal gameplay must not expose the game's legacy joystick merely
 * because the explicitly selected SDL3 controller disconnected. */
static int native_unclaimed_guard=0;
static unsigned native_guard_reports=0;
static DWORD game_thread=0;
static uint32_t selected_id=0;
static PVOID borrowed_native=NULL;
static unsigned held_scans[SPIDER_UNIVERSAL_KEY_COUNT];
static unsigned sent_mask=0;
static unsigned pulse_scan=0,trace=0;
static unsigned key_transition_reports=0,owner_reports=0,refusal_reports=0;
static unsigned menu_previous=0,menu_arm=0;
/* A synthetic menu Confirm key must survive one additional original-game
 * Flip. BeforeUI otherwise releases it before the game's next input poll. */
static unsigned menu_confirm_hold_flips=0,menu_confirm_pending=0;
static unsigned menu_confirm_deferred_this_flip=0;
static unsigned menu_confirm_unarmed_reported=0,menu_confirm_reports=0;
static unsigned previous_context=SPIDER_UNIVERSAL_CTX_3D;
/* Independent F9-correlated native Save Game / shell-state routing.
 * Never infer menu identity from renderer or menu-pointer presence alone. */
static unsigned native_shell_consecutive=0;
static int native_shell_routed=0;
static unsigned native_shell_trace_reports=0;
static unsigned pause_context_reports=0,pause_command_reports=0;
static unsigned pause_confirm_reports=0; /* independent of normal 100-line budget */
static SpiderSDL3PauseRequest pause_request;
static int pause_reader_ready=0;
static unsigned pause_request_reports=0;
static const char *pause_poll_result=NULL;
static SpiderSDL3UniversalState state;
static SpiderSDL3UniversalFocusRelease focus_release;
static SpiderSDL3FocusDirectionResync focus_dir;
static uint32_t focus_dir_controller_id=0;
static unsigned focus_latch_follow_scan=0;
static unsigned focus_latch_follow_frames=0;
static unsigned focus_release_reports=0;
/* Independent native Pause input trace budget: normal SDL3 game-action
 * logging reaches 100 entries before late levels. This does not change
 * any controller routing, key injection or ownership. */
static unsigned pause_menu_trace_reports=0;
/* Native Linux host focus is authoritative when the X11 observer has
 * already been verified. Wine can keep GetForegroundWindow()==game even
 * while Firefox owns real X11 focus. */
static int native_host_focus_blocked=0;
/* Read-only diagnostic for the original 3D GAME OVER / RETRY / QUIT UI.
 * Its black screen may retain the 3D renderer, so classifying it by the
 * renderer alone would incorrectly interpret South/A/Cross as Jump.
 * NO input routing changes until a native, distinctive state is proven.
 * This probe logs raw retail-engine scalars on South/Confirm rising edges
 * and a foreground F9 press; raw values are not assumed menu identity. */
static unsigned gameover_probe_confirm_prev=0;
static unsigned gameover_probe_f9_prev=0;
static unsigned gameover_probe_confirm_edges=0;
static unsigned gameover_probe_confirm_reports=0;
static unsigned gameover_probe_f9_reports=0;
/* One mandatory read-only South snapshot after each captured F9,
 * even if routine gameplay presses have exhausted periodic sampling. */
static unsigned gameover_probe_post_f9_confirm=0;
static uint32_t gameover_probe_owner=0;
/* Source-verified built-in GAME OVER confirmation for SDL3 pads.
 * No request-2-only Enter path; original owner and live call depth
 * are mandatory. */
static int gameover_trial_enabled=0;
static int gameover_native_owner_trial_enabled=0; /* guarded original CALL wrapper */
static volatile LONG gameover_native_owner_depth=0;
static int gameover_native_owner_hook_installed=0;
static unsigned gameover_native_owner_enter_reports=0;
static unsigned gameover_trial_reports=0;
static SpiderSDL3GameOverTrial gameover_trial;
static void (*report)(const char *)=NULL;
static void log_universal(const char *msg) {
  if(report && trace++<100u)report(msg);
}
static void log_native_pause_menu(const char *msg) {
  if(report && pause_menu_trace_reports++<48u)report(msg);
}
static void log_native_pause_confirm(const char *msg) {
  if(report && pause_confirm_reports++<24u)report(msg);
}
static void log_pause_request(const char *msg) {
  if(report && pause_request_reports<64u) {
    ++pause_request_reports;
    report(msg);
  }
}
static void log_menu_confirm(const char *msg) {
  /* Separate, bounded late-menu diagnostics: ordinary universal trace
   * may be exhausted by the time a player opens the Save Game screen. */
  if(report && menu_confirm_reports++<24u)report(msg);
}
static void log_native_shell_route(const char *msg) {
  if(report && native_shell_trace_reports++<16u)report(msg);
}
/* Exact supported PE32 only. Observes BSS/task bytes already cataloged
 * in quick_exit_f12.c; never dereference opaque engine/menu objects. */
static void log_focus_release(const char *msg) {
  /* Focus transitions are safety-critical; preserve diagnostics even
   * after the normal 100-line game-action trace budget is exhausted. */
  if(report && focus_release_reports++<24u)report(msg);
}
/* Authentic original GAME OVER owner (retail SHA-verified).
 * 0x455F91 is the SINGLE x86 CALL to 0x47D830. The function owns
 * native GAME OVER text and polls original game input, not a guessed
 * pending transition. The 5-byte source-verified CALL-site wrapper
 * executes the exact original 0x47D830 once and returns original EAX.
 * Install only when SDL3 universal gameplay and the GAME OVER fix are
 * enabled. Any signature/relocation error fails closed.
 * No changes to original game files on disk. */
static int __cdecl spider_gameover_owner_call_wrapper(void) {
  int result;
  InterlockedIncrement(&gameover_native_owner_depth);
  if(report && gameover_native_owner_enter_reports++<5u)
    report("SDL3-GAMEOVER-NATIVE: entered exact original 0x47D830 owner via 0x455F91 CALL (source-verified)");
  result=((int (__cdecl *)(void))(uintptr_t)0x0047D830u)();
  InterlockedDecrement(&gameover_native_owner_depth);
  if(report && gameover_native_owner_enter_reports++<5u)
    report("SDL3-GAMEOVER-NATIVE: exited exact original 0x47D830 owner (native result preserved)");
  return result;
}
static int spider_gameover_owner_install_hook(void) {
  static const BYTE original[5]={0xE8,0x9A,0x78,0x02,0x00};
  BYTE patch[5]={0xE8,0,0,0,0};
  BYTE *const site=(BYTE *)(uintptr_t)0x00455F91u;
  MEMORY_BASIC_INFORMATION mbi;
  DWORD protect,discard;
  int64_t displacement;
  int32_t rel;
  if(gameover_native_owner_hook_installed)return 1;
  if(sizeof(void*)!=4 || (uintptr_t)GetModuleHandleA(NULL)!=0x00400000u ||
     VirtualQuery(site,&mbi,sizeof(mbi))!=sizeof(mbi) ||
     mbi.State!=MEM_COMMIT || (mbi.Protect&(PAGE_NOACCESS|PAGE_GUARD)) ||
     memcmp(site,original,sizeof(original))!=0)
    return 0;
  displacement=(int64_t)(uintptr_t)&spider_gameover_owner_call_wrapper -
               ((int64_t)(uintptr_t)site+5);
  if(displacement>INT32_MAX || displacement<INT32_MIN)return 0;
  rel=(int32_t)displacement;
  memcpy(patch+1,&rel,sizeof(rel));
  if(!VirtualProtect(site,sizeof(patch),PAGE_EXECUTE_READWRITE,&protect))
    return 0;
  if(memcmp(site,original,sizeof(original))!=0) {
    VirtualProtect(site,sizeof(patch),protect,&discard);
    return 0;
  }
  memcpy(site,patch,sizeof(patch));
  FlushInstructionCache(GetCurrentProcess(),site,sizeof(patch));
  VirtualProtect(site,sizeof(patch),protect,&discard);
  gameover_native_owner_hook_installed=memcmp(site,patch,sizeof(patch))==0;
  return gameover_native_owner_hook_installed;
}
/* Exact retail PE32: keyboard GetDeviceData writes its own 256-byte
 * buffered key latch at 0x006B792C. This is DISTINCT from the original
 * joystick slot. Read-only diagnostic: never modify game-owned input. */
#define SPIDER_NATIVE_KEY_LATCH 0x006B792Cu
static int read_native_keyboard_latch(unsigned scan,unsigned *value) {
  static const BYTE reader_signature[6]={0x8A,0x98,0x2C,0x79,0x6B,0x00};
  static const BYTE keyup_signature[6]={0x88,0x9F,0x2C,0x79,0x6B,0x00};
  MEMORY_BASIC_INFORMATION mbi;
  uintptr_t p,b;
  DWORD prot;
  if(!value || scan>255u || sizeof(void*)!=4 ||
     (uintptr_t)GetModuleHandleA(NULL)!=0x00400000u ||
     memcmp((const void *)(uintptr_t)0x00501C56u,
            reader_signature,sizeof(reader_signature))!=0 ||
     memcmp((const void *)(uintptr_t)0x00501C8Fu,
            keyup_signature,sizeof(keyup_signature))!=0)
    return 0;
  p=(uintptr_t)SPIDER_NATIVE_KEY_LATCH+scan;
  if(VirtualQuery((const void *)p,&mbi,sizeof(mbi))!=sizeof(mbi) ||
     mbi.State!=MEM_COMMIT || (mbi.Protect&(PAGE_GUARD|PAGE_NOACCESS)))
    return 0;
  b=(uintptr_t)mbi.BaseAddress;
  prot=mbi.Protect&0xffu;
  if(p<b || p-b>=mbi.RegionSize || 
     (prot!=PAGE_READONLY && prot!=PAGE_READWRITE &&
      prot!=PAGE_WRITECOPY && prot!=PAGE_EXECUTE_READ &&
      prot!=PAGE_EXECUTE_READWRITE && prot!=PAGE_EXECUTE_WRITECOPY))
    return 0;
  *value=*(const volatile BYTE *)p;
  return 1;
}
static void trace_native_keyboard_latch(const char *stage,unsigned scan) {
  char msg[210];
  unsigned value;
  if(!stage || !scan || !report)return;
  if(read_native_keyboard_latch(scan,&value)) {
    snprintf(msg,sizeof(msg),
      "SDL3-UNIVERSAL: DI-LATCH stage=%s DIK=0x%02X raw=0x%02X held=%u (original game read-only; action-latch unverified)",
      stage,scan,value,(value&0x7Fu)!=0u);
  } else {
    snprintf(msg,sizeof(msg),
      "SDL3-UNIVERSAL: DI-LATCH stage=%s DIK=0x%02X unavailable (original game unchanged)",
      stage,scan);
  }
  log_focus_release(msg);
}
static int writable_slot(void) {
  MEMORY_BASIC_INFORMATION mbi;
  uintptr_t p=(uintptr_t)SPIDER_UNIVERSAL_DI_SLOT,b;
  DWORD protect;
  if(sizeof(void*)!=4 || (uintptr_t)GetModuleHandleA(NULL)!=0x00400000u ||
     VirtualQuery((const void *)p,&mbi,sizeof(mbi))!=sizeof(mbi) ||
     mbi.State!=MEM_COMMIT || (mbi.Protect&(PAGE_GUARD|PAGE_NOACCESS)))
    return 0;
  b=(uintptr_t)mbi.BaseAddress;
  protect=mbi.Protect&0xffu;
  return p>=b && p-b<mbi.RegionSize &&
    mbi.RegionSize-(size_t)(p-b)>=sizeof(PVOID) &&
    (protect==PAGE_READWRITE || protect==PAGE_WRITECOPY ||
     protect==PAGE_EXECUTE_READWRITE || protect==PAGE_EXECUTE_WRITECOPY);
}
static int read_scans(unsigned out[SPIDER_UNIVERSAL_KEY_COUNT]) {
  static const uint32_t masks[SPIDER_UNIVERSAL_KEY_COUNT]={
    1u,2u,4u,8u,16u,32u,64u,128u,256u,512u,1024u
  };
  MEMORY_BASIC_INFORMATION mbi;
  uintptr_t p=SPIDER_UNIVERSAL_KEY_TABLE,b;
  unsigned i,j;
  DWORD protect;
  if(!SpiderCfg_NativeConfigLoaded() ||
     sizeof(void*)!=4 || (uintptr_t)GetModuleHandleA(NULL)!=0x00400000u ||
     VirtualQuery((const void *)p,&mbi,sizeof(mbi))!=sizeof(mbi) ||
     mbi.State!=MEM_COMMIT || (mbi.Protect&(PAGE_GUARD|PAGE_NOACCESS)))
    return 0;
  b=(uintptr_t)mbi.BaseAddress;protect=mbi.Protect&0xffu;
  if(p<b || p-b>=mbi.RegionSize ||
     mbi.RegionSize-(size_t)(p-b)<SPIDER_UNIVERSAL_KEY_COUNT*8u ||
     (protect!=PAGE_READONLY && protect!=PAGE_READWRITE &&
      protect!=PAGE_WRITECOPY && protect!=PAGE_EXECUTE_READ &&
      protect!=PAGE_EXECUTE_READWRITE && protect!=PAGE_EXECUTE_WRITECOPY))
    return 0;
  for(i=0;i<SPIDER_UNIVERSAL_KEY_COUNT;i++) {
    uint32_t mask,scan;
    memcpy(&mask,(const void *)(p+8u*i),sizeof(mask));
    memcpy(&scan,(const void *)(p+8u*i+4u),sizeof(scan));
    /* Never forward a modifier, toggle or global F9 screenshot
     * shortcut. Only a well-formed keyboard action code is safe. */
    if(mask!=masks[i] || !spider_sdl3_universal_scan_safe(scan))
      return 0;
    for(j=0;j<i;j++)if(out[j]==scan)return 0;
    out[i]=(unsigned)scan;
  }
  return 1;
}
static int send_scan(unsigned dik,int keyup) {
  INPUT in;
  DWORD flags=KEYEVENTF_SCANCODE|(keyup?KEYEVENTF_KEYUP:0u);
  /* DirectInput DIK uses high-bit E0 for extended arrows and navigation.
   * Win32 SendInput takes raw 7-bit scan plus EXTENDEDKEY separately. */
  if(dik&0x80u)flags|=KEYEVENTF_EXTENDEDKEY;
  memset(&in,0,sizeof(in));
  in.type=INPUT_KEYBOARD;
  in.ki.wScan=(WORD)(dik&0x7fu);
  in.ki.dwFlags=flags;
  return SendInput(1,&in,sizeof(in))==1;
}
static int release_all(void) {
  unsigned i,remaining=0;
  for(i=0;i<SPIDER_UNIVERSAL_KEY_COUNT;i++) {
    if(!(sent_mask&(1u<<i)))continue;
    if(send_scan(held_scans[i],1)) {
      sent_mask&=~(1u<<i);held_scans[i]=0;
    } else remaining++;
  }
  /* Focus, owner loss and shutdown must release immediately regardless of
   * any bounded menu-confirm hold interval. Failed KEYUP is still retried. */
  menu_confirm_hold_flips=0;
  menu_confirm_deferred_this_flip=0;
  if(pulse_scan) {
    if(send_scan(pulse_scan,1)) {
      pulse_scan=0;
      menu_confirm_pending=0;
    } else remaining++;
  } else menu_confirm_pending=0;
  if(remaining)log_universal("SDL3-UNIVERSAL: WARNING synthetic key release failed; retry scheduled on next Flip");
  return remaining==0;
}
static int update_keys(unsigned wanted,const unsigned *scans) {
  unsigned i;
  char line[155];
  /* Release all no-longer-wanted keys before pressing others. */
  for(i=0;i<SPIDER_UNIVERSAL_KEY_COUNT;i++) {
    if(!(sent_mask&(1u<<i)))continue;
    if((wanted&(1u<<i)) && held_scans[i]==scans[i])continue;
    if(!send_scan(held_scans[i],1))return 0;
    if(key_transition_reports++<48u) {
      snprintf(line,sizeof(line),
        "SDL3-UNIVERSAL: SendInput KEYUP action=%u DIK=0x%02X (OS accepted, game reception unverified)",
        i,held_scans[i]);
      log_universal(line);
    }
    sent_mask&=~(1u<<i);held_scans[i]=0;
  }
  for(i=0;i<SPIDER_UNIVERSAL_KEY_COUNT;i++) {
    if(!(wanted&(1u<<i)) || (sent_mask&(1u<<i)))continue;
    if(!send_scan(scans[i],0))return 0;
    if(key_transition_reports++<48u) {
      snprintf(line,sizeof(line),
        "SDL3-UNIVERSAL: SendInput KEYDOWN action=%u DIK=0x%02X (OS accepted, game reception unverified)",
        i,scans[i]);
      log_universal(line);
    }
    held_scans[i]=scans[i];
    sent_mask|=1u<<i;
  }
  return 1;
}
static void restore_original(const char *reason) {
  PVOID old;
  if(pause_request.owner)log_pause_request("SDL3-PAUSE: cancelled on owner release");
  pause_request.owner=0;
  SpiderSDL3Probe_RumbleReset(); /* before native owner restoration */
  SpiderTextEntry_ResetPad();
  if(reason &&
     (!strcmp(reason,"focus or window lost") ||
      !strcmp(reason,"game HWND not foreground"))) {
    unsigned previous=focus_release.frames_remaining;
    /* Capture BEFORE release_all clears OS-acknowledged keys. Wine may
     * fail to transfer those background KEYUP events into the original
     * game's reacquired DirectInput keyboard state. */
    spider_sdl3_universal_focus_release_capture(
      &focus_release,held_scans,sent_mask,pulse_scan);
    if(previous_context==SPIDER_UNIVERSAL_CTX_3D) {
      if(!focus_dir.phase) {
        spider_sdl3_focus_dir_capture(
          &focus_dir,held_scans,sent_mask,
          SpiderDI8Retry_KeyboardRecoveryAttempts());
        if(focus_dir.phase) {
          char msg[180];
          focus_dir_controller_id=selected_id;
          snprintf(msg,sizeof(msg),
            "SDL3-UNIVERSAL: FOCUS-DIR captured owned 3D keys=%u selected-id=%lu for fresh buffered release",
            focus_dir.count,(unsigned long)selected_id);
          log_focus_release(msg);
          trace_native_keyboard_latch("focus-loss",focus_dir.scans[0]);
          focus_latch_follow_scan=0;focus_latch_follow_frames=0;
        }
      }
    }
    if(!previous && focus_release.frames_remaining) {
      char msg[170];
      snprintf(msg,sizeof(msg),
        "SDL3-UNIVERSAL: FOCUS-KEYUP deferred foreground replay armed scans=%u frames=%u",
        focus_release.count,focus_release.frames_remaining);
      log_focus_release(msg);
    }
  }
  if(focus_dir.phase==SPIDER_FOCUS_DIR_UP &&
     focus_dir.index<focus_dir.count) {
    /* The fresh buffered recovery DOWN is an injected keyboard key,
     * even though it is not part of ordinary gameplay sent_mask.
     * Every owner-loss/modal/device-disconnect path must release it. */
    if(send_scan(focus_dir.scans[focus_dir.index],1)) {
      if(reason &&
         (!strcmp(reason,"focus or window lost") ||
          !strcmp(reason,"game HWND not foreground"))) {
        focus_dir.phase=SPIDER_FOCUS_DIR_WAIT;
        focus_dir.wait_frames=0;
        focus_dir.baseline_attempts=
          SpiderDI8Retry_KeyboardRecoveryAttempts();
      } else {
        log_focus_release("SDL3-UNIVERSAL: FOCUS-DIR interrupted recovery press safely released and cancelled");
        spider_sdl3_focus_dir_complete(&focus_dir);
        focus_dir_controller_id=0;
      }
    } else
      log_focus_release("SDL3-UNIVERSAL: FOCUS-DIR interrupted KEYUP retry pending; new gameplay blocked");
  }
  if(reason && (suspended || active || sent_mask || pulse_scan)) {
    char line[200];
    snprintf(line,sizeof(line),"SDL3-UNIVERSAL: EXIT reason=%s",reason);
    log_universal(line);
  }
  /* Native pointer restoration has priority on focus loss even if a
   * synthetic KEYUP failed. Keep the pending scan bits for retry on the
   * next safe Flip, but never leave the original game joystick suspended
   * solely because an OS keyboard event could not be delivered. */
  if(!release_all())
    log_universal("SDL3-UNIVERSAL: pending KEYUP retry after owner restoration");
  if(suspended && borrowed_native) {
    old=InterlockedCompareExchangePointer(SPIDER_UNIVERSAL_DI_SLOT,
                                           borrowed_native,NULL);
    if(old!=NULL)
      log_universal("SDL3-UNIVERSAL: WARNING native DI owner changed while suspended; original pointer not blindly overwritten");
    else
      log_universal("SDL3-UNIVERSAL: original game-owned DirectInput pointer RESTORED on exit/focus change");
  }
  suspended=0;active=0;selected_id=0;borrowed_native=NULL;
  native_unclaimed_guard=0;
  /* Preserve sent_mask and pulse_scan if KEYUP failed. They are retried
   * in BeforeUI and before any new joystick gameplay injection. */
  menu_previous=0;menu_arm=0;
  native_shell_consecutive=0;
  native_shell_routed=0;
  menu_confirm_unarmed_reported=0;
  menu_confirm_deferred_this_flip=0;
  previous_context=SPIDER_UNIVERSAL_CTX_3D;
  spider_sdl3_gameover_trial_reset(&gameover_trial);
  spider_sdl3_universal_reset(&state);
}
void SpiderSDL3Universal_SetHostFocusBlocked(int blocked) {
  if(!requested || !game_thread ||
     game_thread!=GetCurrentThreadId())return;
  blocked=blocked!=0;
  if(blocked==native_host_focus_blocked)return;
  native_host_focus_blocked=blocked;
  if(blocked) {
    log_focus_release(
      "SDL3-UNIVERSAL: FOCUS-X11 host focus blocked; releasing injected 3D keys despite stale Win32 foreground");
    /* Exact existing focus-loss pathway: snapshot held directions,
     * release injected keys, restore original game-owned DI pointer,
     * then defer bounded keyboard-latch recovery until fresh foreground. */
    restore_original("focus or window lost");
  } else
    log_focus_release(
      "SDL3-UNIVERSAL: FOCUS-X11 GAME focus confirmed; neutral-only manual reentry");
}

static int suspend_original(void) {
  PVOID old;
  if(suspended)return *SPIDER_UNIVERSAL_DI_SLOT==NULL;
  if(!writable_slot())return 0;
  old=InterlockedCompareExchangePointer(SPIDER_UNIVERSAL_DI_SLOT,NULL,NULL);
  if(old && InterlockedCompareExchangePointer(
      SPIDER_UNIVERSAL_DI_SLOT,NULL,old)!=old)return 0;
  borrowed_native=old;
  suspended=1;
  log_universal(old?
    "SDL3-UNIVERSAL: game-owned native DI pointer SUSPENDED (experimental; lifetime unproven)":
    "SDL3-UNIVERSAL: original game-owned DI slot already NULL; no pointer overwritten");
  return 1;
}
void SpiderSDL3Universal_Init(const char *ini,void (*logger)(const char *)) {
  (void)ini; /* Production GAME OVER owner is permanently verified, not optional. */
  requested=0;report=logger;trace=0;game_thread=0;
  pause_reader_ready=0;pause_request.owner=0;
  pause_request_reports=0;pause_poll_result=NULL;
  key_transition_reports=0;owner_reports=0;refusal_reports=0;
  focus_release_reports=0;
  native_host_focus_blocked=0;
  memset(&focus_release,0,sizeof(focus_release));
  spider_sdl3_focus_dir_complete(&focus_dir);
  focus_dir_controller_id=0;
  focus_latch_follow_scan=0;focus_latch_follow_frames=0;
  active=selected_id=0;suspended=0;borrowed_native=NULL;
  native_unclaimed_guard=0;native_guard_reports=0;
  memset(held_scans,0,sizeof(held_scans));
  sent_mask=0;pulse_scan=0;menu_previous=menu_arm=0;
  menu_confirm_hold_flips=menu_confirm_pending=0;
  menu_confirm_deferred_this_flip=0;
  menu_confirm_unarmed_reported=menu_confirm_reports=0;
  native_shell_consecutive=native_shell_trace_reports=0;
  native_shell_routed=0;
  previous_context=SPIDER_UNIVERSAL_CTX_3D;
  pause_context_reports=0;pause_command_reports=0;
  pause_confirm_reports=0;
  gameover_probe_confirm_prev=gameover_probe_f9_prev=0;
  gameover_probe_confirm_edges=gameover_probe_confirm_reports=0;
  gameover_probe_f9_reports=0;gameover_probe_owner=0;
  gameover_probe_post_f9_confirm=0;
  gameover_trial_reports=0;
  gameover_native_owner_enter_reports=0;
  spider_sdl3_gameover_trial_reset(&gameover_trial);
  /* Mandatory SDL3 controller path, including exact-owner GAME OVER
   * confirmation; hook installation itself remains signature-gated. */
  gameover_trial_enabled=1;
  /* Exact native game-owned CALL is mandatory; no request-2-only
   * keyboard fallback. Do not expose a user-switchable path. */
  gameover_native_owner_trial_enabled=1;
  spider_sdl3_universal_reset(&state);
  requested=1; /* SDL3-only gameplay, no legacy-INI opt-out. */
  if(requested)log_universal(
    "SDL3-UNIVERSAL: default-on gameplay enabled for ANY mapped SDL3 gamepad; "
    "11 game keyboard actions + native Pause; original DirectInput "
    "suspended only while selected, strict neutral-first and focus release");
  if(requested && gameover_trial_enabled && report)
    report("SDL3-GAMEOVER: default-on SDL3 South/A/Cross confirmation; authenticated original native owner is mandatory; request-2-only fallback forbidden");
  if(requested && gameover_native_owner_trial_enabled) {
    int installed=spider_gameover_owner_install_hook();
    if(report)report(installed?
      "SDL3-GAMEOVER-NATIVE: SOURCE-VERIFIED exact 0x455F91 CALL wrapper installed; owner 0x47D830 (guarded)":
      "SDL3-GAMEOVER-NATIVE: hook REFUSED; native owner unverified, source-based trial fails closed");
  }
}
int SpiderSDL3Universal_Enabled(void) {return requested;}
int SpiderSDL3Universal_SuppressesNative(void) {return requested && suspended;}
uint32_t SpiderSDL3Universal_RumbleOwner(void) {
  return requested && active && suspended && !native_host_focus_blocked &&
    !native_unclaimed_guard && game_thread==GetCurrentThreadId()?selected_id:0;
}
int SpiderSDL3Universal_HintLabels(unsigned labels[4],uint16_t *vendor) {
  uint32_t instance=0;
  if(!labels || !vendor || !requested || !active || !suspended ||
     native_host_focus_blocked || !game_thread || game_thread!=GetCurrentThreadId() ||
     !selected_id)return 0;
  return SpiderSDL3Probe_SelectedGuideLabels(labels,vendor,&instance) &&
         instance==selected_id;
}
void SpiderSDL3Universal_BeforeModal(HWND game_hwnd) {
  if(!requested || !game_thread ||
     game_thread!=GetCurrentThreadId())return;
  /* This is called BEFORE creating/activating the owned setup dialog.
   * Its modal GetMessage loop can block the next original-game Flip
   * indefinitely, so we MUST restore the engine's DI owner first. */
  restore_original("opening controller configuration modal");
  log_universal(game_hwnd?
    "SDL3-UNIVERSAL: setup modal entered; synthetic keys released and native owner restored":
    "SDL3-UNIVERSAL: setup modal entered without owner HWND; restoration attempted");
}
/* The focus-pause detector may use native X11 even when Wine's Win32
 * foreground HWND is still the game. By the time the detector enters its
 * blocking PAUSED loop, no further ordinary SDL3 Flip cleanup can run.
 * Capture owned held scans and restore native DI right at that boundary.
 * Do not use Win32 foreground as a gate: native X11 has already verified
 * the loss, and restore_original is idempotent on repeated focus events. */
void SpiderSDL3Universal_OnConfirmedFocusPause(void) {
  char msg[220];
  unsigned i,dir_mask=0;
  /* Always report the actual boundary state, even if a previous X11
   * OTHER sample already released the keys. These bounded diagnostics
   * distinguish "no SDL3 owner" from "late release" without mutating
   * the original game's keyboard latch or accepting a stale HWND. */
  if(!requested)return;
  if(!game_thread || game_thread!=GetCurrentThreadId()) {
    if(report && focus_release_reports++<24u)
      report("SDL3-UNIVERSAL: HOST-FOCUS-LOSS skipped: not on initialized game thread");
    return;
  }
  for(i=0;i<4u;i++)
    if(sent_mask&(1u<<i))dir_mask|=(1u<<i);
  snprintf(msg,sizeof(msg),
    "SDL3-UNIVERSAL: HOST-FOCUS-LOSS confirmed boundary active=%d suspended=%d selected=%lu sent=0x%03X dir=0x%X recovery-phase=%u pending-frames=%u X11-blocked=%d",
    active,suspended,(unsigned long)selected_id,sent_mask,dir_mask,
    (unsigned)focus_dir.phase,focus_release.frames_remaining,
    native_host_focus_blocked);
  log_focus_release(msg);
  if(dir_mask)
    for(i=0;i<4u;i++)
      if((dir_mask&(1u<<i)) && held_scans[i])
        trace_native_keyboard_latch("pre-focus-release",held_scans[i]);
  /* Confirmed X11 loss is authoritative. Block re-injection even if
   * GetForegroundWindow still incorrectly points at the game. */
  native_host_focus_blocked=1;
  restore_original("focus or window lost");
}
void SpiderSDL3Universal_BeforeUI(HWND hwnd) {
  if(!requested)return;
  if(!game_thread)game_thread=GetCurrentThreadId();
  if(game_thread!=GetCurrentThreadId())return;
  if(pause_poll_result) {
    log_pause_request(pause_poll_result);
    pause_poll_result=NULL;
  }
  /* Never inherit a prior Flip's menu deferral into an unrelated pulse. */
  menu_confirm_deferred_this_flip=0;
  /* MUST run before focus pause blocks the original game render thread.
   * Critical: no externally held synthetic keys may survive Alt+Tab. */
  if(native_host_focus_blocked || !hwnd || !IsWindowVisible(hwnd) ||
     GetForegroundWindow()!=hwnd) {
    if(active || suspended || sent_mask || pulse_scan)
      restore_original("focus or window lost");
  } else if(pulse_scan && menu_confirm_pending &&
            spider_sdl3_menu_confirm_defer_keyup(&menu_confirm_hold_flips)) {
    /* OnFlip executes after BeforeUI, in the same original game Flip.
     * Its generic pending-pulse retry must also respect this deferral. */
    menu_confirm_deferred_this_flip=1;
    log_menu_confirm("SDL3-MENU-CONFIRM: holding injected Enter for one additional original Flip (DI reception unverified)");
  } else if(pulse_scan && !send_scan(pulse_scan,1)) {
    if(previous_context==SPIDER_UNIVERSAL_CTX_NATIVE_PAUSE &&
       pulse_scan==0x1cu)
      log_native_pause_confirm("SDL3-PAUSE-CONFIRM: Enter KEYUP refused by OS; retry scheduled");
    if(menu_confirm_pending)
      log_menu_confirm("SDL3-MENU-CONFIRM: injected Enter KEYUP refused by OS; retry scheduled");
    log_universal("SDL3-UNIVERSAL: warning Pause/Return KEYUP failed, retry before next action");
  } else {
    if(previous_context==SPIDER_UNIVERSAL_CTX_NATIVE_PAUSE &&
       pulse_scan==0x1cu)
      log_native_pause_confirm("SDL3-PAUSE-CONFIRM: Enter KEYUP accepted by OS (game reception unverified)");
    if(menu_confirm_pending && pulse_scan)
      log_menu_confirm("SDL3-MENU-CONFIRM: injected Enter KEYUP accepted by OS (game reception unverified)");
    pulse_scan=0;
    menu_confirm_hold_flips=menu_confirm_pending=0;
  }
}
int SpiderSDL3Universal_ReleaseSyntheticReturnBefore3D(HWND hwnd) {
  if(!requested || !game_thread ||
     game_thread!=GetCurrentThreadId() ||
     native_host_focus_blocked || pulse_scan!=0x1cu ||
     !hwnd || !IsWindowVisible(hwnd) ||
     GetForegroundWindow()!=hwnd)return 0;
  if(!send_scan(pulse_scan,1)) {
    log_universal("SDL3-UNIVERSAL: BINK-4 Return KEYUP refused; original physical key wait retained");
    return 0;
  }
  pulse_scan=0;
  menu_confirm_hold_flips=menu_confirm_pending=0;
  log_universal("SDL3-UNIVERSAL: BINK-4 pending synthetic Return balanced before original game input");
  return 1;
}
static int binding_held(SpiderSDL3Binding b,
                        const SpiderSDL3ControllerSample *sample) {
  if(b.kind==SPIDER_SDL3_BIND_BUTTON &&
     b.index<SPIDER_SDL3_BUTTON_COUNT)
    return (sample->buttons&(1u<<b.index))!=0u;
  if(b.kind==SPIDER_SDL3_BIND_TRIGGER &&
     b.index<SPIDER_SDL3_AXIS_COUNT)
    return sample->axis[b.index]>=11000;
  return 0;
}
static int gameover_probe_read_u32(uintptr_t address,uint32_t *out) {
  MEMORY_BASIC_INFORMATION mbi;
  uintptr_t base;
  if(!out || sizeof(void*)!=4 ||
     (uintptr_t)GetModuleHandleA(NULL)!=0x00400000u ||
     VirtualQuery((const void *)address,&mbi,sizeof(mbi))!=sizeof(mbi) ||
     mbi.State!=MEM_COMMIT || (mbi.Protect&(PAGE_GUARD|PAGE_NOACCESS)))
    return 0;
  base=(uintptr_t)mbi.BaseAddress;
  if(address<base || address-base>=mbi.RegionSize ||
     mbi.RegionSize-(size_t)(address-base)<sizeof(uint32_t))
    return 0;
  memcpy(out,(const void *)address,sizeof(*out));
  return 1;
}
/* Read-only candidate correlation, also callable by the independent
 * passive owner observer. [0x60CFA4] is a pending transition request,
 * NOT an authoritative GAME OVER owner. The only caller that can inject
 * Return remains guarded by gameover_trial_enabled below. */
static int gameover_trial_candidate(unsigned context,int menu,int gameplay,
    int bink,int native_pause) {
  uint32_t request=0,task=0,input_active=0,pause_ctx=0,menu_ctx=0;
  uint32_t dispatcher=0,transition=0;
  if(context!=SPIDER_UNIVERSAL_CTX_3D ||
     menu || !gameplay || bink || native_pause)return 0;
  if(!gameover_probe_read_u32(0x0060CFA4u,&request) ||
     !gameover_probe_read_u32(0x0054A510u,&task) ||
     !gameover_probe_read_u32(0x006B78F0u,&input_active) ||
     !gameover_probe_read_u32(0x00682950u,&pause_ctx) ||
     !gameover_probe_read_u32(0x00682948u,&menu_ctx) ||
     !gameover_probe_read_u32(0x0068293Cu,&dispatcher) ||
     !gameover_probe_read_u32(0x0054D38Cu,&transition))
    return 0;
  return request==2u && task==0x14u && input_active==1u &&
         !pause_ctx && !menu_ctx && !dispatcher && !transition;
}
static int gameover_trial_confirm_only(
    const SpiderSDL3ControllerProfile *profile,
    const SpiderSDL3ControllerSample *sample) {
  unsigned i,buttons;
  if(!profile || !sample ||
     !binding_held(profile->context[SPIDER_SDL3_CONTEXT_CONFIRM],sample))
    return 0;
  buttons=sample->buttons;
  /* Only one digital button and no stick/trigger/D-pad accompaniment.
   * An ambiguous chord never invokes Return; keyboard stays available. */
  if(!buttons || (buttons&(buttons-1u)))return 0;
  for(i=0;i<SPIDER_SDL3_AXIS_COUNT;i++)
    if(sample->axis[i] <= -9000 || sample->axis[i] >= 9000)return 0;
  return 1;
}
static void gameover_probe_snapshot(uint32_t owner,unsigned context,
    int menu,int gameplay,int bink,int native_pause,
    const SpiderSDL3ControllerProfile *profile,
    const SpiderSDL3ControllerSample *sample) {
  uint32_t engine_mode=0,task=0,input_active=0;
  uint32_t pause_context=0,menu_context=0,dispatcher=0,transition=0;
  unsigned confirm=0,f9=0,confirm_edge,f9_edge,confirm_after_f9=0;
  int good;
  char line[450];
  if(!report || !profile || !sample)return;
  /* Passive edge tracking is owner-specific; no inherited held South
   * on controller handoff or a false first frame. */
  if(gameover_probe_owner!=owner) {
    gameover_probe_owner=owner;
    gameover_probe_confirm_prev=0;
    gameover_probe_f9_prev=0;
    gameover_probe_post_f9_confirm=0;
  }
  confirm=(unsigned)binding_held(
      profile->context[SPIDER_SDL3_CONTEXT_CONFIRM],sample);
  f9=(GetAsyncKeyState(VK_F9)&0x8000)!=0;
  confirm_edge=confirm && !gameover_probe_confirm_prev;
  f9_edge=f9 && !gameover_probe_f9_prev;
  gameover_probe_confirm_prev=confirm;
  gameover_probe_f9_prev=f9;
  if(confirm_edge)++gameover_probe_confirm_edges;
  /* Each recorded F9 arms exactly one following South/Confirm snapshot.
   * This is bounded by the independent 8-F9 budget, and ensures the
   * actual GAME OVER Confirm is not lost to earlier combat presses. */
  if(f9_edge && gameover_probe_f9_reports<8u)
    gameover_probe_post_f9_confirm=1u;
  if(!f9_edge && confirm_edge && gameover_probe_post_f9_confirm) {
    confirm_after_f9=1u;
    gameover_probe_post_f9_confirm=0;
  }
  /* Otherwise bound ordinary combat noise: first 3, then every 16th
   * confirm edge, with a separate 12-event allowance. */
  if(!((f9_edge && gameover_probe_f9_reports<8u) ||
       (confirm_edge && (confirm_after_f9 ||
        (gameover_probe_confirm_reports<12u &&
         (gameover_probe_confirm_edges<=3u ||
          gameover_probe_confirm_edges%16u==0u))))))return;
  good=
    gameover_probe_read_u32(0x0060CFA4u,&engine_mode) &&
    gameover_probe_read_u32(0x0054A510u,&task) &&
    gameover_probe_read_u32(0x006B78F0u,&input_active) &&
    gameover_probe_read_u32(0x00682950u,&pause_context) &&
    gameover_probe_read_u32(0x00682948u,&menu_context) &&
    gameover_probe_read_u32(0x0068293Cu,&dispatcher) &&
    gameover_probe_read_u32(0x0054D38Cu,&transition);
  if(f9_edge && gameover_probe_f9_reports<8u)
    ++gameover_probe_f9_reports;
  else if(confirm_edge && gameover_probe_confirm_reports<12u)
    ++gameover_probe_confirm_reports;
  snprintf(line,sizeof(line),
    "SDL3-GAMEOVER-PROBE: %s selected=%lu ctx=%u renderer(menu=%d 3d=%d bink=%d native-pause=%d) south-edges=%u after-f9=%u engine-mode=%08lX task=%08lX input-active=%08lX pause-ctx=%u menu-ctx=%u dispatcher=%08lX transition=%08lX raw=%s [READ-ONLY; NOT A GAME-OVER DETECTOR]",
    f9_edge?"F9":"CONFIRM",(unsigned long)owner,context,
    menu,gameplay,bink,native_pause,gameover_probe_confirm_edges,
    confirm_after_f9,(unsigned long)engine_mode,(unsigned long)task,
    (unsigned long)input_active,(unsigned)(pause_context!=0u),
    (unsigned)(menu_context!=0u),(unsigned long)dispatcher,
    (unsigned long)transition,good?"OK":"UNAVAILABLE");
  report(line);
}
/* Never inject directly from this detector. Only reclassify an already
 * verified, foreground, Start-selected SDL3 owner's normal keyboard bridge.
 * The source addresses below were pre-existing read-only probes and the
 * retail screenshot independently pins this exact seven-value tuple. */
static int native_shell_menu_context(int menu,int gameplay,
    int bink,int native_pause) {
  uint32_t request=0,task=0,input_active=0,pause_ctx=0,menu_ctx=0;
  uint32_t dispatcher=0,transition=0;
  int matching=0,routed;
  char line[240];
  if(!menu && gameplay && !bink && !native_pause &&
     gameover_probe_read_u32(0x0060CFA4u,&request) &&
     gameover_probe_read_u32(0x0054A510u,&task) &&
     gameover_probe_read_u32(0x006B78F0u,&input_active) &&
     gameover_probe_read_u32(0x00682950u,&pause_ctx) &&
     gameover_probe_read_u32(0x00682948u,&menu_ctx) &&
     gameover_probe_read_u32(0x0068293Cu,&dispatcher) &&
     gameover_probe_read_u32(0x0054D38Cu,&transition)) {
    matching=spider_sdl3_native_shell_menu_candidate(
      menu,gameplay,bink,native_pause,request,task,input_active,
      pause_ctx,menu_ctx,dispatcher,transition);
  }
  routed=spider_sdl3_native_shell_menu_stable(
    &native_shell_consecutive,matching);
  if(routed!=native_shell_routed) {
    native_shell_routed=routed;
    snprintf(line,sizeof(line),
      "SDL3-NATIVE-SHELL: %s 3D-renderer shell-like menu route; raw request=%lu task=%lu input=%lu menu_ctx=%u pause_ctx=%u dispatcher=%lu transition=%lu (observed F9 tuple, not unique menu proof)",
      routed?"ACTIVE":"INACTIVE",(unsigned long)request,(unsigned long)task,
      (unsigned long)input_active,(unsigned)(menu_ctx!=0u),
      (unsigned)(pause_ctx!=0u),(unsigned long)dispatcher,
      (unsigned long)transition);
    log_native_shell_route(line);
  }
  return routed;
}
static void pulse(unsigned scan,const char *context) {
  if(pulse_scan || !send_scan(scan,0))return;
  pulse_scan=scan;
  (void)context;
}
void SpiderSDL3Universal_SetPauseReader(int available) {
  pause_reader_ready=available!=0;
  pause_request.owner=0;
}
/* Called only on a new or pending request. Reject native transitions and
 * the other 0x440EF0 branch (0x5FAECC != 0) even before menu art appears. */
static int pause_gameplay_active(void) {
  uint32_t v;
  return active && suspended && !native_unclaimed_guard && !native_host_focus_blocked &&
    previous_context==SPIDER_UNIVERSAL_CTX_3D && !SpiderTextEntry_Active() &&
    !InterlockedCompareExchange(&gameover_native_owner_depth,0,0) &&
    gameover_probe_read_u32(0x006B78F0u,&v) && v==1u &&
    gameover_probe_read_u32(0x0060CFA4u,&v) && !v &&
    gameover_probe_read_u32(0x0054D38Cu,&v) && !v &&
    gameover_probe_read_u32(0x006151F8u,&v) && !v &&
    gameover_probe_read_u32(0x0068293Cu,&v) && !v &&
    gameover_probe_read_u32(0x00682950u,&v) && !v &&
    gameover_probe_read_u32(0x005FAECCu,&v) && !v;
}
int SpiderSDL3Universal_TakePauseRequest(int opening,int original) {
  int delivered;
  if(!pause_reader_ready || !pause_request.owner ||
     game_thread!=GetCurrentThreadId())return 0;
  delivered=spider_sdl3_pause_take(&pause_request,selected_id,GetTickCount(),
    opening && pause_gameplay_active(),original);
  /* Defer log I/O out of the game's native input reader. */
  pause_poll_result=delivered?"SDL3-PAUSE: delivered once at native open poll":
    (opening && original?"SDL3-PAUSE: native input already accepted":
                         "SDL3-PAUSE: cancelled at poll (context or timeout)");
  return delivered;
}
void SpiderSDL3Universal_OnFlip(HWND hwnd,int menu,int gameplay,
                                 int bink,int native_pause) {
  uint32_t id=0,desired=0;
  uint16_t vid=0,pid=0;
  unsigned scans[SPIDER_UNIVERSAL_KEY_COUNT]={0},pause_edge=0;
  SpiderSDL3ControllerSample sample;
  SpiderSDL3ControllerProfile *profile;
  unsigned menu_buttons=0,context;
  int result,native_shell_menu=0,fresh_activity_claim=0;
  if(!requested || game_thread!=GetCurrentThreadId())return;
  /* X11 can report OTHER/UNKNOWN even when Wine's HWND stays foreground.
   * Never synthesize a direction or reclaim native DI during this state. */
  if(native_host_focus_blocked) {
    if(active || suspended || sent_mask || pulse_scan)
      restore_original("focus or window lost");
    return;
  }
  if(!hwnd || !IsWindowVisible(hwnd) || GetForegroundWindow()!=hwnd) {
    restore_original("game HWND not foreground");
    return;
  }
  if(focus_latch_follow_frames && focus_latch_follow_scan) {
    char stage[52];
    snprintf(stage,sizeof(stage),"post-fresh-up-flip-%u",
      5u-focus_latch_follow_frames);
    trace_native_keyboard_latch(stage,focus_latch_follow_scan);
    if(!--focus_latch_follow_frames)focus_latch_follow_scan=0;
  }
  if(!SpiderSDL3Probe_SelectedMappedSample(&id,&vid,&pid,&sample)) {
    native_shell_consecutive=0;
    native_shell_routed=0;
    if(refusal_reports++<6u)
      log_universal("SDL3-UNIVERSAL: waiting for neutral or deliberate activity on a connected SDL3 pad");
    /* A passive SDL3 singleton selection is NOT an explicit Start owner.
     * Previously restore_original() exposed the old DirectInput joystick
     * here, allowing the remaining PS3 to control Spider-Man with its
     * unconfigured native layout after DS4 unplug.
     *
     * First release all keyboard events and the prior selected owner.
     * Then borrow the same verified game-owned pointer slot in an
     * intentionally unclaimed state, before the original Flip returns
     * to the game. Keyboard input remains independent. This isolation
     * applies only when ExperimentalSDL3UniversalGameplay=1. */
    if(active || (!native_unclaimed_guard &&
       (sent_mask || pulse_scan || suspended ||
        focus_dir.phase==SPIDER_FOCUS_DIR_UP)))
      restore_original("no selected mapped controller");
    /* A failed OS KEYUP must not reopen the legacy joystick while the
     * remaining PS3 is unclaimed. Keep its native owner isolated and
     * retry pending releases directly, without a restore/suspend loop. */
    if(native_unclaimed_guard && (sent_mask || pulse_scan))
      release_all();
    if(native_unclaimed_guard &&
       focus_dir.phase==SPIDER_FOCUS_DIR_UP &&
       focus_dir.index<focus_dir.count &&
       send_scan(focus_dir.scans[focus_dir.index],1)) {
      spider_sdl3_focus_dir_complete(&focus_dir);
      focus_dir_controller_id=0;
    }
    if(native_unclaimed_guard && suspended &&
       (!writable_slot() || *SPIDER_UNIVERSAL_DI_SLOT!=NULL)) {
      if(report && native_guard_reports++<16u)
        report("SDL3-UNIVERSAL: UNCLAIMED guard displaced; refusing stale native owner");
      restore_original("unclaimed native DI slot changed");
    }
    if(!suspended && writable_slot() && suspend_original()) {
      native_unclaimed_guard=1;
      if(report && native_guard_reports++<16u)
        report("SDL3-UNIVERSAL: UNCLAIMED native DirectInput joystick held inactive until valid SDL3 activity selection (keyboard unaffected)");
    }
    return;
  }
  fresh_activity_claim=SpiderSDL3Probe_FreshActivityClaim(id);
  if(pause_request.owner && !spider_sdl3_pause_valid(&pause_request,id,GetTickCount(),
        gameplay && !menu && !bink && !native_pause && pause_gameplay_active()))
    log_pause_request("SDL3-PAUSE: cancelled before poll (owner, context or timeout)");
  profile=SpiderSDL3Probe_SetupProfile(vid,pid);
  if(!profile || !spider_sdl3_profile_valid(profile)) {
    if(refusal_reports++<6u)
      log_universal("SDL3-UNIVERSAL: REFUSED no valid normalized profile for selected pad");
    restore_original("invalid gamepad profile");
    return;
  }
  if(!writable_slot()) {
    if(refusal_reports++<6u)
      log_universal("SDL3-UNIVERSAL: REFUSED unverified writable native joystick slot");
    restore_original("native DI slot not proven");
    return;
  }
  if(!read_scans(scans)) {
    if(refusal_reports++<6u)
      log_universal("SDL3-UNIVERSAL: REFUSED original keyboard table invalid or not yet loaded");
    restore_original("game keyboard table not proven");
    return;
  }
  if(active && selected_id!=id)restore_original("SDL3 activity owner changed");
  /* A failed KEYUP after focus loss/disconnect must never be treated as
   * a new playable frame. Retry ALL previously injected keys BEFORE the
   * native DI pointer can be borrowed again. Previous mask and pulse are
   * kept intact until Win32 accepts their releases. */
  if(!active && (sent_mask || pulse_scan)) {
    if(!release_all()) {
      if(refusal_reports++<12u)
        log_universal("SDL3-UNIVERSAL: REENTRY BLOCKED pending synthetic KEYUP from prior focus/device owner");
      return;
    }
    if(owner_reports++<12u)
      log_universal("SDL3-UNIVERSAL: prior synthetic keys released before safe neutral reentry");
  }
  if(active && pulse_scan) {
    /* BeforeUI owns KEYUP scheduling. The sole 2D Confirm deferral must
     * survive THIS OnFlip so the retail game gets another input poll.
     * If BeforeUI failed KEYUP, do not process any new action until its
     * safe retry succeeds (the legacy path below remains fail closed). */
    if(!menu_confirm_deferred_this_flip) {
      if(!send_scan(pulse_scan,1)) {
        restore_original("pulse KEYUP failed before next gameplay action");
        return;
      }
      pulse_scan=0;
      menu_confirm_hold_flips=menu_confirm_pending=0;
    }
  }
  /* No native pointer manipulation or key injection until the physical
   * gamepad has returned to neutral after Start/selection/menu changes.
   * The policy also enforces neutral before producing 3D action bits. */
  /* A native joystick held in the unclaimed guard is suspended already,
   * but this must NOT bypass the fresh neutral gate after physical Start. */
  if(native_unclaimed_guard && !spider_sdl3_universal_owner_neutral(&sample) &&
     !fresh_activity_claim) {
    if(owner_reports++<10u)
      log_universal("SDL3-UNIVERSAL: selected pad awaits neutral before unclaimed DI guard transfer");
    return;
  }
  if(!suspended && !spider_sdl3_universal_owner_neutral(&sample) &&
     !fresh_activity_claim) {
    if(owner_reports++<10u)
      log_universal("SDL3-UNIVERSAL: selected pad awaits complete neutral before any DI suspension/injection");
    return;
  }
  if(!suspend_original()) {
    restore_original("unsafe native DI pointer");
    return;
  }
  if(native_unclaimed_guard) {
    native_unclaimed_guard=0;
    if(report && native_guard_reports++<16u)
      report("SDL3-UNIVERSAL: UNCLAIMED native DI guard transferred to activity-selected SDL3 controller");
  }
  /* Do not share the neutral-wait suppression budget with the first
   * successful ACTIVE report: a held Start can consume all ten entries. */
  if(!active) {
    char line[165];
    snprintf(line,sizeof(line),
      "SDL3-UNIVERSAL: ACTIVE selected-id=%lu model=%04X:%04X (opt-in test; no proof of keyboard reception)",
      (unsigned long)id,(unsigned)vid,(unsigned)pid);
    log_universal(line);
  }
  active=1;selected_id=id;
  if(focus_dir.phase && id!=focus_dir_controller_id) {
    /* A different activity-selected pad must never inherit a
     * synthesized movement press intended for the old owner. */
    if(focus_dir.phase==SPIDER_FOCUS_DIR_UP &&
       !send_scan(focus_dir.scans[focus_dir.index],1)) {
      log_focus_release("SDL3-UNIVERSAL: FOCUS-DIR old-owner KEYUP retry");
      return;
    }
    log_focus_release("SDL3-UNIVERSAL: FOCUS-DIR owner changed; fresh key pulse cancelled");
    spider_sdl3_focus_dir_complete(&focus_dir);
    focus_dir_controller_id=0;
  }
  /* Keep original native DI joystick suspended during foreground
   * KEYUP replay: otherwise the original game can sample a competing
   * PS3/DS4 joystick while awaiting its keyboard reacquisition. */
  if(focus_release.frames_remaining) {
    unsigned i,was=focus_release.frames_remaining;
    unsigned prior_count=focus_release.count;
    int delivered=1;
    /* Only AFTER the focus-pause loop returned. First, the verified
     * selected SDL3 pad has returned to neutral and the original
     * game-owned JOYSTICK pointer has been suspended again. The separate
     * DI keyboard may still be unacquired on the first resumed Flip in
     * Wine: repeat KEYUPs across subsequent Flip boundaries so it can
     * observe them after reacquisition. No new actions are injected. */
    for(i=0;i<focus_release.count;i++)
      if(!send_scan(focus_release.scans[i],1))delivered=0;
    spider_sdl3_universal_focus_release_complete_frame(
      &focus_release,delivered);
    if(!focus_release.frames_remaining && focus_dir.phase)
      trace_native_keyboard_latch("post-12-keyup",focus_dir.scans[0]);
    if(was==SPIDER_UNIVERSAL_FOCUS_RELEASE_FRAMES ||
       !focus_release.frames_remaining ||
       (!delivered && was==1u)) {
      char msg[180];
      snprintf(msg,sizeof(msg),
        "SDL3-UNIVERSAL: FOCUS-KEYUP foreground cleanup %s scans=%u passes-left=%u (DI reception unverified)",
        delivered?"accepted":"retry",prior_count,
        focus_release.frames_remaining);
      log_focus_release(msg);
    }
    return;
  }
  /* The authenticated CHEATS or SAVE NAME editor owns controller actions exclusively.
   * Never leak generic Enter/Escape or direction keys into its input loop.
   * Keep the existing selected controller and native DI isolation. */
  if(SpiderTextEntry_Active()) {
    unsigned held=0,i;
    const uint32_t allowed=(1u<<0)|(1u<<1)|(1u<<2)|(15u<<SPIDER_UNIVERSAL_DPAD_UP);
    if(focus_dir.phase) {
      if(focus_dir.phase==SPIDER_FOCUS_DIR_UP &&
         !send_scan(focus_dir.scans[focus_dir.index],1)) {
        restore_original("text editor pending direction KEYUP failed");return;
      }
      spider_sdl3_focus_dir_complete(&focus_dir);
      focus_dir_controller_id=0;
    }
    if(!release_all()) {
      restore_original("text editor synthetic KEYUP failed");return;
    }
    menu_arm=menu_previous=0;
    previous_context=SPIDER_UNIVERSAL_CTX_MENU;
    spider_sdl3_universal_reset(&state);
    spider_sdl3_gameover_trial_reset(&gameover_trial);
    /* The exact native editor CALL is authoritative: post-level SAVE NAME
     * is rendered by the 3D shell (menu==0), unlike the CHEATS menu.
     * Keep foreground/selected-owner checks above and movie/pause guards. */
    if(!bink && !native_pause) {
      for(i=0;i<4u;i++)if(sample.buttons&(1u<<(SPIDER_UNIVERSAL_DPAD_UP+i)))held|=1u<<i;
      if(sample.axis[SPIDER_SDL3_AXIS_LEFTY]<-12000)held|=SPIDER_TEXT_UP;
      if(sample.axis[SPIDER_SDL3_AXIS_LEFTY]>12000)held|=SPIDER_TEXT_DOWN;
      if(sample.axis[SPIDER_SDL3_AXIS_LEFTX]<-12000)held|=SPIDER_TEXT_LEFT;
      if(sample.axis[SPIDER_SDL3_AXIS_LEFTX]>12000)held|=SPIDER_TEXT_RIGHT;
      if(sample.buttons&1u)held|=SPIDER_TEXT_SELECT;
      if(sample.buttons&2u)held|=SPIDER_TEXT_CANCEL;
      if(sample.buttons&4u)held|=SPIDER_TEXT_DELETE;
      if((sample.buttons&~allowed) || sample.axis[SPIDER_SDL3_AXIS_LT]>=11000 ||
         sample.axis[SPIDER_SDL3_AXIS_RT]>=11000 ||
         (!held && !spider_sdl3_universal_neutral(&sample)))held|=128u;
      SpiderTextEntry_StagePad(hwnd,id,held);
    }
    return;
  }
  /* Check the native shell before any pending direction resync is emitted,
   * not just before the later menu/gameplay action switch. */
  native_shell_menu=native_shell_menu_context(menu,gameplay,bink,native_pause);
  if(focus_dir.phase &&
     (spider_sdl3_universal_route_context(menu,gameplay,bink,native_pause)
       !=SPIDER_UNIVERSAL_CTX_3D || native_shell_menu)) {
    if(focus_dir.phase==SPIDER_FOCUS_DIR_UP &&
       !send_scan(focus_dir.scans[focus_dir.index],1)) {
      log_focus_release("SDL3-UNIVERSAL: FOCUS-DIR context changed, pending KEYUP retry");
      return;
    }
    log_focus_release("SDL3-UNIVERSAL: FOCUS-DIR context changed; fresh movement pulse cancelled");
    spider_sdl3_focus_dir_complete(&focus_dir);
    focus_dir_controller_id=0;
  }
  if(focus_dir.phase) {
    unsigned attempt=SpiderDI8Retry_KeyboardRecoveryAttempts();
    if(focus_dir.phase==SPIDER_FOCUS_DIR_UP) {
      trace_native_keyboard_latch("after-fresh-down-before-up",
        focus_dir.scans[focus_dir.index]);
      /* DOWN happened on the preceding original Flip. The game has
       * now had a frame to sample the buffered press, so the following
       * real UP event can clear its stale internal held-action latch. */
      if(!send_scan(focus_dir.scans[focus_dir.index],1)) {
        log_focus_release("SDL3-UNIVERSAL: FOCUS-DIR fresh KEYUP failed; retry before gameplay");
        return;
      }
      focus_latch_follow_scan=focus_dir.scans[focus_dir.index];
      focus_latch_follow_frames=4u; /* next original input frames */
      focus_dir.index++;
      if(focus_dir.index>=focus_dir.count) {
        log_focus_release("SDL3-UNIVERSAL: FOCUS-DIR fresh DOWN/UP completed after foreground keyboard recovery (game reception unverified)");
        spider_sdl3_focus_dir_complete(&focus_dir);
        focus_dir_controller_id=0;
      } else focus_dir.phase=SPIDER_FOCUS_DIR_DOWN;
      return;
    }
    if(!spider_sdl3_focus_dir_ready(&focus_dir,attempt))
      return;
    if(focus_dir.phase==SPIDER_FOCUS_DIR_DOWN) {
      trace_native_keyboard_latch("before-fresh-down",
        focus_dir.scans[focus_dir.index]);
      if(!send_scan(focus_dir.scans[focus_dir.index],0)) {
        log_focus_release("SDL3-UNIVERSAL: FOCUS-DIR fresh KEYDOWN failed; retry before gameplay");
        return;
      }
      if(focus_dir.index==0) {
        char msg[200];
        snprintf(msg,sizeof(msg),
          "SDL3-UNIVERSAL: FOCUS-DIR fresh keyboard DOWN after %u wait frames (retry attempts %u->%u; not an Acquire ACK)",
          focus_dir.wait_frames,focus_dir.baseline_attempts,attempt);
        log_focus_release(msg);
      }
      focus_dir.phase=SPIDER_FOCUS_DIR_UP;
      return;
    }
    return;
  }
  context=spider_sdl3_universal_route_context(
    menu,gameplay,bink,native_pause);
  if(native_shell_menu && context==SPIDER_UNIVERSAL_CTX_3D)
    context=SPIDER_UNIVERSAL_CTX_MENU;
  /* F9/physical South read-only evidence for a possible original
   * GAME OVER overlay still running under the 3D renderer.  Do NOT
   * inject Enter until a unique game-owned state is established. */
  gameover_probe_snapshot(id,context,menu,gameplay,bink,native_pause,
                          profile,&sample);
  if(context!=previous_context) {
    pause_request.owner=0;
    /* Do not carry a delayed menu Enter into a movie, gameplay, or a
     * different menu ownership context. A failed release aborts input. */
    if(menu_confirm_pending && pulse_scan) {
      if(!send_scan(pulse_scan,1)) {
        restore_original("menu Confirm KEYUP failed on context change");
        return;
      }
      pulse_scan=0;
      menu_confirm_hold_flips=menu_confirm_pending=0;
      log_menu_confirm("SDL3-MENU-CONFIRM: injected Enter released on context change (OS accepted)");
    }
    menu_confirm_unarmed_reported=0;
    /* Entering the native 3D Pause screen is NOT a gameplay frame.
     * Reset action edges; a fully released controller must arm menu
     * navigation so the physical Pause button cannot instantly
     * close the menu again on the same held press. */
    spider_sdl3_universal_reset(&state);
    menu_arm=0;menu_previous=0;
    if((context==SPIDER_UNIVERSAL_CTX_NATIVE_PAUSE ||
        previous_context==SPIDER_UNIVERSAL_CTX_NATIVE_PAUSE) &&
       pause_context_reports++<14u) {
      char msg[180];
      snprintf(msg,sizeof(msg),
        "SDL3-UNIVERSAL: PAUSE-MENU context transition %u -> %u (menu arm reset; held keys released on routing)",
        previous_context,context);
      log_native_pause_menu(msg);
    }
    previous_context=context;
  }
  if(context!=SPIDER_UNIVERSAL_CTX_3D) {
    unsigned i;
    spider_sdl3_gameover_trial_reset(&gameover_trial);
    /* Context controls are independent from the seven 3D game actions.
     * Keyboard remains available throughout menus and cinematics. */
    spider_sdl3_universal_reset(&state);
    /* The FIRST fresh neutral-armed activity edge may perform its normal
     * menu action: the activity selector already proved prior neutral,
     * focus and a unique physical owner in this very Flip. */
    if(fresh_activity_claim && !native_pause)menu_arm=1;
    if(!menu_arm) {
      if(spider_sdl3_universal_neutral(&sample)) {
        menu_arm=1;
        menu_confirm_unarmed_reported=0;
      } else if(context==SPIDER_UNIVERSAL_CTX_MENU &&
                !menu_confirm_unarmed_reported &&
                binding_held(profile->context[SPIDER_SDL3_CONTEXT_CONFIRM],&sample)) {
        log_menu_confirm("SDL3-MENU-CONFIRM: South/Confirm ignored; menu has not observed neutral input since context switch");
        menu_confirm_unarmed_reported=1;
      }
      menu_previous=0;
    } else {
      int confirm=binding_held(
        profile->context[SPIDER_SDL3_CONTEXT_CONFIRM],&sample);
      int back=binding_held(
        profile->context[SPIDER_SDL3_CONTEXT_BACK],&sample);
      /* The configured Pause control must ALSO resume the original
       * native Pause menu. This does not affect Pause in gameplay,
       * generic 2D menus or Bink. Circle/Back still closes Pause. */
      int resume=context==SPIDER_UNIVERSAL_CTX_NATIVE_PAUSE &&
        binding_held(profile->actions[SPIDER_SDL3_ACTION_PAUSE],&sample);
      if(confirm)menu_buttons|=1u<<4;
      if(back || resume)menu_buttons|=1u<<5;
      for(i=0;i<4u;i++) {
        if(sample.buttons&(1u<<(SPIDER_UNIVERSAL_DPAD_UP+i)))
          menu_buttons|=1u<<i;
      }
      if(sample.axis[SPIDER_SDL3_AXIS_LEFTY]<-12000)menu_buttons|=1u<<0;
      if(sample.axis[SPIDER_SDL3_AXIS_LEFTY]>12000)menu_buttons|=1u<<1;
      if(sample.axis[SPIDER_SDL3_AXIS_LEFTX]<-12000)menu_buttons|=1u<<2;
      if(sample.axis[SPIDER_SDL3_AXIS_LEFTX]>12000)menu_buttons|=1u<<3;
      if((menu_buttons&3u)==3u)menu_buttons&=~3u;
      if((menu_buttons&12u)==12u)menu_buttons&=~12u;
      if(context==SPIDER_UNIVERSAL_CTX_NATIVE_PAUSE &&
         menu_buttons!=menu_previous && pause_command_reports++<24u) {
        char msg[185];
        snprintf(msg,sizeof(msg),
          "SDL3-UNIVERSAL: PAUSE-MENU INPUT held=0x%02X previous=0x%02X (Up/Down/Left/Right/Confirm/Back)",
          menu_buttons,menu_previous);
        log_native_pause_menu(msg);
      }
      if((menu_buttons&(1u<<5)) && !(menu_previous&(1u<<5)))
        pulse(0x01u,"menu Back/Pause resume");
      else if((menu_buttons&(1u<<4)) && !(menu_previous&(1u<<4))) {
        if(context==SPIDER_UNIVERSAL_CTX_MENU) {
          /* Keep the old void pulse() API used by movie/3D safety hooks,
           * and authorize the delayed release ONLY for a new menu pulse. */
          if(!pulse_scan) {
            pulse(0x1cu,"menu Confirm");
            if(pulse_scan==0x1cu) {
              menu_confirm_pending=1;
              menu_confirm_hold_flips=1u;
              log_menu_confirm("SDL3-MENU-CONFIRM: South/Confirm injected Enter KEYDOWN accepted by OS; delayed KEYUP armed (DI reception unverified)");
            } else log_menu_confirm("SDL3-MENU-CONFIRM: Enter KEYDOWN refused by SendInput");
          } else log_menu_confirm("SDL3-MENU-CONFIRM: Enter KEYDOWN deferred while prior pulse pending");
        } else {
          unsigned previous_pulse=pulse_scan;
          pulse(0x1cu,"menu Confirm");
          if(context==SPIDER_UNIVERSAL_CTX_NATIVE_PAUSE) {
            if(previous_pulse==0u && pulse_scan==0x1cu)
              log_native_pause_confirm("SDL3-PAUSE-CONFIRM: South/A Enter KEYDOWN accepted by OS (game reception unverified)");
            else
              log_native_pause_confirm("SDL3-PAUSE-CONFIRM: South/A Enter KEYDOWN not issued (prior pulse pending or SendInput refused)");
          }
        }
      }
    }
    if(!update_keys(menu_buttons&0x0fu,scans)) {
      log_universal("SDL3-UNIVERSAL: menu SendInput failure; restoring native owner");
      restore_original("menu SendInput failed");
      return;
    }
    menu_previous=menu_buttons;
    return;
  }
  menu_arm=0;menu_previous=0;
  /* Preserve the first movement/action after automatic selection. This
   * exception is ONLY for a new foreground activity edge following a
   * fully neutral sample; ordinary focus/context rearm stays strict. */
  if(fresh_activity_claim) {
    state.selected_id=id;
    state.held_actions=0u;
    state.armed=1u;
  }
  result=spider_sdl3_universal_step(&state,profile,&sample,id,
                                      native_pause,&desired,&pause_edge);
  if(result!=1) {
    /* An identity/context rearm can request no 3D actions while an old
     * synthetic direction/action is still held. A failed KEYUP must
     * restore native ownership, not silently continue with a stuck key. */
    if(!update_keys(0u,scans)) {
      log_universal("SDL3-UNIVERSAL: neutral rearm KEYUP failed; restoring native owner");
      restore_original("neutral rearm KEYUP failed");
    }
    return;
  }
  if(gameover_trial_enabled) {
    /* A request-2 transition is only passive evidence. It is never
     * sufficient to synthesize Return, even when the user opts into the
     * confirmation trial without the new native-owner option. */
    int candidate=gameover_trial_candidate(context,menu,gameplay,bink,native_pause);
    int owner_confirm=candidate && gameover_native_owner_trial_enabled &&
      gameover_native_owner_hook_installed &&
      InterlockedCompareExchange(&gameover_native_owner_depth,0,0)>0;
    unsigned stable_before=gameover_trial.stable_frames;
    unsigned trial=0u;
    /* Permanent GAME OVER confirmation requires the strict original
     * owner and the neutral, single-press policy. */
    if(gameover_trial_enabled)
      trial=spider_sdl3_gameover_trial_step(&gameover_trial,owner_confirm,
        spider_sdl3_universal_neutral(&sample),
        gameover_trial_confirm_only(profile,&sample));
    if(owner_confirm &&
       stable_before<SPIDER_GAMEOVER_TRIAL_STABLE_FRAMES &&
       gameover_trial.stable_frames==SPIDER_GAMEOVER_TRIAL_STABLE_FRAMES &&
       report && gameover_trial_reports++<12u)
      report("SDL3-GAMEOVER: CANDIDATE stable within source-verified native GAME OVER owner for six Flips; awaiting neutral then one fresh South");
    if(trial) {
      /* Never combine 3D Jump/Space with the experiment's Enter,
       * nor repeat Enter while the physical button is held. */
      if(!update_keys(0u,scans)) {
        restore_original("GAME OVER trial action release failed");
        return;
      }
      if(trial==1u) {
        pulse(0x1cu,"native GAME OVER Return confirmation");
        if(pulse_scan!=0x1cu) {
          restore_original("GAME OVER trial Enter pulse failed");
          return;
        }
        if(report && gameover_trial_reports++<12u)
          report("SDL3-GAMEOVER: ENTER PULSE accepted by OS after fresh South inside authenticated native owner (game reception unverified)");
      }
      return;
    }
  }
  if(!update_keys(desired,scans)) {
    log_universal("SDL3-UNIVERSAL: SendInput failure; releasing and restoring native owner");
    restore_original("SendInput failed");
    return;
  }
  if(pause_edge && pause_reader_ready) {
    if(pause_gameplay_active()) {
      spider_sdl3_pause_queue(&pause_request,id,GetTickCount());
      log_pause_request("SDL3-PAUSE: Back/Share queued for native open poll");
    } else log_pause_request("SDL3-PAUSE: Back/Share outside active gameplay");
  } else if(pause_edge)pulse(0x01u,"3D Pause");
}
