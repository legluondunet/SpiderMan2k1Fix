/*
 * Spider-Man (2001 PC) NATIVE WAV LOADER partial-sector correction.
 *
 * Enabled by default for the supported SHA256-verified SpideyPC.exe only.
 * A manual INI opt-out is available for troubleshooting.
 * Disassembly proved 0x503CD3 truncates WAV byte length / 2048, and
 * 0x5051D0 multiplies that count by 2048 before copying game PKR data.
 *
 * Two exact original CALLs in the WAV loader only:
 *    0x503CB4 -> native 0x505170 (query bytes in real allocation)
 *    0x503CD8 -> native 0x5051D0 (read floor(bytes / 2048) sectors).
 * The wrappers preserve both native calls and result conventions.
 *
 * With independently CRC-verified RIFF/PCM source proof:
 *   - read full blocks as before;
 *   - if the byte length has a remainder, ask the native PKR reader for
 *     exactly ONE additional 2048-byte sector into a PRIVATE 2048 buffer;
 *   - accept ONLY if the copied remainder matches the full known-original
 *     PCM from data.pkr; copy EXACTLY the remainder to the game's already
 *     allocated len-byte staging buffer. No ceil-rounding, extra allocation
 *     for game data, DirectSound intercept, or writes to data.pkr.
 *
 * No modification is performed unless the complete RIFF source matches
 * CRC32-verified originals, with any matching aliases required to agree
 * byte-for-byte on the entire unread remainder. Optional RIFF chunks after PCM
 * (observed 44 and 190 bytes) are preserved, not inferred or synthesized.
 * The obsolete Play-time DirectSound tail fallback has been retired;
 * only the independent, opt-in Heli1 two-sample declick remains.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "pkr_audio_index.h"
#include "pkr_audio_loader.h"
#include <wincrypt.h>
#include <math.h>
#include "spider_fix_paths.h"

#define GAME_BASE ((uintptr_t)0x00400000u)
#define LOAD_LENGTH_CALL ((BYTE*)(uintptr_t)0x00503CB4u)
#define LOAD_SECTOR_CALL ((BYTE*)(uintptr_t)0x00503CD8u)
#define ORIGINAL_GET_LENGTH ((int (__cdecl *)(int,uint32_t*))(uintptr_t)0x00505170u)
#define ORIGINAL_SECTOR_READ ((int (__cdecl *)(int,uint32_t,void*))(uintptr_t)0x005051D0u)
#define MAX_WAV_BYTES (16u*1024u*1024u)
#define MAX_LOADER_DIAG 96u
#define MAX_ALIAS_DIAG 24u /* separate rare-alias trace, even after first 96 restores */

static const BYTE expected_length_call[5]={0xE8,0xB7,0x14,0x00,0x00};
static const BYTE expected_sector_call[5]={0xE8,0xF3,0x14,0x00,0x00};
static DWORD tls_len=TLS_OUT_OF_INDEXES,tls_handle=TLS_OUT_OF_INDEXES;
static int installed=0;
static unsigned repaired_count=0,skipped_count=0,alias_repaired_count=0;
static void (*diag)(const char *)=NULL;

static void loader_message(const char *type,int handle,unsigned bytes,const char *name){
  char msg[270];
  if(!diag)return;
  snprintf(msg,sizeof(msg),
    "PKR-AUDIO: LOADER-%s resource=0x%08X remainder=%u source=%s (native PKR and DirectSound preserved)",
    type,(unsigned)handle,bytes,name?name:"-");
  diag(msg);
}

/* Bounded, read-only evidence for a skipped native WAV; this does NOT
 * change the original read result, file cursor, staging allocation,
 * DirectSound buffer, or any source validation / repair decision.
 * All inspected bytes lie within the original successful full-sector
 * read (complete_bytes >= 2048; dst is non-NULL). */
static uint32_t loader_le32(const unsigned char *p){
  return (uint32_t)p[0] | ((uint32_t)p[1]<<8) |
         ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}

