/*
 * DirectSound-native optional Heli1 declick and read-only audio trace.
 *
 * Valid ONLY for the already SHA256-checked supported SpideyPC.exe.
 * The single original x86 CALL at 0x00472870 points to native
 * DXSOUND_Play (0x00504230): E8 BB 19 09 00. We change its rel32
 * destination, and pass ALL calls through to the original function.
 * Optional allocator-only Stop CALL observers forward the original Stop.
 * No global Stop/IsPlaying API hooks, SDL3, or rewritten game WAV files.
 *
 * Optional bounded PLAY-TRACE is read-only. It measures the existing
 * DirectSound secondary voice before and after native Play to investigate
 * short residual noises. It never changes the DS play cursor or voice.
 */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <mmsystem.h>
#include <dsound.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "pkr_audio_index.h"
#include "pkr_audio_play_hook.h"

#define GAME_BASE ((uintptr_t)0x00400000u)
#define VOICE_TABLE ((BYTE*)(uintptr_t)0x006BBD50u)
#define VOICE_STRIDE 12u
#define ORIGINAL_CALL ((BYTE*)(uintptr_t)0x00472870u)
#define NATIVE_PLAY ((void (__cdecl *)(int,int))(uintptr_t)0x00504230u)
#define MAX_PLAY_TRACE 256u
#define MAX_RECYCLE_TRACE 512u
#define SFX_ENTRIES ((const BYTE*)(uintptr_t)0x00618730u)
#define SFX_STRIDE 40u
#define NATIVE_STOP ((void (__cdecl *)(int))(uintptr_t)0x005042A0u)
static const BYTE expected_call[5]={0xE8,0xBB,0x19,0x09,0x00};
static void (*diag)(const char *)=NULL;
static int installed=0,trace_enabled=0;
static unsigned trace_count=0,recycle_count=0;
static unsigned last_play_seq[32];
static DWORD last_play_tick[32];
static IDirectSoundBuffer *last_play_buffer[32];
static DWORD slot_code(int slot){
  DWORD code=0;
  if(slot>=1&&slot<32)memcpy(&code,SFX_ENTRIES+(unsigned)slot*SFX_STRIDE+0x24u,4u);
  return code;
}

/* Snapshot only: no Stop, Lock, SetCurrentPosition, Play, or changes to
 * existing game state. Each original Play gets at most one before/after
 * pair; max 256 pairs per process, even when effects are spammed. */
static void trace_voice(unsigned n,const char *phase,int slot,int looping,
                        int repaired,IDirectSoundBuffer *buf){
  DWORD play=0xFFFFFFFFu,write=0xFFFFFFFFu,status=0xFFFFFFFFu,got=0;
  DSBCAPS caps;
  WAVEFORMATEX fmt;
  HRESULT hr_caps=E_POINTER,hr_fmt=E_POINTER;
  HRESULT hr_status=E_POINTER,hr_pos=E_POINTER;
  HRESULT hr_volume=E_POINTER,hr_pan=E_POINTER;
  LONG volume=0,pan=0;
  char line[520];
  memset(&caps,0,sizeof(caps));caps.dwSize=sizeof(caps);
  memset(&fmt,0,sizeof(fmt));
  if(buf){
    hr_caps=IDirectSoundBuffer_GetCaps(buf,&caps);
    hr_fmt=IDirectSoundBuffer_GetFormat(buf,&fmt,sizeof(fmt),&got);
    hr_status=IDirectSoundBuffer_GetStatus(buf,&status);
    hr_pos=IDirectSoundBuffer_GetCurrentPosition(buf,&play,&write);
    hr_volume=IDirectSoundBuffer_GetVolume(buf,&volume);
    hr_pan=IDirectSoundBuffer_GetPan(buf,&pan);
  }
  if(diag){
    snprintf(line,sizeof(line),
      "PKR-AUDIO: PLAY-TRACE n=%u phase=%s ms=%lu slot=%d loop=%d repaired=%d buf=%p bytes=%lu hz=%lu status=0x%08lX play=%lu write=%lu caps_hr=0x%08lX fmt_hr=0x%08lX status_hr=0x%08lX pos_hr=0x%08lX volume_mB=%ld pan=%ld volume_hr=0x%08lX pan_hr=0x%08lX code=0x%08lX",
      n,phase,(unsigned long)GetTickCount(),slot,!!looping,repaired,
      (void*)buf,
      (unsigned long)(SUCCEEDED(hr_caps)?caps.dwBufferBytes:0u),
      (unsigned long)(SUCCEEDED(hr_fmt) && got>=16u?fmt.nSamplesPerSec:0u),
      (unsigned long)status,(unsigned long)play,(unsigned long)write,
      (unsigned long)(DWORD)hr_caps,(unsigned long)(DWORD)hr_fmt,
      (unsigned long)(DWORD)hr_status,(unsigned long)(DWORD)hr_pos,
      (long)volume,(long)pan,(unsigned long)(DWORD)hr_volume,(unsigned long)(DWORD)hr_pan,(unsigned long)slot_code(slot));
    diag(line);
  }
}
static IDirectSoundBuffer *slot_buffer(int slot){
  const BYTE *entry;
  if(slot<0||slot>=32)return NULL;
  entry=VOICE_TABLE+(unsigned)slot*VOICE_STRIDE;
  return *(IDirectSoundBuffer *const*)entry;
}
/* Observe ONLY the two allocator recycle branches, immediately before
 * their original native Stop. The caller still executes Close and Free.
 * Do not change DXSOUND_IsPlaying or allocation/priority policy. */
