#ifndef SPIDER_NATIVE_RUMBLE_TRACE_H
#define SPIDER_NATIVE_RUMBLE_TRACE_H
/*
 * Native event output bridge and optional diagnostics. Observe the retail event dispatcher before the original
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
static unsigned spider_rumble_request_generation;
static int spider_rumble_damage_enabled;
static unsigned spider_rumble_damage_lines;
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
  if((a&255u)==0u) {
    ++spider_rumble_request_generation;
    if(spider_rumble_bridge_active && SpiderCfg_VibrationsEnabled())SpiderSDL3Probe_RumbleEvent(1);
  }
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
  /* Retail adapter always returns zero. Suppress only hardware start when OFF;
   * native request scheduling and all native stop calls remain untouched. */
  unsigned result=SpiderCfg_VibrationsEnabled()?
    ((unsigned (__cdecl *)(unsigned,const BYTE *))(uintptr_t)0x505970u)(controller,data):0u;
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
/* Authenticated player vtable+0x0C -> damage receiver 0x4BD890.
 * The native receiver applies damage to signed 16-bit health at +0xE2
 * (or to the protective field at +0x5EC). Read before and after the
 * original method; never write game health, shield, or timer state. */
#define SPIDER_DAMAGE_SLOT 0x53c470u
#define SPIDER_DAMAGE_TARGET 0x4bd890u
#define SPIDER_DAMAGE_VTABLE 0x53c464u
#define SPIDER_DAMAGE_PLAYER 0x6a9038u
#if defined(__i386__)
#define SPIDER_DAMAGE_THISCALL __attribute__((thiscall))
#else
#define SPIDER_DAMAGE_THISCALL
#endif
typedef int (SPIDER_DAMAGE_THISCALL *SpiderDamageReceiver)(void *,const void *);
static int spider_damage_health(void *self,int *health) {
  MEMORY_BASIC_INFORMATION mbi;
  uintptr_t ptr=(uintptr_t)self,base;
  int16_t value;
  if(!self || *(void *const volatile *)(uintptr_t)SPIDER_DAMAGE_PLAYER!=self ||
     ptr>UINTPTR_MAX-0xe4u ||
     VirtualQuery(self,&mbi,sizeof(mbi))!=sizeof(mbi) ||
     mbi.State!=MEM_COMMIT ||
     (mbi.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return 0;
  base=(uintptr_t)mbi.BaseAddress;
  if(ptr<base || ptr-base>=mbi.RegionSize ||
     mbi.RegionSize-(ptr-base)<0xe4u ||
     *(const volatile DWORD *)self!=SPIDER_DAMAGE_VTABLE)return 0;
  memcpy(&value,(const BYTE *)self+0xe2u,sizeof(value));
  *health=value;
  return 1;
}
static int SPIDER_DAMAGE_THISCALL spider_damage_receiver(void *self,const void *message) {
  int before=0,after=0,valid,accepted,fallback=0;
  unsigned generation=spider_rumble_request_generation,native_requests;
  if(!SpiderCfg_VibrationsEnabled() && !spider_rumble_trace_requested)
    return ((SpiderDamageReceiver)(uintptr_t)SPIDER_DAMAGE_TARGET)(self,message);
  valid=spider_damage_health(self,&before);
  accepted=((SpiderDamageReceiver)(uintptr_t)SPIDER_DAMAGE_TARGET)(self,message);
  if(!valid || !spider_damage_health(self,&after))return accepted;
  native_requests=spider_rumble_request_generation-generation;
  if(accepted && before>0 && after<before && !native_requests &&
     spider_rumble_damage_enabled && SpiderCfg_VibrationsEnabled() && (spider_rumble_trace_state()&1u))
    fallback=SpiderSDL3Probe_RumbleDamage();
  if(spider_rumble_damage_lines<96u && (before!=after || accepted)) {
    char line[200];
    ++spider_rumble_damage_lines;
    snprintf(line,sizeof(line),
      "RUMBLE-DAMAGE: flip=%ld ticks=%lu accepted=%d health=%d->%d native-requests=%u fallback=%d",
      (long)spider_rumble_trace_flip,(unsigned long)spider_rumble_trace_ticks(),
      accepted,before,after,native_requests,fallback);
    log_line(line);
  }
  return accepted;
}
static void spider_rumble_damage_install(int bridge_requested) {
  DWORD old,ignored;
  int supplement=bridge_requested;
  if(!supplement && !spider_rumble_trace_requested)return;
  /* Known PE32 only. Guard both virtual method identity and the independent
   * class destructor entry. No trampoline or modification of the method. */
  if(sizeof(void*)!=4 ||
     *(const volatile DWORD *)(uintptr_t)SPIDER_DAMAGE_SLOT!=SPIDER_DAMAGE_TARGET ||
     *(const volatile DWORD *)(uintptr_t)SPIDER_DAMAGE_VTABLE!=0x4c9210u ||
     !VirtualProtect((void *)(uintptr_t)SPIDER_DAMAGE_SLOT,4,PAGE_READWRITE,&old)) {
    log_line("RUMBLE-DAMAGE: player damage vtable guard failed; unchanged");
    return;
  }
  *(void *volatile *)(uintptr_t)SPIDER_DAMAGE_SLOT=(void *)&spider_damage_receiver;
  if(!VirtualProtect((void *)(uintptr_t)SPIDER_DAMAGE_SLOT,4,old,&ignored))
    log_line("RUMBLE-DAMAGE: warning restoring vtable protection");
  spider_rumble_damage_enabled=supplement;
  log_line(supplement?
    "RUMBLE-DAMAGE: armed accepted health loss supplement, 180ms; native requests take priority":
    "RUMBLE-DAMAGE: armed read-only health loss observer");
}
#undef SPIDER_DAMAGE_THISCALL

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
  /* Always install the guarded bridge so the menu can enable it live.
   * The shared INI preference gates all output, independent of Debug Log. */
  bridge_requested=1;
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
  if(spider_rumble_trace_active)spider_rumble_damage_install(spider_rumble_bridge_active);
  if(spider_rumble_bridge_active)
    log_line("SDL3-RUMBLE: bridge armed; player-zero native requests/stops, 20% both motors, finite leases");
  log_line(spider_rumble_trace_active?
    "RUMBLE-TRACE: armed 18 requests, 8 cancels, 1 native start, 3 native stops; original calls retained; state bits: 1=event-gate 2=DI-FF-capable 4=DI-device 8=DI-effect":
    "RUMBLE-TRACE: writable preflight failed; no changes");
}
static void spider_rumble_trace_on_flip(LONG flip) {
  unsigned state;
  char line[160];
  if(!spider_rumble_trace_active)return;
  spider_rumble_trace_flip=flip;
  if(!spider_rumble_trace_requested)return;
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
  if(!(spider_rumble_trace_state()&1u))owner=0;
  SpiderSDL3Probe_RumbleOnFlip(owner,deadline>1u && now<=deadline);
}
#endif
