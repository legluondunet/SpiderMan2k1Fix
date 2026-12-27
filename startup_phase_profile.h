/* One-shot opt-in startup profiler. Included after log_line().
 * Unified startup runs on the native game thread, outside the loader lock.
 * Record QPC samples in memory; report only AFTER successful first movie
 * presentation. No game-thread waits, clock writes or assets. Optional primary-volume
 * experiment alone may omit the native initial volume request (mode 1
 * verifies redundancy; mode 2 explicitly retains the initial unknown volume).
 * A separate opt-in Windows-only silent-buffer warmup can run in parallel.
 * Checkpoint calls preserve all registers, flags, FP/SIMD and LastError,
 * then tail-transfer to the exact original native target or replay a MOV.
 */
enum StartupPhase {
  SP_CORE_ENTRY,
  SP_EXE_VERIFIED,
  SP_SYSTEM_INVENTORY_BEGIN,
  SP_SYSTEM_INVENTORY_DONE,
  SP_CORE_READY,
  SP_DDRAW_CREATE_ENTER,
  SP_DDRAW_NATIVE_CREATE_BEGIN,
  SP_DDRAW_READY,
  SP_WINDOW_VISIBLE_REQUEST_DONE,
  SP_PRIMARY_SURFACES_READY,
  SP_FIRST_PRIMARY_BLACK_FILL,
  SP_D3D_CREATE_BEGIN,
  SP_D3D_DEVICE_READY,
  SP_NATIVE_443D81,
  SP_NATIVE_RESOURCE_GROUP_BEGIN,
  SP_NATIVE_RESOURCE_GROUP_END,
  SP_NATIVE_POST_INIT_PRELOAD_BEGIN,
  SP_FIRST_INTRO_OWNER,
  SP_BINK_OPEN_BEGIN,
  SP_BINK_OPEN_SUCCESS,
  SP_FIRST_BINK_DECODED_BEFORE_FLIP,
  SP_FIRST_FLIP_ENTER,
  SP_FIRST_FLIP_SDL_DONE,
  SP_FIRST_SUCCESSFUL_FLIP,
  SP_FIRST_BINK_PRESENT_SUBMIT,
  SP_FIRST_BINK_PRESENT_DONE,
  SP_NATIVE_STARTUP_ENTER,
  SP_NATIVE_46CC96,
  SP_NATIVE_46CCB2,
  SP_NATIVE_46CCC9,
  SP_NATIVE_443C50,
  SP_NATIVE_443C6B,
  SP_NATIVE_443C70,
  SP_NATIVE_443CC3,
  SP_NATIVE_443CDF,
  SP_NATIVE_443CE4,
  SP_NATIVE_443CF3,
  SP_NATIVE_443D02,
  SP_NATIVE_443D07,
  SP_NATIVE_443D0C,
  SP_NATIVE_443D11,
  SP_NATIVE_443D20,
  SP_NATIVE_443D25,
  SP_NATIVE_FONT00_BEGIN,
  SP_NATIVE_FONT01_BEGIN,
  SP_NATIVE_443D4A,
  SP_NATIVE_443D4F,
  SP_NATIVE_SPIDEY_KAT_BEGIN,
  SP_BINK_VOLUME_PAN_BEGIN,
  SP_BINK_VOLUME_PAN_DONE,
  SP_BINK_FIRST_WAIT_CALL,
  SP_BINK_FIRST_DO_FRAME_CALL,
  SP_BINK_FIRST_COPY_CALL,
  SP_FIRST_PRIMARY_FILL,
  SP_NATIVE_AFTER_D3D_CAPS,
  SP_DIRECTSOUND_CREATE_BEGIN,
  SP_DIRECTSOUND_CREATE_SUCCESS,
  SP_DIRECTSOUND_COOP_SUCCESS,
  SP_DIRECTSOUND_PRIMARY_BEGIN,
  SP_DIRECTSOUND_PRIMARY_CREATED,
  SP_DIRECTSOUND_PRIMARY_PLAY_BEGIN,
  SP_DIRECTINPUT_CREATE_BEGIN,
  SP_RENDERER_INITIAL_STATES_BEGIN,
  SP_NATIVE_MAIN_ENTRY,
  SP_BINK_FIRST_DO_FRAME_RETURN,
  SP_BINK_FIRST_SURFACE_LOCK_BEGIN,
  SP_BINK_FIRST_SURFACE_LOCK_DONE,
  SP_DIRECTSOUND_PRIMARY_GETVOLUME_BEGIN,
  SP_DIRECTSOUND_PRIMARY_GETVOLUME_RETURN,
  SP_DIRECTSOUND_PRIMARY_SETVOLUME_BEGIN,
  SP_DIRECTSOUND_PRIMARY_SETVOLUME_RETURN,
  SP_DIRECTSOUND_PRIMARY_VOLUME_DONE,
  SP_COUNT
};
static const char *const startup_phase_names[SP_COUNT]={
  "core_entry",
  "exe_verified",
  "system_inventory_begin",
  "system_inventory_done",
  "core_ready",
  "ddraw_create_enter",
  "ddraw_native_create_begin",
  "ddraw_ready",
  "window_visible_request_done",
  "primary_surfaces_ready",
  "first_primary_black_fill",
  "d3d_create_begin",
  "d3d_device_ready",
  "native_443d81",
  "native_resource_group_begin",
  "native_resource_group_end",
  "native_post_init_preload_begin",
  "first_intro_owner",
  "bink_open_begin",
  "bink_open_success",
  "first_bink_decoded_before_flip",
  "first_flip_enter",
  "first_flip_sdl_done",
  "first_successful_flip",
  "first_bink_present_submit",
  "first_bink_present_done",
  "native_startup_enter",
  "native_46cc96",
  "native_46ccb2",
  "native_46ccc9",
  "native_443c50",
  "native_443c6b",
  "native_443c70",
  "native_443cc3",
  "native_443cdf",
  "native_443ce4",
  "native_443cf3",
  "native_443d02",
  "native_443d07",
  "native_443d0c",
  "native_443d11",
  "native_443d20",
  "native_443d25",
  "native_font00_begin",
  "native_font01_begin",
  "native_443d4a",
  "native_443d4f",
  "native_spidey_kat_begin",
  "bink_volume_pan_begin",
  "bink_volume_pan_done",
  "bink_first_wait_call",
  "bink_first_do_frame_call",
  "bink_first_copy_call",
  "first_primary_fill",
  "native_after_d3d_caps",
  "directsound_create_begin",
  "directsound_create_success",
  "directsound_coop_success",
  "directsound_primary_begin",
  "directsound_primary_created",
  "directsound_primary_play_begin",
  "directinput_create_begin",
  "renderer_initial_states_begin",
  "native_main_entry",
  "bink_first_do_frame_return",
  "bink_first_surface_lock_begin",
  "bink_first_surface_lock_done",
  "directsound_primary_getvolume_begin",
  "directsound_primary_getvolume_return",
  "directsound_primary_setvolume_begin",
  "directsound_primary_setvolume_return",
  "directsound_primary_volume_done",
};
static int startup_profile_active __attribute__((used))=0;
static DWORD startup_profile_thread=0;
static LONGLONG startup_profile_log_ticks=0;
static unsigned startup_profile_log_calls=0;
static LONGLONG startup_profile_log_snapshot[SP_COUNT];
static unsigned startup_profile_log_call_snapshot[SP_COUNT];
static LARGE_INTEGER startup_profile_frequency;
static LARGE_INTEGER startup_profile_ticks[SP_COUNT];
static unsigned char startup_profile_seen[SP_COUNT];
#ifdef SPIDER_UNIFIED_FIX
static int startup_audio_guard=0;
static int startup_audio_hook_installed=0;
static int startup_audio_observed=0, startup_audio_get_called=0, startup_audio_set_called=0, startup_audio_skipped=0;
static LONG startup_audio_requested=0, startup_audio_value=0;
static HRESULT startup_audio_get_hr=0, startup_audio_set_hr=0;
#include "startup_audio_warmup.h"
#endif