/* Draft #204: opt-in, local original Dreamcast bank, three authenticated
 * common-bank WAVs only. No PKR file writes, game mixer changes or shipped
 * game assets. The original verified full RIFF is a prerequisite. */
#define DC_TRIAL_KAT_BYTES 178640u
#define DC_TRIAL_MAX_SAMPLES 8192u
typedef struct {
  const char *name;
  unsigned program,rate,frames,pc_frames;
  const char *pc_sha;
} DCTrialEntry;
static const DCTrialEntry dc_trial_entries[]={
  {"spftloud.wav",40u,12000u,3640u,6688u,"e9866235955498c3d1af9c4b189a74a3adfbfabd11115167277e672439d2b4d3"},
  {"spjump.wav",6u,16000u,4648u,6405u,"b7c969a37755a69ba6e92cd3b3a0a8fcef9d9f7e0a7a2bbd5dece2b87b5a94ba"},
  {"spland.wav",7u,16000u,5904u,8131u,"52bde75d81b8a7c12335157dd5e1c4a7a0de90d6ad3dedc183a84e3876904865"}
};
static unsigned char dc_trial_kat[DC_TRIAL_KAT_BYTES];
static int16_t dc_trial_pcm[3][DC_TRIAL_MAX_SAMPLES];
static int dc_trial_ready=0;

static int dc_trial_sha(const void *p,DWORD n,const char *expected_hex) {
  HCRYPTPROV provider=0;
  HCRYPTHASH hash=0;
  BYTE bytes[32];
  DWORD got=sizeof(bytes);
  unsigned i;
  int ok=0;
  static const char hex[]="0123456789abcdef";
  if(!CryptAcquireContextA(&provider,NULL,NULL,PROV_RSA_AES,CRYPT_VERIFYCONTEXT))goto done;
  if(!CryptCreateHash(provider,CALG_SHA_256,0,0,&hash) ||
     !CryptHashData(hash,(const BYTE*)p,n,0) ||
     !CryptGetHashParam(hash,HP_HASHVAL,bytes,&got,0) || got!=32u)goto done;
  for(i=0;i<32u;i++)
    if(hex[bytes[i]>>4]!=expected_hex[2*i] ||
       hex[bytes[i]&15u]!=expected_hex[2*i+1u])goto done;
  ok=1;
done:
  if(hash)CryptDestroyHash(hash);
  if(provider)CryptReleaseContext(provider,0);
  return ok;
}
static void dc_trial_decode(const unsigned char *p,unsigned frames,int16_t *out) {
  static const int scales[]={230,230,230,230,307,409,512,614};
  int value=0,step=127;
  unsigned i;
  for(i=0;i<frames;i++) {
    unsigned code=(p[i/2u]>>((i&1u)*4u))&15u;
    int delta=((2*(int)(code&7u)+1)*step)>>3;
    value+=(code&8u)?-delta:delta;
    if(value>32767)value=32767;
    if(value<-32768)value=-32768;
    step=(step*scales[code&7u])>>8;
    if(step<127)step=127;
    if(step>24576)step=24576;
    out[i]=(int16_t)value;
  }
}
/* 24-tap windowed sinc interpolation, source clock preserved; only
 * upsampling is needed for these three pairs. No peak normalization. */
