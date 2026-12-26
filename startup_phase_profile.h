/* One-shot opt-in startup profiler. Included after log_line().
 * Unified startup runs on the native game thread, outside the loader lock.
 * Record QPC samples in memory; report only AFTER successful first movie
 * presentation. No waits, clock writes, assets, or playback changes.
 * Checkpoint calls preserve all registers, flags, FP/SIMD and LastError,
 * then tail-transfer to the exact original native target.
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
};
static int startup_profile_active=0;
static LARGE_INTEGER startup_profile_frequency;
static LARGE_INTEGER startup_profile_ticks[SP_COUNT];
static unsigned char startup_profile_seen[SP_COUNT];

__attribute__((used,noinline)) static void __cdecl startup_profile_mark(unsigned event) {
  DWORD last;
  if(!startup_profile_active || event>=SP_COUNT || startup_profile_seen[event]) return;
  last=GetLastError();
  if(QueryPerformanceCounter(&startup_profile_ticks[event]))
    startup_profile_seen[event]=1;
  SetLastError(last);
}
static void startup_profile_begin(void) {
#ifdef SPIDER_UNIFIED_FIX
  char opt[3]={0};
  if(GetEnvironmentVariableA("SPIDERMAN2K1FIX_STARTUP_PROFILE",opt,sizeof(opt))!=1 ||
     opt[0]!='1' || !QueryPerformanceFrequency(&startup_profile_frequency) ||
     startup_profile_frequency.QuadPart<=0) return;
  startup_profile_active=1;
  startup_profile_mark(SP_CORE_ENTRY);
#endif
}
static void startup_profile_report(void) {
  unsigned char emitted[SP_COUNT]={0};
  double previous=0;
  unsigned i,j;
  char line[256];
  if(!startup_profile_active || !startup_profile_seen[SP_CORE_ENTRY] ||
     !startup_profile_seen[SP_FIRST_BINK_PRESENT_DONE]) return;
  startup_profile_active=0;
  log_line("STARTUP-PROFILE: QPC elapsed since core entry; delta is since previous observed event, not isolated function CPU time");
  for(i=0;i<SP_COUNT;i++) {
    unsigned best=SP_COUNT;
    double ms;
    for(j=0;j<SP_COUNT;j++)
      if(startup_profile_seen[j] && !emitted[j] &&
         (best==SP_COUNT || startup_profile_ticks[j].QuadPart<startup_profile_ticks[best].QuadPart)) best=j;
    if(best==SP_COUNT)break;
    emitted[best]=1;
    ms=1000.0*(double)(startup_profile_ticks[best].QuadPart-startup_profile_ticks[SP_CORE_ENTRY].QuadPart)/
      (double)startup_profile_frequency.QuadPart;
    snprintf(line,sizeof(line),"STARTUP-PROFILE: event=%s t_ms=%.3f delta_ms=%.3f",
      startup_phase_names[best],ms,ms-previous);
    log_line(line);
    previous=ms;
  }
  for(i=0;i<SP_COUNT;i++)if(!startup_profile_seen[i]) {
    snprintf(line,sizeof(line),"STARTUP-PROFILE: event=%s not_observed",startup_phase_names[i]);
    log_line(line);
  }
  log_line("STARTUP-PROFILE: COMPLETE (first decoded Bink frame submitted successfully; not display scanout)");
}

#ifdef SPIDER_UNIFIED_FIX
/* Before-only markers: original arguments, return address, registers,
 * EFLAGS, x87/MMX/XMM state and native callee ABI stay unchanged.
 * The saved register block is held in callee-saved EBX across the C call.
 * The temporary FXSAVE area and C call stack are 16-byte aligned. */