__attribute__((used,noinline)) static void __cdecl startup_profile_mark(unsigned event) {
  DWORD last;
  if(!startup_profile_active || event>=SP_COUNT || startup_profile_seen[event]) return;
  last=GetLastError();
  if(QueryPerformanceCounter(&startup_profile_ticks[event])) {
    startup_profile_log_snapshot[event]=startup_profile_log_ticks;
    startup_profile_log_call_snapshot[event]=startup_profile_log_calls;
    startup_profile_seen[event]=1;
#ifdef SPIDER_UNIFIED_FIX
    if(event==SP_EXE_VERIFIED)startup_warmup_begin();
#endif
  }
  SetLastError(last);
}
#ifdef SPIDER_UNIFIED_FIX
#include "startup_bink_profile.h"
#endif
static void startup_profile_begin(void) {
#ifdef SPIDER_UNIFIED_FIX
  char opt[3]={0};
  if(GetEnvironmentVariableA("SPIDERMAN2K1FIX_STARTUP_PROFILE",opt,sizeof(opt))!=1 ||
     opt[0]!='1' || !QueryPerformanceFrequency(&startup_profile_frequency) ||
     startup_profile_frequency.QuadPart<=0) return;
  opt[0]=0;
  if(GetEnvironmentVariableA("SPIDERMAN2K1FIX_STARTUP_AUDIO_GUARD",opt,sizeof(opt))==1 &&
     (opt[0]=='1' || opt[0]=='2')) startup_audio_guard=opt[0]-'0';
  startup_profile_thread=GetCurrentThreadId();
  startup_profile_active=1;
  startup_profile_mark(SP_CORE_ENTRY);
#endif
}
/* Time spent writing existing log lines on the synchronous startup thread.
 * Includes file open, write, close and first session setup, not formatting
 * that takes place in callers. Preserve last-error around timing queries. */
