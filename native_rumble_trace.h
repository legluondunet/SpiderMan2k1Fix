#ifndef SPIDER_NATIVE_RUMBLE_TRACE_H
#define SPIDER_NATIVE_RUMBLE_TRACE_H
/*
 * Diagnostic and opt-in output bridge. Observe the retail event dispatcher before the original
 * DirectInput capability/ownership gates and the final native adapter after
 * those gates. Do not set native vibration flags, alter durations,
 * or introduce a second gamepad owner.
 * The caller has already authenticated the retail executable SHA-256.
 */
typedef enum { RUMBLE_REQUEST, RUMBLE_CANCEL, RUMBLE_NATIVE_START,
               RUMBLE_NATIVE_STOP } SpiderRumbleTraceKind;
typedef struct { DWORD site, target; SpiderRumbleTraceKind kind; } SpiderRumbleTraceCall;
static const SpiderRumbleTraceCall spider_rumble_calls[]={
  {0x425388u,0x4794d0u,RUMBLE_REQUEST},
  {0x45d13eu,0x4794d0u,RUMBLE_REQUEST},
  {0x45d161u,0x4794d0u,RUMBLE_REQUEST},
  {0x45d741u,0x4794d0u,RUMBLE_REQUEST},
  {0x45d764u,0x4794d0u,RUMBLE_REQUEST},
  {0x45da0du,0x4794d0u,RUMBLE_REQUEST},
  {0x45da30u,0x4794d0u,RUMBLE_REQUEST},
  {0x47e3b6u,0x4794d0u,RUMBLE_REQUEST},
  {0x47e3d9u,0x4794d0u,RUMBLE_REQUEST},
  {0x481032u,0x4794d0u,RUMBLE_REQUEST},
  {0x481055u,0x4794d0u,RUMBLE_REQUEST},
  {0x481179u,0x4794d0u,RUMBLE_REQUEST},
  {0x48119cu,0x4794d0u,RUMBLE_REQUEST},
  {0x4b154cu,0x4794d0u,RUMBLE_REQUEST},
  {0x4b15ffu,0x4794d0u,RUMBLE_REQUEST},
  {0x4c25a6u,0x4794d0u,RUMBLE_REQUEST},
  {0x4c61a8u,0x4794d0u,RUMBLE_REQUEST},
  {0x4c62ecu,0x4794d0u,RUMBLE_REQUEST},
  {0x4410f8u,0x479520u,RUMBLE_CANCEL},
  {0x4410ffu,0x479520u,RUMBLE_CANCEL},
  {0x443ad8u,0x479520u,RUMBLE_CANCEL},
  {0x443ae0u,0x479520u,RUMBLE_CANCEL},
  {0x47087au,0x479520u,RUMBLE_CANCEL},
  {0x470883u,0x479520u,RUMBLE_CANCEL},
  {0x47b792u,0x479520u,RUMBLE_CANCEL},
  {0x47b799u,0x479520u,RUMBLE_CANCEL},
  {0x47968cu,0x505970u,RUMBLE_NATIVE_START},
  {0x4795b9u,0x505990u,RUMBLE_NATIVE_STOP},
  {0x4796c0u,0x505990u,RUMBLE_NATIVE_STOP},
  {0x4796c8u,0x505990u,RUMBLE_NATIVE_STOP},
};
#define SPIDER_RUMBLE_CALL_COUNT (sizeof(spider_rumble_calls)/sizeof(spider_rumble_calls[0]))
static int spider_rumble_trace_active,spider_rumble_trace_requested;
static int spider_rumble_bridge_active;
static LONG spider_rumble_trace_flip;
static unsigned spider_rumble_trace_events,spider_rumble_trace_state_lines;
static unsigned spider_rumble_trace_previous=UINT_MAX;