#define STARTUP_NATIVE_STUB(name,event,target) \
  __attribute__((naked,used)) static void name(void) { \
    __asm__ __volatile__( \
      "pushfl\n\tpushal\n\tmovl %esp,%ebx\n\tandl $-16,%esp\n\t" \
      "subl $512,%esp\n\tfxsave (%esp)\n\tsubl $12,%esp\n\t" \
      "pushl $" #event "\n\tcall _startup_profile_mark\n\taddl $16,%esp\n\t" \
      "fxrstor (%esp)\n\tmovl %ebx,%esp\n\tpopal\n\tpopfl\n\t" \
      "pushl $" #target "\n\tret\n\t"); \
  }
STARTUP_NATIVE_STUB(startup_stub_native_443d81,13,0x407fc0)
STARTUP_NATIVE_STUB(startup_stub_native_resource_group_begin,14,0x4cac20)
STARTUP_NATIVE_STUB(startup_stub_native_resource_group_end,15,0x430880)
STARTUP_NATIVE_STUB(startup_stub_native_post_init_preload_begin,16,0x510da0)
STARTUP_NATIVE_STUB(startup_stub_first_intro_owner,17,0x470750)
STARTUP_NATIVE_STUB(startup_stub_bink_open_begin,18,0x50b160)
STARTUP_NATIVE_STUB(startup_stub_bink_open_success,19,0x440920)
STARTUP_NATIVE_STUB(startup_stub_first_bink_decoded_before_flip,20,0x502990)
#undef STARTUP_NATIVE_STUB
typedef struct StartupNativeCheckpoint {
  uintptr_t site,target;
  void (*stub)(void);
  unsigned event;
} StartupNativeCheckpoint;
static const StartupNativeCheckpoint startup_checkpoints[]={
  {0x443d81u,0x407fc0u,startup_stub_native_443d81,SP_NATIVE_443D81},
  {0x443db6u,0x4cac20u,startup_stub_native_resource_group_begin,SP_NATIVE_RESOURCE_GROUP_BEGIN},
  {0x443ef5u,0x430880u,startup_stub_native_resource_group_end,SP_NATIVE_RESOURCE_GROUP_END},
  {0x455ce4u,0x510da0u,startup_stub_native_post_init_preload_begin,SP_NATIVE_POST_INIT_PRELOAD_BEGIN},
  {0x455cf1u,0x470750u,startup_stub_first_intro_owner,SP_FIRST_INTRO_OWNER},
  {0x4707beu,0x50b160u,startup_stub_bink_open_begin,SP_BINK_OPEN_BEGIN},
  {0x4707d8u,0x440920u,startup_stub_bink_open_success,SP_BINK_OPEN_SUCCESS},
  {0x50b71au,0x502990u,startup_stub_first_bink_decoded_before_flip,SP_FIRST_BINK_DECODED_BEFORE_FLIP},
};
/* Called after all permanent patches, on the synchronous DirectDraw startup
 * gate. Only patch exact original rel32 calls in the SHA-verified image.
 * An incompatible site is left untouched; no broad signature scanning. */
static void startup_profile_install(void) {
  unsigned i,installed=0;
  char line[192];
  if(!startup_profile_active)return;
  if(!debug_log_enabled || (uintptr_t)GetModuleHandleA(NULL)!=0x400000u) {
    startup_profile_active=0;
    return;
  }
  for(i=0;i<sizeof(startup_checkpoints)/sizeof(startup_checkpoints[0]);i++) {
    const StartupNativeCheckpoint *cp=&startup_checkpoints[i];
    BYTE *site=(BYTE*)cp->site, expected[5], replacement[5];
    uint32_t rel=(uint32_t)(cp->target-cp->site-5u);
    DWORD old,ignored;
    expected[0]=0xe8;memcpy(expected+1,&rel,4);
    if(memcmp(site,expected,5)!=0 || !VirtualProtect(site,5,PAGE_EXECUTE_READWRITE,&old)) {
      snprintf(line,sizeof(line),"STARTUP-PROFILE: skipped native checkpoint %s at %08lX",
        startup_phase_names[cp->event],(unsigned long)cp->site);
      log_line(line);
      continue;
    }
    rel=(uint32_t)((uintptr_t)cp->stub-cp->site-5u);
    replacement[0]=0xe8;memcpy(replacement+1,&rel,4);
    memcpy(site,replacement,5);
    FlushInstructionCache(GetCurrentProcess(),site,5);
    if(!VirtualProtect(site,5,old,&ignored))
      log_line("STARTUP-PROFILE: WARNING native checkpoint protection restore failed");
    ++installed;
  }
  snprintf(line,sizeof(line),"STARTUP-PROFILE: enabled checkpoints=%u/%u (read-only timestamps; no delay)",installed,
    (unsigned)(sizeof(startup_checkpoints)/sizeof(startup_checkpoints[0])));
  log_line(line);
}
#else
static void startup_profile_install(void) {}
#endif