static BOOL startup_profile_log_begin(LARGE_INTEGER *start) {
  DWORD last;
  BOOL ok;
  if(!startup_profile_active || GetCurrentThreadId()!=startup_profile_thread)return FALSE;
  last=GetLastError();
  ok=QueryPerformanceCounter(start);
  SetLastError(last);
  return ok;
}
static void startup_profile_log_end(const LARGE_INTEGER *start) {
  LARGE_INTEGER end;
  DWORD last=GetLastError();
  if(QueryPerformanceCounter(&end) && end.QuadPart>=start->QuadPart) {
    startup_profile_log_ticks+=end.QuadPart-start->QuadPart;
    ++startup_profile_log_calls;
  }
  SetLastError(last);
}
static void startup_profile_report(void) {
  unsigned char emitted[SP_COUNT]={0};
  double previous=0,previous_log_ms=0;
  unsigned previous_log_calls=0;
  unsigned i,j;
  char line[256];
  if(!startup_profile_active || !startup_profile_seen[SP_CORE_ENTRY] ||
     !startup_profile_seen[SP_FIRST_BINK_PRESENT_DONE]) return;
  startup_profile_active=0;
  log_line("STARTUP-PROFILE: QPC elapsed since core entry; delta is since previous observed event, not isolated function CPU time");
  for(i=0;i<SP_COUNT;i++) {
    unsigned best=SP_COUNT;
    double ms,log_ms;
    for(j=0;j<SP_COUNT;j++)
      if(startup_profile_seen[j] && !emitted[j] &&
         (best==SP_COUNT || startup_profile_ticks[j].QuadPart<startup_profile_ticks[best].QuadPart)) best=j;
    if(best==SP_COUNT)break;
    emitted[best]=1;
    ms=1000.0*(double)(startup_profile_ticks[best].QuadPart-startup_profile_ticks[SP_CORE_ENTRY].QuadPart)/
      (double)startup_profile_frequency.QuadPart;
    log_ms=1000.0*(double)startup_profile_log_snapshot[best]/(double)startup_profile_frequency.QuadPart;
    snprintf(line,sizeof(line),"STARTUP-PROFILE: event=%s t_ms=%.3f delta_ms=%.3f log_ms=%.3f log_delta_ms=%.3f log_calls_delta=%u",
      startup_phase_names[best],ms,ms-previous,log_ms,log_ms-previous_log_ms,
      startup_profile_log_call_snapshot[best]-previous_log_calls);
    log_line(line);
    previous=ms;previous_log_ms=log_ms;previous_log_calls=startup_profile_log_call_snapshot[best];
  }
  for(i=0;i<SP_COUNT;i++)if(!startup_profile_seen[i]) {
    snprintf(line,sizeof(line),"STARTUP-PROFILE: event=%s not_observed",startup_phase_names[i]);
    log_line(line);
  }
#ifdef SPIDER_UNIFIED_FIX
  snprintf(line,sizeof(line),"STARTUP-AUDIO: guard=%d installed=%d observed=%d requested=%ld get_called=%d get_hr=%08lX current=%ld set_called=%d set_hr=%08lX skipped=%d reason=%s",
    startup_audio_guard,startup_audio_hook_installed,startup_audio_observed,(long)startup_audio_requested,
    startup_audio_get_called,(unsigned long)(uint32_t)startup_audio_get_hr,(long)startup_audio_value,
    startup_audio_set_called,(unsigned long)(uint32_t)startup_audio_set_hr,startup_audio_skipped,
    startup_audio_skipped?(startup_audio_guard==2?"retain-initial-unverified":"confirmed-redundant"):"native");
  log_line(line);
  startup_bink_report();
  startup_warmup_report();
#endif
  log_line("STARTUP-PROFILE: COMPLETE (first decoded Bink frame submitted successfully; not display scanout)");
}