static void __cdecl native_allocator_stop_trace(int slot){
  if(trace_enabled && diag && recycle_count<MAX_RECYCLE_TRACE && slot>=1 && slot<32){
    IDirectSoundBuffer *buf=slot_buffer(slot);
    DWORD status=0,play=0,write=0,freq=0,now=GetTickCount();
    LONG volume=0;
    DSBCAPS caps;
    HRESULT hs=E_POINTER,hp=E_POINTER,hc=E_POINTER,hf=E_POINTER,hv=E_POINTER;
    unsigned previous=0;
    DWORD age=0;
    const BYTE *entry=SFX_ENTRIES+(unsigned)slot*SFX_STRIDE;
    char line[480];
    memset(&caps,0,sizeof(caps));caps.dwSize=sizeof(caps);
    if(buf){
      hs=IDirectSoundBuffer_GetStatus(buf,&status);
      hp=IDirectSoundBuffer_GetCurrentPosition(buf,&play,&write);
      hc=IDirectSoundBuffer_GetCaps(buf,&caps);
      hf=IDirectSoundBuffer_GetFrequency(buf,&freq);
      hv=IDirectSoundBuffer_GetVolume(buf,&volume);
      if(last_play_buffer[slot]==buf && last_play_seq[slot]){
        previous=last_play_seq[slot];
        age=now-last_play_tick[slot];
      }
    }
    snprintf(line,sizeof(line),
      "PKR-AUDIO: RECYCLE n=%u ms=%lu slot=%d code=0x%08lX allocated=%u loopflag=%u status=0x%08lX playing=%d looping=%d play=%lu bytes=%lu hz=%lu volume_mB=%ld last_play_n=%u age_ms=%lu status_hr=0x%08lX pos_hr=0x%08lX caps_hr=0x%08lX freq_hr=0x%08lX volume_hr=0x%08lX",
      ++recycle_count,(unsigned long)now,slot,(unsigned long)slot_code(slot),
      (unsigned)entry[0x1a],(unsigned)entry[0x1b],(unsigned long)status,
      SUCCEEDED(hs)?!!(status&DSBSTATUS_PLAYING):-1,
      SUCCEEDED(hs)?!!(status&DSBSTATUS_LOOPING):-1,
      (unsigned long)play,(unsigned long)caps.dwBufferBytes,(unsigned long)freq,(long)volume,
      previous,(unsigned long)age,(unsigned long)(DWORD)hs,(unsigned long)(DWORD)hp,
      (unsigned long)(DWORD)hc,(unsigned long)(DWORD)hf,(unsigned long)(DWORD)hv);
    diag(line);
  }
  if(slot>=1&&slot<32){
    last_play_seq[slot]=0;
    last_play_buffer[slot]=NULL;
  }
  NATIVE_STOP(slot);
}
static void install_allocator_trace(void){
  static const uintptr_t sites[]={0x4725EEu,0x47261Fu};
  static const BYTE original[2][5]={{0xE8,0xAD,0x1C,0x09,0x00},{0xE8,0x7C,0x1C,0x09,0x00}};
  static const BYTE predicate[]={0x8B,0x44,0x24,0x04,0x5E,0x83,0xE0,0x04,0x59,0xC3};
  BYTE patch[2][5];
  SYSTEM_INFO si;
  uintptr_t page;
  DWORD old=0,ignored=0;
  unsigned i;
  int ok=1;
  GetSystemInfo(&si);
  if(!si.dwPageSize || (si.dwPageSize&(si.dwPageSize-1u)))return;
  page=sites[0]&~((uintptr_t)si.dwPageSize-1u);
  if(memcmp((const void*)(uintptr_t)0x504488u,predicate,sizeof(predicate)))return;
  for(i=0;i<2u;i++){
    uint32_t rel=(uint32_t)(uintptr_t)&native_allocator_stop_trace-(uint32_t)(sites[i]+5u);
    if((sites[i]&~((uintptr_t)si.dwPageSize-1u))!=page ||
       sites[i]+4u-page>=si.dwPageSize ||
       memcmp((const void*)sites[i],original[i],5u))return;
    patch[i][0]=0xE8;
    memcpy(patch[i]+1,&rel,4u);
  }
  if(!VirtualProtect((void*)page,si.dwPageSize,PAGE_EXECUTE_READWRITE,&old))return;
  for(i=0;i<2u;i++)memcpy((void*)sites[i],patch[i],5u);
  for(i=0;i<2u;i++){
    if(memcmp((const void*)sites[i],patch[i],5u) ||
       !FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5u))ok=0;
  }
  if(!ok)for(i=0;i<2u;i++){
    memcpy((void*)sites[i],original[i],5u);
    FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5u);
  }
  if(!VirtualProtect((void*)page,si.dwPageSize,old,&ignored)&&diag)
    diag("PKR-AUDIO: RECYCLE-TRACE WARNING page protection restore failed");
  if(diag)diag(ok?"PKR-AUDIO: RECYCLE-TRACE ARMED two allocator Stop CALLs; max 512 events; native policy unchanged":
      "PKR-AUDIO: RECYCLE-TRACE REFUSED; original calls restored");
}
static void __cdecl native_play_with_pkr(int slot,int looping){
  IDirectSoundBuffer *buffer=slot_buffer(slot);
  int repaired=0;
  int trace_now=trace_enabled && trace_count<MAX_PLAY_TRACE;
  unsigned n=0;
  if(installed && buffer){
    SpiderPKRAudioIndex_Probe(slot,buffer,looping); /* optional read-only */
    /* Retain the independent, opt-in Heli1 two-sample declick.
     * The native loader already restores missing WAV tail sectors;
     * no late DirectSound PCM tail repair is attempted here. */
    if(SpiderPKRAudioIndex_TryHeli1Declick(slot,buffer,looping))repaired=1;
  }
  if(trace_now){
    n=++trace_count;
    trace_voice(n,"before",slot,looping,repaired,buffer);
    SpiderPKRAudioIndex_TraceMix(n,slot,buffer,looping);
  }
  /* ALWAYS use the game's original DirectSound Play, even if no source
   * matched, archive validation failed, or DS Lock/Unlock failed. */
  NATIVE_PLAY(slot,looping);
  /* The native call may replace a slot's buffer. Re-read it; never touch
   * the previously captured pointer after returning from native Play. */
  if(trace_enabled && slot>=1 && slot<32){
    last_play_buffer[slot]=slot_buffer(slot);
    last_play_tick[slot]=GetTickCount();
    last_play_seq[slot]=n; /* zero once the bounded Play trace is exhausted */
  }
  if(trace_now)trace_voice(n,"after",slot,looping,repaired,slot_buffer(slot));
}