static void dc_trial_resample(const int16_t *src,unsigned frames,unsigned rate,
                              int16_t *out,unsigned count) {
  const double pi=3.14159265358979323846;
  unsigned i;
  for(i=0;i<count;i++) {
    double t=(double)i*rate/22050.0,sum=0.0,weight=0.0;
    int center=(int)t,k;
    for(k=center-11;k<=center+12;k++) {
      double z=t-k,az=z<0?-z:z,w;
      if(az>=12.0)continue;
      w=(az<1e-12?1.0:sin(pi*z)/(pi*z))*
        (0.42+0.5*cos(pi*z/12.0)+0.08*cos(2.0*pi*z/12.0));
      weight+=w;
      if(k>=0 && (unsigned)k<frames)sum+=w*src[k];
    }
    if(weight!=0.0)sum/=weight;
    if(sum>32767.0)sum=32767.0;
    if(sum<-32768.0)sum=-32768.0;
    out[i]=(int16_t)(sum>=0?sum+0.5:sum-0.5);
  }
}
static void dc_trial_init(void) {
  char path[MAX_PATH];
  HANDLE file;
  LARGE_INTEGER length;
  DWORD got=0;
  unsigned i;
  int16_t decoded[DC_TRIAL_MAX_SAMPLES];
  dc_trial_ready=0;
  if(!spider_path_asset_a("mods\\audio\\SPIDEY.KAT",path,sizeof(path)) ||
     !spider_path_file_a(path)) {
    if(diag)diag("DC-AUDIO-TRIAL: OFF (local mods/audio/SPIDEY.KAT absent)");
    return;
  }
  file=CreateFileA(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,
                   FILE_ATTRIBUTE_NORMAL,NULL);
  if(file==INVALID_HANDLE_VALUE)return;
  if(!GetFileSizeEx(file,&length) || length.QuadPart!=DC_TRIAL_KAT_BYTES ||
     !ReadFile(file,dc_trial_kat,DC_TRIAL_KAT_BYTES,&got,NULL) ||
     got!=DC_TRIAL_KAT_BYTES) {
    CloseHandle(file);
    if(diag)diag("DC-AUDIO-TRIAL: refused bank size/read");
    return;
  }
  CloseHandle(file);
  if(!dc_trial_sha(dc_trial_kat,DC_TRIAL_KAT_BYTES,
       "9edb2cd3df9a3925d8ea07e06298cd4f1ac5dfb582a389f8022bfc8f852b3e19") ||
     loader_le32(dc_trial_kat)!=42u) {
    if(diag)diag("DC-AUDIO-TRIAL: refused bank SHA256/entry count");
    return;
  }
  for(i=0;i<3u;i++) {
    const DCTrialEntry *e=&dc_trial_entries[i];
    const unsigned char *h=dc_trial_kat+4u+44u*e->program;
    unsigned off=loader_le32(h+4u),size=loader_le32(h+8u);
    if(loader_le32(h)!=1u || loader_le32(h+12u)!=e->rate ||
       loader_le32(h+20u)!=4u || size!=e->frames/2u ||
       off<4u+42u*44u || off>DC_TRIAL_KAT_BYTES ||
       size>DC_TRIAL_KAT_BYTES-off ||
       e->frames>DC_TRIAL_MAX_SAMPLES || e->pc_frames>DC_TRIAL_MAX_SAMPLES) {
      if(diag)diag("DC-AUDIO-TRIAL: refused KAT descriptor");
      return;
    }
    dc_trial_decode(dc_trial_kat+off,e->frames,decoded);
    dc_trial_resample(decoded,e->frames,e->rate,dc_trial_pcm[i],e->pc_frames);
  }
  dc_trial_ready=1;
  if(diag)diag("DC-AUDIO-TRIAL: ACTIVE bank SHA256 verified; navigation/jump/landing only");
}
static void dc_trial_apply(void *dst,unsigned length,const char *source) {
  unsigned i;
  unsigned char *p=(unsigned char*)dst;
  if(!dc_trial_ready || !p || !source)return;
  for(i=0;i<3u;i++) {
    const DCTrialEntry *e=&dc_trial_entries[i];
    char line[180];
    if(lstrcmpiA(source,e->name)!=0)continue;
    if(length!=44u+2u*e->pc_frames ||
       !dc_trial_sha(p,length,e->pc_sha)) {
      if(diag)diag("DC-AUDIO-TRIAL: original WAV hash/size refused; native PCM preserved");
      return;
    }
    /* Full original RIFF authenticated after native tail repair. The
     * only write is the exact PCM payload; RIFF/header remain unchanged. */
    memcpy(p+44u,dc_trial_pcm[i],2u*e->pc_frames);
    snprintf(line,sizeof(line),"DC-AUDIO-TRIAL: REPLACED source=%s program=%u source-rate=%u playback-rate=22050 frames=%u",
      e->name,e->program,e->rate,e->pc_frames);
    if(diag)diag(line);
    return;
  }
}