#ifdef SPIDER_UNIFIED_FIX
/* Exact primary-buffer startup call only, not a vtable hook. The native
 * caller pushes LONG volume and the COM object before its five-byte
 * mov ecx,[eax]; call [ecx+0x3c]. Keep the same stdcall argument cleanup.
 * Control mode invokes original SetVolume unchanged. Guard mode queries
 * GetVolume on the same buffer and omits the write ONLY if DS_OK and both
 * volumes equal DSBVOLUME_MAX (0). Unknown or different values fall back.
 * Explicit mode 2 keeps the new primary buffer's initial volume without
 * querying or writing it; this is a diagnostic only, not a proof of
 * equivalence on other systems. Both modes are first-call only.
 * No global gain, secondary buffer, Bink audio, device or INI changes. */
typedef HRESULT (WINAPI *StartupDSSetVolume)(void *, LONG);
typedef HRESULT (WINAPI *StartupDSGetVolume)(void *, LONG *);
static HRESULT WINAPI __attribute__((noinline,force_align_arg_pointer))
startup_primary_volume(void *buffer, LONG requested) {
  void **vt=*(void ***)buffer;
  StartupDSSetVolume set=(StartupDSSetVolume)vt[15];
  DWORD before=GetLastError();
  HRESULT hr;
  if(!startup_profile_active || startup_audio_observed || GetCurrentThreadId()!=startup_profile_thread) {
    SetLastError(before);
    return set(buffer,requested);
  }
  startup_audio_observed=1;
  startup_audio_requested=requested;
  if(startup_audio_guard==2 && requested==0) {
    startup_audio_skipped=1;
    startup_profile_mark(SP_DIRECTSOUND_PRIMARY_VOLUME_DONE);
    SetLastError(before);
    return 0;
  }
  if(startup_audio_guard==1 && requested==0 && vt[6]) {
    StartupDSGetVolume get=(StartupDSGetVolume)vt[6];
    LONG current=1; /* sentinel: a nonzero value cannot authorize skipping */
    startup_audio_get_called=1;
    startup_profile_mark(SP_DIRECTSOUND_PRIMARY_GETVOLUME_BEGIN);
    SetLastError(before);
    hr=get(buffer,&current);
    startup_audio_get_hr=hr;
    startup_audio_value=current;
    startup_profile_mark(SP_DIRECTSOUND_PRIMARY_GETVOLUME_RETURN);
    if(hr==0 && current==requested) {
      startup_audio_skipped=1;
      startup_profile_mark(SP_DIRECTSOUND_PRIMARY_VOLUME_DONE);
      SetLastError(before);
      return 0;
    }
  }
  startup_audio_set_called=1;
  startup_profile_mark(SP_DIRECTSOUND_PRIMARY_SETVOLUME_BEGIN);
  SetLastError(before);
  hr=set(buffer,requested);
  startup_audio_set_hr=hr;
  startup_profile_mark(SP_DIRECTSOUND_PRIMARY_SETVOLUME_RETURN);
  startup_profile_mark(SP_DIRECTSOUND_PRIMARY_VOLUME_DONE);
  return hr;
}
/* Install only in the opt-in profiler, after executable verification and
 * the normal native startup patches. Check the original five instruction
 * bytes AND its original argument setup/return tests before writing. */