void SpiderPKRAudioPlayHook_Init(void (*logger)(const char*),int enabled,int trace){
  DWORD old=0,ignored=0;
  BYTE *call=ORIGINAL_CALL;
  uint32_t rel;
  diag=logger;
  trace_enabled=(trace==1);
  if(enabled!=1)return;
  if((uintptr_t)GetModuleHandleA(NULL)!=GAME_BASE ||
     memcmp(call,expected_call,sizeof(expected_call))!=0){
    if(diag)diag("PKR-AUDIO: PLAY-HOOK REFUSED unexpected original x86 CALL signature; game DirectSound untouched");
    return;
  }
  /* x86 near-call rel32 is modulo 2^32, including DLLs above 2GiB. */
  rel=(uint32_t)(uintptr_t)&native_play_with_pkr-
      ((uint32_t)(uintptr_t)call+5u);
  if(!VirtualProtect(call,sizeof(expected_call),PAGE_EXECUTE_READWRITE,&old)){
    if(diag)diag("PKR-AUDIO: PLAY-HOOK REFUSED cannot change page protection");
    return;
  }
  memcpy(call+1u,&rel,4u);
  if(!FlushInstructionCache(GetCurrentProcess(),call,sizeof(expected_call))){
    memcpy(call,expected_call,sizeof(expected_call));
    FlushInstructionCache(GetCurrentProcess(),call,sizeof(expected_call));
    VirtualProtect(call,sizeof(expected_call),old,&ignored);
    if(diag)diag("PKR-AUDIO: PLAY-HOOK REFUSED cache flush failed, original CALL restored");
    return;
  }
  if(!VirtualProtect(call,sizeof(expected_call),old,&ignored) && diag)
    diag("PKR-AUDIO: PLAY-HOOK WARNING original code-page protection not restored");
  installed=1;
  if(trace_enabled)install_allocator_trace();
  if(diag)diag("PKR-AUDIO: PLAY-HOOK INSTALLED exact original DXSOUND_Play CALL 0x472870 (native playback retained; no SDL3)");
  if(trace_enabled && diag)
    diag("PKR-AUDIO: PLAY-TRACE ARMED read-only before/after native Play; max 256 pairs; no cursor or Stop modifications");
}