static unsigned spider_rumble_trace_state(void) {
  /* Retail effect request gate, DI FF capability, native joystick and
   * native effect presence. Never dereference either DirectInput object. */
  return ((*(const volatile BYTE *)(uintptr_t)0x6828d3u)!=0u) |
    (((*(const volatile BYTE *)(uintptr_t)0x6b7928u)!=0u)<<1) |
    (((*(const volatile DWORD *)(uintptr_t)0x6b7a2cu)!=0u)<<2) |
    (((*(const volatile DWORD *)(uintptr_t)0x6b7a68u)!=0u)<<3);
}
static DWORD spider_rumble_trace_ticks(void) {
  return *(const volatile DWORD *)(uintptr_t)0x6b4ca0u;
}
static void spider_rumble_trace_event(const char *event,DWORD site,
    unsigned a,unsigned b,unsigned c,unsigned d,unsigned before,unsigned after) {
  char line[256];
  if(!spider_rumble_trace_requested || spider_rumble_trace_events>=160u)return;
  ++spider_rumble_trace_events;
  snprintf(line,sizeof(line),
    "RUMBLE-TRACE: %s site=%08lX flip=%ld ticks=%lu args=%u,%u,%u,%u state=0x%X->0x%X",
    event,(unsigned long)site,(long)spider_rumble_trace_flip,
    (unsigned long)spider_rumble_trace_ticks(),a,b,c,d,before,after);
  log_line(line);
  if(spider_rumble_trace_events==160u)
    log_line("RUMBLE-TRACE: event log budget exhausted");
}
static unsigned __cdecl spider_rumble_request(unsigned a,unsigned b,unsigned c,unsigned d) {
  unsigned before=spider_rumble_trace_state();
  unsigned result=((unsigned (__cdecl *)(unsigned,unsigned,unsigned,unsigned))(uintptr_t)0x4794d0u)(a,b,c,d);
  /* Use the native player-zero event itself, rather than depending on
   * whether a legacy DirectInput controller/port passes the lower adapter. */
  if(spider_rumble_bridge_active && (a&255u)==0u)
    SpiderSDL3Probe_RumbleEvent(1);
  spider_rumble_trace_event("request",(DWORD)(uintptr_t)__builtin_return_address(0)-5u,
    a&255u,b&65535u,c&255u,d&255u,before,spider_rumble_trace_state());
  return result;
}
static DWORD __cdecl spider_rumble_cancel(unsigned a) {
  unsigned before=spider_rumble_trace_state();
  DWORD result=((DWORD (__cdecl *)(unsigned))(uintptr_t)0x479520u)(a);
  if(spider_rumble_bridge_active && (a&255u)==0u)
    SpiderSDL3Probe_RumbleEvent(0);
  spider_rumble_trace_event("cancel",(DWORD)(uintptr_t)__builtin_return_address(0)-5u,
    a&255u,0,0,0,before,spider_rumble_trace_state());
  return result;
}
static unsigned __cdecl spider_rumble_native_start(unsigned controller,const BYTE *data) {
  unsigned before=spider_rumble_trace_state();
  /* At the verified caller, data always points to the native 5-byte request. */
  unsigned a=data[2],b=data[3],c=data[4];
  unsigned result=((unsigned (__cdecl *)(unsigned,const BYTE *))(uintptr_t)0x505970u)(controller,data);
  spider_rumble_trace_event("native-start",(DWORD)(uintptr_t)__builtin_return_address(0)-5u,
    controller,a,b,c,before,spider_rumble_trace_state());
  return result;
}
static unsigned __cdecl spider_rumble_native_stop(unsigned controller) {
  unsigned before=spider_rumble_trace_state();
  unsigned result=((unsigned (__cdecl *)(unsigned))(uintptr_t)0x505990u)(controller);
  if(spider_rumble_bridge_active && (controller==1u || controller==2u))
    SpiderSDL3Probe_RumbleEvent(0);
  spider_rumble_trace_event("native-stop",(DWORD)(uintptr_t)__builtin_return_address(0)-5u,
    controller,0,0,0,before,spider_rumble_trace_state());
  return result;
}
static uintptr_t spider_rumble_trace_hook(SpiderRumbleTraceKind kind) {
  switch(kind) {
    case RUMBLE_REQUEST:return (uintptr_t)&spider_rumble_request;
    case RUMBLE_CANCEL:return (uintptr_t)&spider_rumble_cancel;
    case RUMBLE_NATIVE_START:return (uintptr_t)&spider_rumble_native_start;
    case RUMBLE_NATIVE_STOP:return (uintptr_t)&spider_rumble_native_stop;
  }
  return 0;
}
static int spider_rumble_trace_signature(const BYTE *p,DWORD site,DWORD target) {
  DWORD displacement;
  memcpy(&displacement,p+1,sizeof(displacement));
  return p[0]==0xe8u && displacement==target-(site+5u);
}
/* All 30 call sites are preflighted before any write. Each page's original
 * protection is restored in reverse order, including shared pages. */