static void startup_audio_install(void) {
  static const BYTE signature[]={0xa1,0x1c,0xbf,0x6b,0x00,0x6a,0x00,0x50,0x8b,0x08,0xff,0x51,0x3c,0x8b,0xf0,0x85,0xf6,0x74,0x22};
  BYTE *site=(BYTE *)(uintptr_t)0x503a75u, patch[5];
  uint32_t rel;
  DWORD old,ignored;
  if(memcmp((const void *)(uintptr_t)0x503a6du,signature,8)!=0 ||
     memcmp(site,signature+8,sizeof(signature)-8)!=0) {
    /* The previous checkpoint may already replace the first MOV.
     * Install this hook before the native checkpoint loop. */
    log_line("STARTUP-AUDIO: incompatible primary volume signature; native call retained");
    return;
  }
  if(!VirtualProtect(site,sizeof(patch),PAGE_EXECUTE_READWRITE,&old)) {
    log_line("STARTUP-AUDIO: primary volume protection failed; native call retained");
    return;
  }
  rel=(uint32_t)((uintptr_t)startup_primary_volume-(uintptr_t)site-5u);
  patch[0]=0xe8;memcpy(patch+1,&rel,4);
  memcpy(site,patch,sizeof(patch));
  FlushInstructionCache(GetCurrentProcess(),site,sizeof(patch));
  startup_audio_hook_installed=1;
  if(!VirtualProtect(site,sizeof(patch),old,&ignored))
    log_line("STARTUP-AUDIO: WARNING primary volume protection restore failed");
  log_line(startup_audio_guard==2?"STARTUP-AUDIO: keep-initial-volume trial armed (no query; equivalence not assumed)":
    startup_audio_guard==1?"STARTUP-AUDIO: guarded redundant-volume trial armed":"STARTUP-AUDIO: native volume timing control armed");
}
/* Markers at exact instruction boundaries: original arguments, registers,
 * EFLAGS, x87/MMX/XMM state and native callee ABI stay unchanged.
 * The saved register block is held in callee-saved EBX across the C call.
 * The temporary FXSAVE area and C call stack are 16-byte aligned. */
#define STARTUP_TRACE_STUB(name,event,tail) \
  __attribute__((naked,used)) static void name(void) { \
    __asm__ __volatile__( \
      "pushfl\n\tcmpl $0,_startup_profile_active\n\tje 1f\n\tpushal\n\tcld\n\tmovl %esp,%ebx\n\tandl $-16,%esp\n\t" \
      "subl $512,%esp\n\tfxsave (%esp)\n\tsubl $12,%esp\n\t" \
      "pushl $" #event "\n\tcall _startup_profile_mark\n\taddl $16,%esp\n\t" \
      "fxrstor (%esp)\n\tmovl %ebx,%esp\n\tpopal\n\t1:\n\tpopfl\n\t" \
      tail "\n\t"); \
  }