/* Independent PC-only experiment: four same-rate, non-fullscale enemy
 * footsteps with measured ~2x amplitude vs Dreamcast. No external
 * assets and no global gain change. Explicit environment opt-in takes
 * precedence over the separate Dreamcast-source restoration experiment. */
static int pc_gain_trial_ready=0;
static const struct {
  const char *name;
  unsigned frames;
  const char *sha;
} pc_gain_trial_entries[]={
  {"thugstp1.wav",5116u,"990ebca078c25b99f286a9f1426478829af0ea74d190f462c996c89b12bfff6b"},
  {"thugstp2.wav",5887u,"6b7a397179c87c7d2d90949022194dea3047aae491009d7167e41454cd88e87c"},
  {"thugstp3.wav",5953u,"e926fde805da346f9981e27beefd8c526134b1f1c9747143b0b5033d3f8240e8"},
  {"thugstp4.wav",5420u,"0e5ddca0cfd8dee824391392b1dbc0d736a7e175696688d5e0faf0bca1c0eadd"}
};
static void pc_gain_trial_init(void) {
  char opt[3]={0};
  pc_gain_trial_ready=
    GetEnvironmentVariableA("SPIDERMAN2K1FIX_AUDIO_PC_GAIN_TRIAL",opt,sizeof(opt))==1u &&
    opt[0]=='1';
  if(pc_gain_trial_ready && diag)
    diag("PC-GAIN-TRIAL: ACTIVE four original enemy footsteps only; Dreamcast replacement OFF");
}
static int pc_gain_trial_sample(const unsigned char *p) {
  unsigned u=(unsigned)p[0]|((unsigned)p[1]<<8);
  return u>=32768u?(int)u-65536:(int)u;
}
static void pc_gain_trial_apply(void *dst,unsigned length,const char *source) {
  unsigned i,j;
  unsigned char *p=(unsigned char*)dst;
  if(!pc_gain_trial_ready || !p || !source)return;
  for(i=0;i<sizeof(pc_gain_trial_entries)/sizeof(pc_gain_trial_entries[0]);i++){
    unsigned frames=pc_gain_trial_entries[i].frames;
    char line[180];
    if(lstrcmpiA(source,pc_gain_trial_entries[i].name)!=0)continue;
    if(length!=44u+2u*frames ||
       !dc_trial_sha(p,length,pc_gain_trial_entries[i].sha) ||
       memcmp(p,"RIFF",4u) || memcmp(p+8u,"WAVEfmt ",8u) ||
       loader_le32(p+16u)!=16u || loader_le32(p+20u)!=0x00010001u ||
       loader_le32(p+24u)!=16000u || loader_le32(p+28u)!=32000u ||
       loader_le32(p+32u)!=0x00100002u || memcmp(p+36u,"data",4u) ||
       loader_le32(p+40u)!=2u*frames) {
      if(diag)diag("PC-GAIN-TRIAL: refused original WAV identity/format; unchanged");
      return;
    }
    /* Full source validation before any write, including a defensive
     * fullscale check. Signed division truncates toward zero (at most
     * 0.5 LSB rounding error). Only the staging PCM is changed. */
    for(j=0;j<frames;j++){
      int v=pc_gain_trial_sample(p+44u+2u*j);
      if(v==-32768 || v==32767){
        if(diag)diag("PC-GAIN-TRIAL: refused fullscale PCM; unchanged");
        return;
      }
    }
    for(j=0;j<frames;j++){
      unsigned char *q=p+44u+2u*j;
      uint16_t u=(uint16_t)(pc_gain_trial_sample(q)/2);
      q[0]=(unsigned char)u;q[1]=(unsigned char)(u>>8);
    }
    snprintf(line,sizeof(line),"PC-GAIN-TRIAL: HALVED source=%s rate=16000 frames=%u gain=0.5 (-6.02dB)",
      pc_gain_trial_entries[i].name,frames);
    if(diag)diag(line);
    return;
  }
}