static void spider_rumble_trace_install(int debug_enabled) {
  char opt[3]={0};
  DWORD old[SPIDER_RUMBLE_CALL_COUNT],ignored;
  unsigned i,writable=0;
  int bridge_requested;
  spider_rumble_trace_requested=debug_enabled &&
     GetEnvironmentVariableA("SPIDERMAN2K1FIX_RUMBLE_TRACE",opt,sizeof(opt))==1 &&
     opt[0]=='1';
  opt[0]=0;
  bridge_requested=GetEnvironmentVariableA("SPIDERMAN2K1FIX_RUMBLE_BRIDGE",opt,sizeof(opt))==1 &&
     opt[0]=='1';
  if(!spider_rumble_trace_requested && !bridge_requested)return;
  if((uintptr_t)GetModuleHandleA(NULL)!=0x400000u)return;
  for(i=0;i<SPIDER_RUMBLE_CALL_COUNT;i++){
    const SpiderRumbleTraceCall *c=&spider_rumble_calls[i];
    if(!spider_rumble_trace_signature((const BYTE *)(uintptr_t)c->site,c->site,c->target)) {
      log_line("RUMBLE-TRACE: native call signature mismatch; no changes");
      return;
    }
  }
  for(i=0;i<SPIDER_RUMBLE_CALL_COUNT;i++){
    if(!VirtualProtect((void *)(uintptr_t)spider_rumble_calls[i].site,5,
                       PAGE_EXECUTE_READWRITE,&old[i]))break;
    ++writable;
  }
  if(writable==SPIDER_RUMBLE_CALL_COUNT) {
    for(i=0;i<SPIDER_RUMBLE_CALL_COUNT;i++){
      const SpiderRumbleTraceCall *c=&spider_rumble_calls[i];
      DWORD rel=(DWORD)(spider_rumble_trace_hook(c->kind)-(uintptr_t)(c->site+5u));
      memcpy((BYTE *)(uintptr_t)(c->site+1u),&rel,sizeof(rel));
      FlushInstructionCache(GetCurrentProcess(),(void *)(uintptr_t)c->site,5);
    }
    spider_rumble_trace_active=1;
    spider_rumble_bridge_active=bridge_requested;
  }
  while(writable) {
    --writable;
    if(!VirtualProtect((void *)(uintptr_t)spider_rumble_calls[writable].site,
                       5,old[writable],&ignored))
      log_line("RUMBLE-TRACE: warning restoring code-page protection");
  }
  if(spider_rumble_bridge_active)
    log_line("SDL3-RUMBLE: pilot armed; player-zero native requests/stops, 20% both motors, finite leases");
  log_line(spider_rumble_trace_active?
    "RUMBLE-TRACE: armed 18 requests, 8 cancels, 1 native start, 3 native stops; original calls retained; state bits: 1=event-gate 2=DI-FF-capable 4=DI-device 8=DI-effect":
    "RUMBLE-TRACE: writable preflight failed; no changes");
}
static void spider_rumble_trace_on_flip(LONG flip) {
  unsigned state;
  char line[160];
  if(!spider_rumble_trace_active || !spider_rumble_trace_requested)return;
  spider_rumble_trace_flip=flip;
  state=spider_rumble_trace_state();
  if(state==spider_rumble_trace_previous)return;
  spider_rumble_trace_previous=state;
  if(spider_rumble_trace_state_lines++>=32u)return;
  snprintf(line,sizeof(line),"RUMBLE-TRACE: state flip=%ld ticks=%lu flags=0x%X",
     (long)flip,(unsigned long)spider_rumble_trace_ticks(),state);
  log_line(line);
}
/* Player-zero deadline is read, never rewritten. The native stop routine
 * expires on now>deadline; finite SDL leases bound stalls/focus transitions. */
static void spider_rumble_bridge_on_flip(uint32_t owner) {
  DWORD deadline,now;
  if(!spider_rumble_bridge_active)return;
  deadline=*(const volatile DWORD *)(uintptr_t)0x6612b0u;
  now=spider_rumble_trace_ticks();
  SpiderSDL3Probe_RumbleOnFlip(owner,deadline>1u && now<=deadline &&
                              (spider_rumble_trace_state()&1u)!=0u);
}
#endif
