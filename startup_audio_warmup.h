/* Candidate native-Windows startup optimization (independent of Log): prime the default DirectSound endpoint
 * with a private, zero-filled PCM secondary buffer. Never touch the game's
 * DirectSound objects, primary gain, video clock, or audio data. The game
 * thread never waits for the worker. Failure leaves native playback intact.
 * The worker owns its own DS interfaces and a duplicate stop-event handle.
 * Conditional timings are published individually with an interlocked store;
 * they can be sampled while an OS call is still in progress. */
#include <dsound.h>

enum StartupWarmupPhase {
  SW_THREAD, SW_CREATE_BEGIN, SW_CREATE_END, SW_COOP_END,
  SW_BUFFER_END, SW_LOCK_END, SW_UNLOCK_END, SW_PLAY_BEGIN,
  SW_PLAY_END, SW_STOP_END, SW_CLEANUP_END, SW_COUNT
};
static const char *const startup_warmup_names[SW_COUNT]={
  "thread_enter","create_begin","create_end","coop_end","buffer_end",
  "lock_end","unlock_end","play_begin","play_end","stop_end","cleanup_end"
};
struct StartupWarmupSample {
  LARGE_INTEGER tick;
  HRESULT hr;
  volatile LONG ready;
};
static struct StartupWarmupSample startup_warmup_samples[SW_COUNT];
static HANDLE startup_warmup_signal;
static int startup_warmup_requested=0, startup_warmup_started=0;
static int startup_warmup_reported=0,startup_warmup_cleanup_reported=0;
static LARGE_INTEGER startup_warmup_origin,startup_warmup_frequency;
static DWORD startup_warmup_error=0;
static const char *startup_warmup_reason="off";
struct StartupWarmupContext { HANDLE stop; HMODULE self; };
static struct StartupWarmupContext startup_warmup_context;
typedef HRESULT (WINAPI *StartupWarmupDSCreate)(LPCGUID,LPDIRECTSOUND*,LPUNKNOWN);

static void startup_warmup_sample(unsigned phase,HRESULT hr) {
  struct StartupWarmupSample *s=&startup_warmup_samples[phase];
  s->hr=hr;
  if(QueryPerformanceCounter(&s->tick))InterlockedExchange(&s->ready,1);
}