static void loader_skip_detail(int handle,const void *dst,
                               uint32_t total,uint32_t complete){
  const unsigned char *p=(const unsigned char*)dst;
  int riff0, riff44, data0;
  uint32_t riff_size=0u,data_size=0u;
  long excess=0;
  char msg[390];
  if(!diag||!p||complete<2048u||complete>total)return;
  riff0=(memcmp(p,"RIFF",4u)==0 && memcmp(p+8u,"WAVE",4u)==0);
  riff44=(memcmp(p+44u,"RIFF",4u)==0 &&
          memcmp(p+52u,"WAVE",4u)==0);
  data0=(riff0 && memcmp(p+36u,"data",4u)==0);
  if(riff0){
    riff_size=loader_le32(p+4u);
    if(riff_size<=MAX_WAV_BYTES)
      excess=(long)total-(long)(riff_size+8u);
  }
  if(data0)data_size=loader_le32(p+40u);
  snprintf(msg,sizeof(msg),
    "PKR-AUDIO: LOADER-SKIP-DETAIL resource=0x%08X total_bytes=%lu complete_bytes=%lu remainder=%lu riff_at_0=%d riff_at_44=%d riff_declared_bytes=%lu data_chunk_bytes=%lu riff_excess_bytes=%ld (READ-ONLY)",
    (unsigned)handle,(unsigned long)total,(unsigned long)complete,
    (unsigned long)(total-complete),riff0,riff44,
    (unsigned long)(riff0 && riff_size<=MAX_WAV_BYTES?riff_size+8u:0u),
    (unsigned long)data_size,excess);
  diag(msg);
  /* Read-only identification of UNKNOWN native WAV resources. This is
   * executed ONLY after the safe full-source matcher declined to write.
   * The two 2048-byte FNV-1a fingerprints make later offline asset
   * comparisons reproducible without logging raw audio or touching
   * any live DirectSound/PKR state. */
  {
    char candidates[240],forensic[530];
    uint32_t head_hash=2166136261u,tail_hash=2166136261u;
    uint32_t pcm_end=0u,pcm_missing=0u,hz=0u;
    unsigned i,ch=0u,bits=0u,format=0u;
    int standard_fmt=riff0 &&
      memcmp(p+12u,"fmt ",4u)==0 && loader_le32(p+16u)>=16u;
    for(i=0u;i<2048u;i++){
      head_hash=(head_hash^(uint32_t)p[i])*16777619u;
      tail_hash=(tail_hash^(uint32_t)p[complete-2048u+i])*16777619u;
    }
    if(standard_fmt){
      format=(unsigned)p[20u]|((unsigned)p[21u]<<8);
      ch=(unsigned)p[22u]|((unsigned)p[23u]<<8);
      hz=loader_le32(p+24u);
      bits=(unsigned)p[34u]|((unsigned)p[35u]<<8);
    }
    if(data0 && data_size<=total-44u){
      pcm_end=44u+data_size;
      if(pcm_end>complete)pcm_missing=pcm_end-complete;
    }
    SpiderPKRAudioIndex_DescribeLoaderSkip(
      p,complete,total,candidates,(unsigned)sizeof(candidates));
    snprintf(forensic,sizeof(forensic),
      "PKR-AUDIO: LOADER-SKIP-FORENSIC pcm_tail_bytes=%lu "
      "wav_format=%u channels=%u hz=%lu bits=%u "
      "head2048_fnv1a=%08lX last_loaded2048_fnv1a=%08lX "
      "%s (READ-ONLY; no repair)",
      (unsigned long)pcm_missing,format,ch,(unsigned long)hz,bits,
      (unsigned long)head_hash,(unsigned long)tail_hash,candidates);
    diag(forensic);
  }
}

