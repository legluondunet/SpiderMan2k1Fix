/* Opt-in diagnostics for the supplied July 2001 Bink PE32 edition.
 * No global vtable changes, audio flags, playback changes or file writes.
 * Exact module-relative call-site signatures. Only measure the synchronous
 * game thread during its first BinkDoFrame, including nested callbacks.
 * Other calls always forward, including later movies and worker threads.
 */
enum StartupBinkPhase {
  SB_AUDIO_SERVICE, SB_AUDIO_MUTEX, SB_AUDIO_DECODE, SB_VIDEO_DECODE,
  SB_AUDIO_LOCK_CB, SB_AUDIO_UNLOCK_CB, SB_SECONDARY_PLAY, SB_COUNT
};
static const char *const startup_bink_names[SB_COUNT]={
  "audio_service","audio_mutex_wait","audio_decode","video_decode",
  "audio_lock_callback","audio_unlock_callback","secondary_play"
};
struct StartupBinkMeasure {
  unsigned calls;
  LONGLONG total,max;
};
static struct StartupBinkMeasure startup_bink_measures[SB_COUNT];
static uintptr_t startup_bink_base=0;
static unsigned startup_bink_installed=0;
static HRESULT startup_bink_play_hr=0;
static int startup_bink_begin(LARGE_INTEGER *start) {
  DWORD last;
  int ok;
  if(!startup_profile_active || !startup_profile_seen[SP_BINK_FIRST_DO_FRAME_CALL] ||
     startup_profile_seen[SP_BINK_FIRST_DO_FRAME_RETURN]) return 0;
  last=GetLastError();
  ok=GetCurrentThreadId()==startup_profile_thread && QueryPerformanceCounter(start);
  SetLastError(last);
  return ok;
}
static void startup_bink_end(unsigned phase,int timed,const LARGE_INTEGER *start) {
  LARGE_INTEGER end;
  DWORD last;
  if(!timed)return;
  last=GetLastError();
  if(QueryPerformanceCounter(&end) && end.QuadPart>=start->QuadPart) {
    LONGLONG delta=end.QuadPart-start->QuadPart;
    struct StartupBinkMeasure *m=&startup_bink_measures[phase];
    ++m->calls;
    m->total+=delta;
    if(delta>m->max)m->max=delta;
  }
  SetLastError(last);
}
#define SB_WRAPPER __attribute__((noinline,force_align_arg_pointer)) WINAPI
static DWORD SB_WRAPPER startup_bink_audio_service(void *b) {
  typedef DWORD (WINAPI *Fn)(void *);
  LARGE_INTEGER t;int timed=startup_bink_begin(&t);
  DWORD r=((Fn)(startup_bink_base+0x5020u))(b);
  startup_bink_end(SB_AUDIO_SERVICE,timed,&t);
  return r;
}
static DWORD SB_WRAPPER startup_bink_audio_mutex(void *a,void *b) {
  typedef DWORD (WINAPI *Fn)(void *,void *);
  LARGE_INTEGER t;int timed=startup_bink_begin(&t);
  DWORD r=((Fn)(startup_bink_base+0x1dfb0u))(a,b);
  startup_bink_end(SB_AUDIO_MUTEX,timed,&t);
  return r;
}
static DWORD SB_WRAPPER startup_bink_audio_decode(DWORD a,DWORD b,DWORD c,DWORD d,DWORD e) {
  typedef DWORD (WINAPI *Fn)(DWORD,DWORD,DWORD,DWORD,DWORD);
  LARGE_INTEGER t;int timed=startup_bink_begin(&t);
  DWORD r=((Fn)(startup_bink_base+0x1d320u))(a,b,c,d,e);
  startup_bink_end(SB_AUDIO_DECODE,timed,&t);
  return r;
}
static DWORD SB_WRAPPER startup_bink_video_decode(DWORD a,DWORD b,DWORD c,DWORD d,DWORD e,DWORD f,DWORD g,
                                                  DWORD h,DWORD i,DWORD j,DWORD k,DWORD l,DWORD m,DWORD n) {
  typedef DWORD (WINAPI *Fn)(DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD);
  LARGE_INTEGER t;int timed=startup_bink_begin(&t);
  DWORD r=((Fn)(startup_bink_base+0x9670u))(a,b,c,d,e,f,g,h,i,j,k,l,m,n);
  startup_bink_end(SB_VIDEO_DECODE,timed,&t);
  return r;
}
/* Both callbacks are called with the embedded Bink sound object as their
 * first argument. The function pointers are stored at offsets 4 and 8. */