static DWORD WINAPI startup_warmup_worker(LPVOID arg) {
  const struct StartupWarmupContext *ctx=(const struct StartupWarmupContext*)arg;
  HANDLE stop=ctx->stop;
  HMODULE self=ctx->self,dsmod=GetModuleHandleA("dsound.dll");
  StartupWarmupDSCreate create=NULL;
  LPDIRECTSOUND ds=NULL;
  LPDIRECTSOUNDBUFFER buffer=NULL;
  WAVEFORMATEX fmt={0};
  DSBUFFERDESC desc={0};
  void *a=NULL,*b=NULL;
  DWORD na=0,nb=0;
  HRESULT hr=E_FAIL;
  int playing=0;
  startup_warmup_sample(SW_THREAD,0);
  if(dsmod)create=(StartupWarmupDSCreate)(uintptr_t)GetProcAddress(dsmod,"DirectSoundCreate");
  if(!create || WaitForSingleObject(stop,0)!=WAIT_TIMEOUT)goto done;
  startup_warmup_sample(SW_CREATE_BEGIN,0);
  hr=create(NULL,&ds,NULL);
  startup_warmup_sample(SW_CREATE_END,hr);
  if(hr!=DS_OK || !ds || WaitForSingleObject(stop,0)!=WAIT_TIMEOUT)goto done;
  /* NORMAL only; this private object never acquires exclusive ownership. */
  hr=ds->lpVtbl->SetCooperativeLevel(ds,GetDesktopWindow(),DSSCL_NORMAL);
  startup_warmup_sample(SW_COOP_END,hr);
  if(hr!=DS_OK || WaitForSingleObject(stop,0)!=WAIT_TIMEOUT)goto done;

  fmt.wFormatTag=WAVE_FORMAT_PCM;fmt.nChannels=2;fmt.nSamplesPerSec=44100;
  fmt.wBitsPerSample=16;fmt.nBlockAlign=4;fmt.nAvgBytesPerSec=176400;
  desc.dwSize=sizeof(desc);
  desc.dwFlags=DSBCAPS_LOCSOFTWARE|DSBCAPS_GLOBALFOCUS|DSBCAPS_GETCURRENTPOSITION2;
  desc.dwBufferBytes=17640; /* 100 ms of signed 16-bit stereo silence */
  desc.lpwfxFormat=&fmt;
  hr=ds->lpVtbl->CreateSoundBuffer(ds,&desc,&buffer,NULL);
  startup_warmup_sample(SW_BUFFER_END,hr);
  if(hr!=DS_OK || !buffer || WaitForSingleObject(stop,0)!=WAIT_TIMEOUT)goto done;
  hr=buffer->lpVtbl->Lock(buffer,0,desc.dwBufferBytes,&a,&na,&b,&nb,0);
  startup_warmup_sample(SW_LOCK_END,hr);
  if(hr!=DS_OK)goto done;
  /* Never play a buffer unless every byte was explicitly zeroed. */
  if(na<=desc.dwBufferBytes && nb==desc.dwBufferBytes-na &&
     (!na || a) && (!nb || b)) {
    if(na)memset(a,0,na);
    if(nb)memset(b,0,nb);
    hr=buffer->lpVtbl->Unlock(buffer,a,na,b,nb);
  } else {
    buffer->lpVtbl->Unlock(buffer,a,na,b,nb);
    hr=E_UNEXPECTED;
  }
  startup_warmup_sample(SW_UNLOCK_END,hr);
  if(hr!=DS_OK || WaitForSingleObject(stop,0)!=WAIT_TIMEOUT)goto done;
  startup_warmup_sample(SW_PLAY_BEGIN,0);
  hr=buffer->lpVtbl->Play(buffer,0,0,DSBPLAY_LOOPING);
  startup_warmup_sample(SW_PLAY_END,hr);
  if(hr==DS_OK) {
    playing=1;
    /* Keep the endpoint warm until the real movie presents, or at most
     * five seconds after this call returns. No polling or game-thread wait. */
    WaitForSingleObject(stop,5000);
  }
done:
  if(buffer) {
    if(playing) {
      HRESULT stop_hr=buffer->lpVtbl->Stop(buffer);
      startup_warmup_sample(SW_STOP_END,stop_hr);
    }
    buffer->lpVtbl->Release(buffer);
  }
  if(ds)ds->lpVtbl->Release(ds);
  startup_warmup_sample(SW_CLEANUP_END,hr);
  CloseHandle(stop);
  FreeLibraryAndExitThread(self,0);
  return 0;
}

static void startup_warmup_begin(void) {
  char opt[3]={0};
  DWORD last=GetLastError(),opt_len;
  HANDLE thread=NULL,worker_stop=NULL;
  HMODULE self=NULL,ntdll;
  /* Candidate build default ON, but an explicit 0 or invalid value
   * disables the experiment. No INI migration or diagnostic dependency. */
  opt_len=GetEnvironmentVariableA("SPIDERMAN2K1FIX_STARTUP_AUDIO_WARMUP",opt,sizeof(opt));
  if(opt_len && (opt_len!=1 || opt[0]!='1'))goto out;
  startup_warmup_requested=1;
  ntdll=GetModuleHandleA("ntdll.dll");
  if(ntdll && GetProcAddress(ntdll,"wine_get_version")) {
    startup_warmup_reason="native-windows-only";
    goto out;
  }
  if(!QueryPerformanceFrequency(&startup_warmup_frequency) ||
     startup_warmup_frequency.QuadPart<=0 || !QueryPerformanceCounter(&startup_warmup_origin)) {
    startup_warmup_reason="clock-unavailable";
    goto out;
  }
  startup_warmup_reason="module-reference-failed";
  if(!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
       (LPCSTR)(uintptr_t)startup_warmup_worker,&self))goto fail;
  startup_warmup_reason="event-failed";
  startup_warmup_signal=CreateEventA(NULL,TRUE,FALSE,NULL);
  if(!startup_warmup_signal)goto fail;
  startup_warmup_reason="duplicate-failed";
  if(!DuplicateHandle(GetCurrentProcess(),startup_warmup_signal,GetCurrentProcess(),&worker_stop,0,FALSE,DUPLICATE_SAME_ACCESS))goto fail;
  startup_warmup_context.stop=worker_stop;
  startup_warmup_context.self=self;
  startup_warmup_reason="thread-failed";
  thread=CreateThread(NULL,0,startup_warmup_worker,&startup_warmup_context,0,NULL);
  if(!thread)goto fail;
  startup_warmup_started=1;
  startup_warmup_reason="worker-launched";
  CloseHandle(thread);
  goto out;