#define STARTUP_NATIVE_STUB(name,event,target) STARTUP_TRACE_STUB(name,event,"pushl $" #target "\n\tret")
#define STARTUP_INDIRECT_STUB(name,event,slot) STARTUP_TRACE_STUB(name,event,"jmp *" #slot)
STARTUP_NATIVE_STUB(startup_stub_native_443d81,13,0x407fc0)
STARTUP_NATIVE_STUB(startup_stub_native_resource_group_begin,14,0x4cac20)
STARTUP_NATIVE_STUB(startup_stub_native_resource_group_end,15,0x430880)
STARTUP_NATIVE_STUB(startup_stub_native_post_init_preload_begin,16,0x510da0)
STARTUP_NATIVE_STUB(startup_stub_first_intro_owner,17,0x470750)
STARTUP_NATIVE_STUB(startup_stub_bink_open_begin,18,0x50b160)
STARTUP_NATIVE_STUB(startup_stub_bink_open_success,19,0x440920)
STARTUP_NATIVE_STUB(startup_stub_first_bink_decoded_before_flip,20,0x502990)
STARTUP_NATIVE_STUB(startup_stub_native_startup_enter,26,0x443c10)
STARTUP_NATIVE_STUB(startup_stub_native_46cc96,27,0x4829d0)
STARTUP_NATIVE_STUB(startup_stub_native_46ccb2,28,0x505b70)
STARTUP_NATIVE_STUB(startup_stub_native_46ccc9,29,0x505470)
STARTUP_NATIVE_STUB(startup_stub_native_443c50,30,0x457e00)
STARTUP_NATIVE_STUB(startup_stub_native_443c6b,31,0x430350)
STARTUP_NATIVE_STUB(startup_stub_native_443c70,32,0x4e5b90)
STARTUP_NATIVE_STUB(startup_stub_native_443cc3,33,0x505cb0)
STARTUP_NATIVE_STUB(startup_stub_native_443cdf,34,0x46c940)
STARTUP_NATIVE_STUB(startup_stub_native_443ce4,35,0x479280)
STARTUP_NATIVE_STUB(startup_stub_native_443cf3,36,0x4c92b0)
STARTUP_NATIVE_STUB(startup_stub_native_443d02,37,0x470fd0)
STARTUP_NATIVE_STUB(startup_stub_native_443d07,38,0x470740)
STARTUP_NATIVE_STUB(startup_stub_native_443d0c,39,0x453200)
STARTUP_NATIVE_STUB(startup_stub_native_443d11,40,0x4799b0)
STARTUP_NATIVE_STUB(startup_stub_native_443d20,41,0x4613b0)
STARTUP_NATIVE_STUB(startup_stub_native_443d25,42,0x461700)
STARTUP_NATIVE_STUB(startup_stub_native_font00_begin,43,0x458aa0)
STARTUP_NATIVE_STUB(startup_stub_native_font01_begin,44,0x458aa0)
STARTUP_NATIVE_STUB(startup_stub_native_443d4a,45,0x440950)
STARTUP_NATIVE_STUB(startup_stub_native_443d4f,46,0x43f7a0)
STARTUP_NATIVE_STUB(startup_stub_native_spidey_kat_begin,47,0x4718b0)
STARTUP_NATIVE_STUB(startup_stub_bink_volume_pan_begin,48,0x50b120)
STARTUP_NATIVE_STUB(startup_stub_bink_volume_pan_done,49,0x479470)
STARTUP_INDIRECT_STUB(startup_stub_bink_first_wait_call,50,0x53b214)
STARTUP_INDIRECT_STUB(startup_stub_bink_first_do_frame_call,51,0x53b204)
STARTUP_INDIRECT_STUB(startup_stub_bink_first_copy_call,52,0x53b20c)
#define STARTUP_REPLAY_EAX_MEM(name,event,address) STARTUP_TRACE_STUB(name,event,"movl " #address ",%eax\n\tret")
#define STARTUP_REPLAY_ECX_IMM(name,event,value) STARTUP_TRACE_STUB(name,event,"movl $" #value ",%ecx\n\tret")
#define STARTUP_REPLAY_EDX_MEM(name,event,address) STARTUP_TRACE_STUB(name,event,"movl " #address ",%edx\n\tret")
STARTUP_REPLAY_EDX_MEM(startup_stub_native_after_d3d_caps,54,0x6b78e4)
STARTUP_NATIVE_STUB(startup_stub_directsound_create_begin,55,0x517a70)
STARTUP_REPLAY_EAX_MEM(startup_stub_directsound_create_success,56,0x6b7920)
STARTUP_REPLAY_ECX_IMM(startup_stub_directsound_coop_success,57,0x18)
STARTUP_NATIVE_STUB(startup_stub_directsound_primary_begin,58,0x5039f0)
STARTUP_REPLAY_EAX_MEM(startup_stub_directsound_primary_created,59,0x6bbf1c)
STARTUP_REPLAY_EAX_MEM(startup_stub_directsound_primary_play_begin,60,0x6bbf1c)
STARTUP_NATIVE_STUB(startup_stub_directinput_create_begin,61,0x51672c)
STARTUP_NATIVE_STUB(startup_stub_renderer_initial_states_begin,62,0x502220)
STARTUP_NATIVE_STUB(startup_stub_native_main_entry,63,0x455c90)
STARTUP_REPLAY_ECX_IMM(startup_stub_bink_first_do_frame_return,64,0x1f)
STARTUP_REPLAY_EAX_MEM(startup_stub_bink_first_surface_lock_begin,65,0xac0a3c)
STARTUP_REPLAY_EDX_MEM(startup_stub_bink_first_surface_lock_done,66,0xac0b68)
#undef STARTUP_REPLAY_EAX_MEM
#undef STARTUP_REPLAY_ECX_IMM
#undef STARTUP_REPLAY_EDX_MEM
#undef STARTUP_NATIVE_STUB
#undef STARTUP_INDIRECT_STUB
#undef STARTUP_TRACE_STUB
typedef struct StartupNativeCheckpoint {
  uintptr_t site,target;
  void (*stub)(void);
  unsigned event;
  unsigned kind; /* 0 E8 call, 1 FF15 IAT, 2 A1 load EAX, 3 B9 ECX immediate, 4 8B15 load EDX */
} StartupNativeCheckpoint;
static const StartupNativeCheckpoint startup_checkpoints[]={
  {0x443d81u,0x407fc0u,startup_stub_native_443d81,SP_NATIVE_443D81,0},
  {0x443db6u,0x4cac20u,startup_stub_native_resource_group_begin,SP_NATIVE_RESOURCE_GROUP_BEGIN,0},
  {0x443ef5u,0x430880u,startup_stub_native_resource_group_end,SP_NATIVE_RESOURCE_GROUP_END,0},
  {0x455ce4u,0x510da0u,startup_stub_native_post_init_preload_begin,SP_NATIVE_POST_INIT_PRELOAD_BEGIN,0},
  {0x455cf1u,0x470750u,startup_stub_first_intro_owner,SP_FIRST_INTRO_OWNER,0},
  {0x4707beu,0x50b160u,startup_stub_bink_open_begin,SP_BINK_OPEN_BEGIN,0},
  {0x4707d8u,0x440920u,startup_stub_bink_open_success,SP_BINK_OPEN_SUCCESS,0},
  {0x50b71au,0x502990u,startup_stub_first_bink_decoded_before_flip,SP_FIRST_BINK_DECODED_BEFORE_FLIP,0},
  {0x455cdfu,0x443c10u,startup_stub_native_startup_enter,SP_NATIVE_STARTUP_ENTER,0},
  {0x46cc96u,0x4829d0u,startup_stub_native_46cc96,SP_NATIVE_46CC96,0},
  {0x46ccb2u,0x505b70u,startup_stub_native_46ccb2,SP_NATIVE_46CCB2,0},
  {0x46ccc9u,0x505470u,startup_stub_native_46ccc9,SP_NATIVE_46CCC9,0},
  {0x443c50u,0x457e00u,startup_stub_native_443c50,SP_NATIVE_443C50,0},
  {0x443c6bu,0x430350u,startup_stub_native_443c6b,SP_NATIVE_443C6B,0},
  {0x443c70u,0x4e5b90u,startup_stub_native_443c70,SP_NATIVE_443C70,0},
  {0x443cc3u,0x505cb0u,startup_stub_native_443cc3,SP_NATIVE_443CC3,0},
  {0x443cdfu,0x46c940u,startup_stub_native_443cdf,SP_NATIVE_443CDF,0},
  {0x443ce4u,0x479280u,startup_stub_native_443ce4,SP_NATIVE_443CE4,0},
  {0x443cf3u,0x4c92b0u,startup_stub_native_443cf3,SP_NATIVE_443CF3,0},
  {0x443d02u,0x470fd0u,startup_stub_native_443d02,SP_NATIVE_443D02,0},
  {0x443d07u,0x470740u,startup_stub_native_443d07,SP_NATIVE_443D07,0},
  {0x443d0cu,0x453200u,startup_stub_native_443d0c,SP_NATIVE_443D0C,0},
  {0x443d11u,0x4799b0u,startup_stub_native_443d11,SP_NATIVE_443D11,0},
  {0x443d20u,0x4613b0u,startup_stub_native_443d20,SP_NATIVE_443D20,0},
  {0x443d25u,0x461700u,startup_stub_native_443d25,SP_NATIVE_443D25,0},
  {0x443d35u,0x458aa0u,startup_stub_native_font00_begin,SP_NATIVE_FONT00_BEGIN,0},
  {0x443d45u,0x458aa0u,startup_stub_native_font01_begin,SP_NATIVE_FONT01_BEGIN,0},
  {0x443d4au,0x440950u,startup_stub_native_443d4a,SP_NATIVE_443D4A,0},
  {0x443d4fu,0x43f7a0u,startup_stub_native_443d4f,SP_NATIVE_443D4F,0},
  {0x443d59u,0x4718b0u,startup_stub_native_spidey_kat_begin,SP_NATIVE_SPIDEY_KAT_BEGIN,0},
  {0x47080bu,0x50b120u,startup_stub_bink_volume_pan_begin,SP_BINK_VOLUME_PAN_BEGIN,0},
  {0x470815u,0x479470u,startup_stub_bink_volume_pan_done,SP_BINK_VOLUME_PAN_DONE,0},
  {0x50b5bdu,0x53b214u,startup_stub_bink_first_wait_call,SP_BINK_FIRST_WAIT_CALL,1},
  {0x50b5d9u,0x53b204u,startup_stub_bink_first_do_frame_call,SP_BINK_FIRST_DO_FRAME_CALL,1},
  {0x50b676u,0x53b20cu,startup_stub_bink_first_copy_call,SP_BINK_FIRST_COPY_CALL,1},
  {0x4febb7u,0x6b78e4u,startup_stub_native_after_d3d_caps,SP_NATIVE_AFTER_D3D_CAPS,4},
  {0x4fdf30u,0x517a70u,startup_stub_directsound_create_begin,SP_DIRECTSOUND_CREATE_BEGIN,0},
  {0x4fdf44u,0x6b7920u,startup_stub_directsound_create_success,SP_DIRECTSOUND_CREATE_SUCCESS,2},
  {0x4fdff3u,0x18u,startup_stub_directsound_coop_success,SP_DIRECTSOUND_COOP_SUCCESS,3},
  {0x4fe0cau,0x5039f0u,startup_stub_directsound_primary_begin,SP_DIRECTSOUND_PRIMARY_BEGIN,0},
  {0x503a6du,0x6bbf1cu,startup_stub_directsound_primary_created,SP_DIRECTSOUND_PRIMARY_CREATED,2},
  {0x503aa2u,0x6bbf1cu,startup_stub_directsound_primary_play_begin,SP_DIRECTSOUND_PRIMARY_PLAY_BEGIN,2},
  {0x4fe0e4u,0x51672cu,startup_stub_directinput_create_begin,SP_DIRECTINPUT_CREATE_BEGIN,0},
  {0x4fe1a3u,0x502220u,startup_stub_renderer_initial_states_begin,SP_RENDERER_INITIAL_STATES_BEGIN,0},
  {0x515c18u,0x455c90u,startup_stub_native_main_entry,SP_NATIVE_MAIN_ENTRY,0},
  {0x50b5dfu,0x1fu,startup_stub_bink_first_do_frame_return,SP_BINK_FIRST_DO_FRAME_RETURN,3},
  {0x50b5eeu,0xac0a3cu,startup_stub_bink_first_surface_lock_begin,SP_BINK_FIRST_SURFACE_LOCK_BEGIN,2},
  {0x50b64au,0xac0b68u,startup_stub_bink_first_surface_lock_done,SP_BINK_FIRST_SURFACE_LOCK_DONE,4},
};
/* Called after all permanent patches, on the synchronous DirectDraw startup
 * gate. Only patch exact original CALL or MOV instructions in the SHA-verified image.
 * An incompatible site is left untouched; no broad signature scanning. */