static DWORD SB_WRAPPER startup_bink_audio_lock(void **sound,void *a,void *b) {
  typedef DWORD (WINAPI *Fn)(void **,void *,void *);
  LARGE_INTEGER t;int timed=startup_bink_begin(&t);
  DWORD r=((Fn)sound[1])(sound,a,b);
  startup_bink_end(SB_AUDIO_LOCK_CB,timed,&t);
  return r;
}
static DWORD SB_WRAPPER startup_bink_audio_unlock(void **sound,DWORD count) {
  typedef DWORD (WINAPI *Fn)(void **,DWORD);
  LARGE_INTEGER t;int timed=startup_bink_begin(&t);
  DWORD r=((Fn)sound[2])(sound,count);
  startup_bink_end(SB_AUDIO_UNLOCK_CB,timed,&t);
  return r;
}
/* Exact original secondary-buffer Play arguments and actual COM slot. */
static HRESULT SB_WRAPPER startup_bink_secondary_play(void *buffer,DWORD a,DWORD b,DWORD flags) {
  typedef HRESULT (WINAPI *Fn)(void *,DWORD,DWORD,DWORD);
  LARGE_INTEGER t;int timed=startup_bink_begin(&t);
  HRESULT r=((Fn)(*(void ***)buffer)[12])(buffer,a,b,flags);
  if(timed)startup_bink_play_hr=r;
  startup_bink_end(SB_SECONDARY_PLAY,timed,&t);
  return r;
}
#undef SB_WRAPPER
typedef struct StartupBinkSite {
  unsigned rva,len,prefix_len;
  const char *name;
  uintptr_t wrapper;
  BYTE expected[12];
} StartupBinkSite;
static const StartupBinkSite startup_bink_sites[]={
  {0x5f6eu,5,0,"audio_service_before_decode",(uintptr_t)startup_bink_audio_service,{0xe8,0xad,0xf0,0xff,0xff}},
  {0x5ff2u,5,0,"audio_mutex_wait",(uintptr_t)startup_bink_audio_mutex,{0xe8,0xb9,0x7f,0x01,0x00}},
  {0x602du,5,0,"audio_decode",(uintptr_t)startup_bink_audio_decode,{0xe8,0xee,0x72,0x01,0x00}},
  {0x6240u,5,0,"video_decode",(uintptr_t)startup_bink_video_decode,{0xe8,0x2b,0x34,0x00,0x00}},
  {0x625au,5,0,"audio_service_after_decode",(uintptr_t)startup_bink_audio_service,{0xe8,0xc1,0xed,0xff,0xff}},
  {0x5098u,6,0,"audio_lock_callback",(uintptr_t)startup_bink_audio_lock,{0xff,0x95,0xd4,0x02,0x00,0x00}},
  {0x51fcu,6,0,"audio_unlock_callback",(uintptr_t)startup_bink_audio_unlock,{0xff,0x95,0xd8,0x02,0x00,0x00}},
  /* mov ecx,[eax] removed; retain push 1,0,0,eax, then CALL wrapper.
   * The original CMP EAX,DSERR_BUFFERLOST and all recovery remain intact. */
  {0x8be5u,12,7,"secondary_play",(uintptr_t)startup_bink_secondary_play,
    {0x8b,0x08,0x6a,0x01,0x6a,0x00,0x6a,0x00,0x50,0xff,0x51,0x30}},
};
static uint32_t startup_bink_u32(const BYTE *ptr) {
  uint32_t v;memcpy(&v,ptr,4);return v;
}
static unsigned startup_bink_u16(const BYTE *ptr) {
  return (unsigned)ptr[0]|((unsigned)ptr[1]<<8);
}
static void startup_bink_install(void) {
  char opt[3]={0},line[160];
  HMODULE mod;
  const BYTE *base,*pe;
  unsigned i,offset;
  if(GetEnvironmentVariableA("SPIDERMAN2K1FIX_BINK_PROFILE",opt,sizeof(opt))!=1 || opt[0]!='1')return;
  mod=GetModuleHandleA("binkw32.dll");base=(const BYTE *)mod;
  if(!base || startup_bink_u16(base)!=0x5a4d || (offset=startup_bink_u32(base+0x3c))<0x40 || offset>0x800)goto unsupported;
  pe=base+offset;
  if(startup_bink_u32(pe)!=0x4550 || startup_bink_u16(pe+4)!=0x14c ||
     startup_bink_u32(pe+8)!=0x3b4dc882u || startup_bink_u16(pe+24)!=0x10b ||
     startup_bink_u32(pe+24+56)!=0x5b000u ||
     (uintptr_t)GetProcAddress(mod,"_BinkDoFrame@4")!=(uintptr_t)base+0x5dc0u)goto unsupported;
  for(i=0;i<sizeof(startup_bink_sites)/sizeof(startup_bink_sites[0]);i++){
    const StartupBinkSite *s=&startup_bink_sites[i];
    if(memcmp(base+s->rva,s->expected,s->len)!=0)goto unsupported;
  }
  startup_bink_base=(uintptr_t)base;
  for(i=0;i<sizeof(startup_bink_sites)/sizeof(startup_bink_sites[0]);i++){
    const StartupBinkSite *s=&startup_bink_sites[i];
    BYTE *site=(BYTE *)(startup_bink_base+s->rva),patch[12];
    DWORD old,ignored;
    unsigned j;
    uint32_t rel;
    for(j=0;j<s->len;j++)patch[j]=0x90;
    if(s->prefix_len)memcpy(patch,s->expected+2,s->prefix_len);
    patch[s->prefix_len]=0xe8;
    rel=(uint32_t)(s->wrapper-(uintptr_t)site-s->prefix_len-5u);
    memcpy(patch+s->prefix_len+1,&rel,4);
    if(!VirtualProtect(site,s->len,PAGE_EXECUTE_READWRITE,&old)) {
      snprintf(line,sizeof(line),"STARTUP-BINK: could not install %s",s->name);log_line(line);continue;
    }
    memcpy(site,patch,s->len);
    FlushInstructionCache(GetCurrentProcess(),site,s->len);
    if(!VirtualProtect(site,s->len,old,&ignored))log_line("STARTUP-BINK: WARNING protection restore failed");
    ++startup_bink_installed;
  }
  snprintf(line,sizeof(line),"STARTUP-BINK: edition timestamp=3B4DC882 checkpoints=%u/%u (first DoFrame game thread; nested inclusive timings)",
    startup_bink_installed,(unsigned)(sizeof(startup_bink_sites)/sizeof(startup_bink_sites[0])));
  log_line(line);
  return;
unsupported:
  log_line("STARTUP-BINK: unsupported Bink image/signatures; no instrumentation installed");
}
static void startup_bink_report(void) {
  unsigned i;
  char line[192];
  if(!startup_bink_installed || startup_profile_frequency.QuadPart<=0)return;
  for(i=0;i<SB_COUNT;i++){
    const struct StartupBinkMeasure *m=&startup_bink_measures[i];
    double k=1000.0/(double)startup_profile_frequency.QuadPart;
    snprintf(line,sizeof(line),"STARTUP-BINK: phase=%s calls=%u total_ms=%.3f max_ms=%.3f%s",
      startup_bink_names[i],m->calls,(double)m->total*k,(double)m->max*k,
      m->calls?"":" (not observed on game thread)");
    log_line(line);
  }
  if(startup_bink_measures[SB_SECONDARY_PLAY].calls){
    snprintf(line,sizeof(line),"STARTUP-BINK: secondary_play_last_hr=%08lX",(unsigned long)(uint32_t)startup_bink_play_hr);
    log_line(line);
  }
}