fail:
  startup_warmup_error=GetLastError();
  if(worker_stop)CloseHandle(worker_stop);
  if(startup_warmup_signal)CloseHandle(startup_warmup_signal);
  startup_warmup_signal=NULL;
  if(self)FreeLibrary(self);
out:
  SetLastError(last);
}

/* Use the profiler clock if active/previously recorded, otherwise the
 * local warmup-request clock. Published samples are immutable. */
static int startup_warmup_log_sample(unsigned i) {
  char line[256];
  struct StartupWarmupSample *s=&startup_warmup_samples[i];
  int observed=InterlockedCompareExchange(&s->ready,0,0)!=0;
  if(observed) {
    LONGLONG origin=startup_warmup_origin.QuadPart;
    LONGLONG freq=startup_warmup_frequency.QuadPart;
    if(startup_profile_seen[SP_CORE_ENTRY] && startup_profile_frequency.QuadPart>0) {
      origin=startup_profile_ticks[SP_CORE_ENTRY].QuadPart;
      freq=startup_profile_frequency.QuadPart;
    }
    snprintf(line,sizeof(line),"STARTUP-WARMUP: phase=%s t_ms=%.3f hr=%08lX",
      startup_warmup_names[i],1000.0*(double)(s->tick.QuadPart-origin)/(double)freq,
      (unsigned long)(uint32_t)s->hr);
  } else {
    snprintf(line,sizeof(line),"STARTUP-WARMUP: phase=%s not_observed_at_report",startup_warmup_names[i]);
  }
  log_line(line);
  return observed;
}

/* Call only after a successful actual primary presentation, not before.
 * Never join or call an audio API here. Separate worker handle/module
 * reference stay valid even if the driver is still inside Play/Stop.
 * This path is independent of Log and the optional Bink instrumentation. */
static void startup_warmup_presented(void) {
  unsigned i;
  char line[256];
  DWORD last;
  if(!startup_warmup_requested || startup_warmup_reported)return;
  startup_warmup_reported=1;
  last=GetLastError();
  if(startup_warmup_signal) {
    SetEvent(startup_warmup_signal);
    CloseHandle(startup_warmup_signal);
    startup_warmup_signal=NULL;
  }
  if(debug_log_enabled) {
    snprintf(line,sizeof(line),"STARTUP-WARMUP: requested=1 started=%d reason=%s winerr=%lu [separate silent DS buffer; no main-thread wait] clock=%s",
      startup_warmup_started,startup_warmup_reason,(unsigned long)startup_warmup_error,
      startup_profile_seen[SP_CORE_ENTRY]?"core-entry":"warmup-request");
    log_line(line);
    if(startup_warmup_started) {
      for(i=0;i<SW_CLEANUP_END;++i)startup_warmup_log_sample(i);
      if(startup_warmup_log_sample(SW_CLEANUP_END)) {
        startup_warmup_cleanup_reported=1;
        log_line("STARTUP-WARMUP: private DirectSound interfaces released");
      }
    }
  }
  SetLastError(last);
}

/* If cleanup is not yet complete at first presentation, report it once
 * on a later game-frame boundary. Never touch the worker's interfaces. */
static void startup_warmup_poll_cleanup(void) {
  DWORD last;
  if(!debug_log_enabled || !startup_warmup_started ||
     !startup_warmup_reported || startup_warmup_cleanup_reported ||
     !InterlockedCompareExchange(&startup_warmup_samples[SW_CLEANUP_END].ready,0,0))return;
  last=GetLastError();
  startup_warmup_cleanup_reported=1;
  startup_warmup_log_sample(SW_STOP_END);
  startup_warmup_log_sample(SW_CLEANUP_END);
  log_line("STARTUP-WARMUP: private DirectSound interfaces released");
  SetLastError(last);
}