static void startup_profile_install(void) {
  unsigned i,installed=0;
  char line[192];
  if(!startup_profile_active)return;
  if(!debug_log_enabled || (uintptr_t)GetModuleHandleA(NULL)!=0x400000u) {
    startup_profile_active=0;
    return;
  }
  startup_audio_install();
  startup_bink_install();
  for(i=0;i<sizeof(startup_checkpoints)/sizeof(startup_checkpoints[0]);i++) {
    const StartupNativeCheckpoint *cp=&startup_checkpoints[i];
    BYTE *site=(BYTE*)cp->site, expected[6], replacement[6];
    unsigned len=(cp->kind==1 || cp->kind==4)?6u:5u;
    uint32_t rel=(uint32_t)(cp->target-cp->site-5u);
    DWORD old,ignored;
    uint32_t operand=(uint32_t)cp->target;
    switch(cp->kind) {
    case 1: expected[0]=0xff;expected[1]=0x15;memcpy(expected+2,&operand,4);break;
    case 2: expected[0]=0xa1;memcpy(expected+1,&operand,4);break;
    case 3: expected[0]=0xb9;memcpy(expected+1,&operand,4);break;
    case 4: expected[0]=0x8b;expected[1]=0x15;memcpy(expected+2,&operand,4);break;
    default: expected[0]=0xe8;memcpy(expected+1,&rel,4);break;
    }
    if(memcmp(site,expected,len)!=0 || !VirtualProtect(site,len,PAGE_EXECUTE_READWRITE,&old)) {
      snprintf(line,sizeof(line),"STARTUP-PROFILE: skipped native checkpoint %s at %08lX",
        startup_phase_names[cp->event],(unsigned long)cp->site);
      log_line(line);
      continue;
    }
    rel=(uint32_t)((uintptr_t)cp->stub-cp->site-5u);
    replacement[0]=0xe8;memcpy(replacement+1,&rel,4);replacement[5]=0x90;
    memcpy(site,replacement,len);
    FlushInstructionCache(GetCurrentProcess(),site,len);
    if(!VirtualProtect(site,len,old,&ignored))
      log_line("STARTUP-PROFILE: WARNING native checkpoint protection restore failed");
    ++installed;
  }
  snprintf(line,sizeof(line),"STARTUP-PROFILE: enabled checkpoints=%u/%u (timestamps; optional separately reported primary-volume guard; no added delay)",installed,
    (unsigned)(sizeof(startup_checkpoints)/sizeof(startup_checkpoints[0])));
  log_line(line);
}
#else
static void startup_profile_install(void) {}
#endif