/* The loader immediately calls this original function and allocates the
 * returned WAV byte length before invoking the sector reader. Store its
 * result per-thread; NEVER infer capacity from untrusted RIFF bytes. */
static int __cdecl native_length_with_tracking(int handle,uint32_t *length){
  int result=ORIGINAL_GET_LENGTH(handle,length);
  if(installed && tls_len!=TLS_OUT_OF_INDEXES &&
     tls_handle!=TLS_OUT_OF_INDEXES){
    uint32_t n=(result==1 && length)?*length:0u;
    /* Store length first; zero it on any unsuccessful second TLS write. */
    if(n<2048u||n>MAX_WAV_BYTES||
       !TlsSetValue(tls_len,(LPVOID)(uintptr_t)n)||
       !TlsSetValue(tls_handle,(LPVOID)(uintptr_t)(uint32_t)handle))
      TlsSetValue(tls_len,NULL);
  }
  return result;
}

static int __cdecl native_sector_read_with_tail(int handle,uint32_t blocks,void *dst){
  uint32_t length=0u,staged_handle=0u,complete,remainder;
  const unsigned char *expected;
  const char *source=NULL;
  unsigned char scratch[2048];
  int result,extra;
  if(installed && tls_len!=TLS_OUT_OF_INDEXES &&
     tls_handle!=TLS_OUT_OF_INDEXES){
    length=(uint32_t)(uintptr_t)TlsGetValue(tls_len);
    staged_handle=(uint32_t)(uintptr_t)TlsGetValue(tls_handle);
    TlsSetValue(tls_len,NULL);
    TlsSetValue(tls_handle,NULL);
  }
  /* First use native behavior unconditionally. Its return is zero on
   * success; this wrapper does not interfere with the original cursor. */
  result=ORIGINAL_SECTOR_READ(handle,blocks,dst);
  if(!installed||result!=0||!dst||length<2048u||length>MAX_WAV_BYTES||
     staged_handle!=(uint32_t)handle||blocks!=(length>>11)||
     blocks>MAX_WAV_BYTES/2048u)return result;
  complete=blocks*2048u;
  if(complete>=length)return result;
  remainder=length-complete;
  if(!remainder||remainder>=2048u)return result;
  expected=SpiderPKRAudioIndex_ExpectedLoaderWavTail(
    (const unsigned char*)dst,complete,length,&source);
  if(!expected){
    if(++skipped_count<=MAX_LOADER_DIAG){
      loader_message("SKIP-NO-UNIQUE-SOURCE",handle,remainder,NULL);
      loader_skip_detail(handle,dst,length,complete);
    }
    return result;
  }
  /* The original reader clamps to the resource's actual end. A scratch
   * buffer prevents any overwrite if the native callee requests 2048 bytes.
   * Requiring exact independent CRC-backed source identity protects
   * against short reads, bad handles, and unexpected archive semantics. */
  memset(scratch,0xA5,sizeof(scratch));
  extra=ORIGINAL_SECTOR_READ(handle,1u,scratch);
  if(extra!=0||memcmp(scratch,expected,remainder)!=0){
    if(++skipped_count<=MAX_LOADER_DIAG)
      loader_message("SKIP-REMAINDER-MISMATCH",handle,remainder,source);
    return result;
  }
  memcpy((unsigned char*)dst+complete,scratch,remainder);
  ++repaired_count;
  if(pc_gain_trial_ready)pc_gain_trial_apply(dst,length,source);
  else dc_trial_apply(dst,length,source);
  /* Aliases are rare and may load after the standard 96-event log cap.
   * Record only independently CRC-verified, byte-identical aliases
   * AFTER successful fresh-native-sector validation and the exact
   * original-length copy. This is logging only, not a repair change. */
  if(source && strcmp(source,"CRC-identical WAV aliases")==0 &&
     ++alias_repaired_count<=MAX_ALIAS_DIAG)
    loader_message("ALIAS-TAIL-RESTORED",handle,remainder,source);
  if(repaired_count<=MAX_LOADER_DIAG)
    loader_message("TAIL-RESTORED",handle,remainder,source);
  return result;
}

void SpiderPKRAudioLoader_Init(void (*logger)(const char *),int enabled){
  BYTE *a=LOAD_LENGTH_CALL,*b=LOAD_SECTOR_CALL;
  DWORD old=0,ignored=0;
  uint32_t rel_a,rel_b;
  diag=logger;
  if(enabled!=1){
    if(diag)diag("PKR-AUDIO: LOADER-HOOK DISABLED by manual INI override");
    return;
  }
  if((uintptr_t)GetModuleHandleA(NULL)!=GAME_BASE||
     memcmp(a,expected_length_call,5u)!=0||
     memcmp(b,expected_sector_call,5u)!=0){
    if(diag)diag("PKR-AUDIO: LOADER-HOOK REFUSED original loader call signatures differ");
    return;
  }
  tls_len=TlsAlloc();
  if(tls_len==TLS_OUT_OF_INDEXES){
    if(diag)diag("PKR-AUDIO: LOADER-HOOK REFUSED TLS unavailable");
    return;
  }
  tls_handle=TlsAlloc();
  if(tls_handle==TLS_OUT_OF_INDEXES){
    TlsFree(tls_len);tls_len=TLS_OUT_OF_INDEXES;
    if(diag)diag("PKR-AUDIO: LOADER-HOOK REFUSED second TLS slot unavailable");
    return;
  }
  rel_a=(uint32_t)(uintptr_t)&native_length_with_tracking-
        ((uint32_t)(uintptr_t)a+5u);
  rel_b=(uint32_t)(uintptr_t)&native_sector_read_with_tail-
        ((uint32_t)(uintptr_t)b+5u);
  /* Both callsites are in the same protected code-page region. Patch as
   * one guarded unit, not two independent installed hooks. */
  if(!VirtualProtect(a,(SIZE_T)(b+5u-a),PAGE_EXECUTE_READWRITE,&old)){
    TlsFree(tls_handle);TlsFree(tls_len);
    tls_handle=tls_len=TLS_OUT_OF_INDEXES;
    if(diag)diag("PKR-AUDIO: LOADER-HOOK REFUSED VirtualProtect failed");
    return;
  }
  memcpy(a+1u,&rel_a,4u);
  memcpy(b+1u,&rel_b,4u);
  if(!FlushInstructionCache(GetCurrentProcess(),a,(SIZE_T)(b+5u-a))){
    memcpy(a,expected_length_call,5u);
    memcpy(b,expected_sector_call,5u);
    FlushInstructionCache(GetCurrentProcess(),a,(SIZE_T)(b+5u-a));
    VirtualProtect(a,(SIZE_T)(b+5u-a),old,&ignored);
    TlsFree(tls_handle);TlsFree(tls_len);
    tls_handle=tls_len=TLS_OUT_OF_INDEXES;
    if(diag)diag("PKR-AUDIO: LOADER-HOOK REFUSED FlushInstructionCache failed; restored both calls");
    return;
  }
  if(!VirtualProtect(a,(SIZE_T)(b+5u-a),old,&ignored)&&diag)
    diag("PKR-AUDIO: LOADER-HOOK WARNING cannot restore original code-page protection");
  installed=1;
  pc_gain_trial_init();
  if(!pc_gain_trial_ready)dc_trial_init();
  if(diag)diag("PKR-AUDIO: LOADER-HOOK ARMED native WAV final-sector fix; original sources CRC-verified; enabled by default");
}
