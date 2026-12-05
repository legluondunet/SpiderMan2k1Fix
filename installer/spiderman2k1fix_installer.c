#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <wchar.h>
#include <stdarg.h>
#include "../version_info.h"
#ifdef SPIDER_UNIFIED_INSTALL
#include "unified_import_alias.h"
#include "../first_run_log_policy.h"
#endif

/* One PE32 Windows/Wine executable containing only project-owned/redistributable
 * runtime binaries. Original retail game data is NEVER embedded. The input
 * retail ISO is not modified and is refused if its layout cannot be verified.
 * The original Wise full-install recipe was observed on an authentic ISO under Wine.
 * Native Windows 11 installation and comprehensive CD integrity remain unverified.
 */
#define SPIDER_INSTALLER_MAX_FILES 4096u
#define SPIDER_INSTALLER_BLOCK 2048u
#define SPIDER_INSTALLER_BUFFER 65536u
#define SPIDER_INSTALLER_PATH 1024u
#ifdef SPIDER_UNIFIED_INSTALL
#define SPIDER_GAME_DIR L"game"
#define RES_LICENSE 1108
#define RES_DPI_MANIFEST 1109
#else
#define SPIDER_GAME_DIR L"spiderman2001"
#endif
#define SPIDER_LEGACY_DIR L"SpiderMan2k1Fix"
#define RES_WINMM 1101
#define RES_FIX 1102
#define RES_SDL3 1103
#define RES_SDL3_LICENSE 1104
#define RES_X11 1105
#define RES_README 1106
#define RES_CHANGELOG 1107

#define RETAIL_EXE_BYTES 1507328ULL
static const char retail_sha[] = "0a11a49f3f63d4bb15650f322d654553fc47234b01885b852a058ff074689dea";
/* The only original Wise full-install superset supported by this launcher.
 * The fixed ordering also defines the on-disk game-integrity receipt. */
#define ORIGINAL_COUNT 8
static const wchar_t *original_paths[ORIGINAL_COUNT]={
  L"SpideyPC.exe", L"data.pkr", L"media.pkr", L"texture.dat",
  L"binkw32.dll", L"Anet.inf", L"SpideyPC.ico", L"Spider-Man Setup.exe"
};
static wchar_t launcher_dir[SPIDER_INSTALLER_PATH];
static wchar_t game_dir[SPIDER_INSTALLER_PATH];
static wchar_t log_path[SPIDER_INSTALLER_PATH];
static FILE *logfile;
static int verbose_mode;
static int verify_only_mode; /* precise strict receipt diagnostics, never repair */
static int game_dir_is_legacy;

typedef struct DiscEntry {
  wchar_t name[256];
  DWORD lba, bytes;
  int directory;
} DiscEntry;
typedef struct DiscImage {
  HANDLE file;
  ULONGLONG length; /* ISO9660 logical 2048-byte view */
  ULONGLONG physical_length;
  ULONGLONG volume_length;
  ULONGLONG data_start;
  DWORD physical_sector_bytes;
  DWORD sector_payload_offset;
  int raw_cue;
  DWORD count;
  int joliet;
  DiscEntry *entries;
  wchar_t volume[33];
  DWORD visited[SPIDER_INSTALLER_MAX_FILES];
  DWORD visited_count;
} DiscImage;

static void message(const wchar_t *format, ...) {
  va_list args, copy;
  va_start(args,format);
  va_copy(copy,args);
  vwprintf(format,copy);
  wprintf(L"\n");
  if(logfile) {vfwprintf(logfile,format,args);fputwc(L'\n',logfile);fflush(logfile);}
  va_end(copy);
  va_end(args);
}
static int combine(wchar_t *out,size_t cap,const wchar_t *dir,const wchar_t *part) {
  int n;
  if(!out||!cap||!dir||!part||!part[0])return 0;
  n=_snwprintf(out,cap,L"%ls\\%ls",dir,part);
  if(n<0||(size_t)n>=cap)return 0;
  out[n]=0;return 1;
}
static int regular_file(const wchar_t *path) {
  DWORD attr=GetFileAttributesW(path);
  return attr!=INVALID_FILE_ATTRIBUTES && !(attr&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));
}
static int safe_directory(const wchar_t *path,int make) {
  DWORD attr=GetFileAttributesW(path);
  if(attr==INVALID_FILE_ATTRIBUTES && make){
    if(!CreateDirectoryW(path,NULL) && GetLastError()!=ERROR_ALREADY_EXISTS)return 0;
    attr=GetFileAttributesW(path);
  }
  return attr!=INVALID_FILE_ATTRIBUTES && (attr&FILE_ATTRIBUTE_DIRECTORY) &&
         !(attr&FILE_ATTRIBUTE_REPARSE_POINT);
}
/* Game files are nested under game/ only in the experimental unified mode. */
static const wchar_t *managed_root(void) {
#ifdef SPIDER_UNIFIED_INSTALL
  return launcher_dir;
#else
  return game_dir;
#endif
}
static int original_installed_path(wchar_t *out,size_t cap,
                                   const wchar_t *root,const wchar_t *name) {
#ifdef SPIDER_UNIFIED_INSTALL
  wchar_t game[SPIDER_INSTALLER_PATH];
  return combine(game,SPIDER_INSTALLER_PATH,root,L"game") &&
         combine(out,cap,game,name);
#else
  return combine(out,cap,root,name);
#endif
}
static int owned_runtime_dll(unsigned i) {
#ifdef SPIDER_UNIFIED_INSTALL
  return i<2u; /* game/fix.dll and game/SDL3.dll */
#else
  return i<3u; /* original proxy, core and SDL3 */
#endif
}
/* Unified fix.dll is disposable after the replacement is verified.
 * Hold its old bytes only in private staging until the transaction commits.
 * Existing .bak files are not adopted or modified. Legacy behavior unchanged. */
static int replace_fix_without_backup(unsigned i) {
#ifdef SPIDER_UNIFIED_INSTALL
  return i==0u;
#else
  (void)i;
  return 0;
#endif
}

/* Choose exactly one non-reparse game directory, never an ambiguous pair. */
static int select_game_directory(void){
#ifdef SPIDER_UNIFIED_INSTALL
  wchar_t old[SPIDER_INSTALLER_PATH];
  if(!combine(game_dir,SPIDER_INSTALLER_PATH,launcher_dir,L"game") ||
     !combine(old,SPIDER_INSTALLER_PATH,launcher_dir,L"spiderman2001"))return 0;
  if(GetFileAttributesW(old)!=INVALID_FILE_ATTRIBUTES) {
    message(L"UNIFIED: existing old game directory: use a separate empty test installation; no migration");
    return 0;
  }
  if(GetFileAttributesW(game_dir)!=INVALID_FILE_ATTRIBUTES &&
     !safe_directory(game_dir,0))return 0;
  game_dir_is_legacy=0;
  (void)game_dir_is_legacy;
  return 1;
#else

  wchar_t next[SPIDER_INSTALLER_PATH],old[SPIDER_INSTALLER_PATH];
  DWORD n,o;
  if(!combine(next,SPIDER_INSTALLER_PATH,launcher_dir,SPIDER_GAME_DIR) ||
     !combine(old,SPIDER_INSTALLER_PATH,launcher_dir,SPIDER_LEGACY_DIR))return 0;
  n=GetFileAttributesW(next);o=GetFileAttributesW(old);
  if(n!=INVALID_FILE_ATTRIBUTES && o!=INVALID_FILE_ATTRIBUTES){
    message(L"INSTALL: both spiderman2001 and legacy SpiderMan2k1Fix exist; ambiguous; no changes made");
    return 0;
  }
  if((n!=INVALID_FILE_ATTRIBUTES && !safe_directory(next,0)) ||
     (o!=INVALID_FILE_ATTRIBUTES && !safe_directory(old,0))){
    message(L"INSTALL: unsafe game directory; no changes made");return 0;
  }
  game_dir_is_legacy=o!=INVALID_FILE_ATTRIBUTES;
  wcscpy(game_dir,game_dir_is_legacy?old:next);
  return 1;

#endif
}
/* Only after original retail EXE + both receipts are verified: rename the
 * whole game tree atomically, preserving saves, INI, extra files and DLLs.
 * Never overwrite an occupied destination or copy partial game resources. */
static int migrate_legacy_game_directory(void){
#ifdef SPIDER_UNIFIED_INSTALL
  return 1; /* No automatic migration of earlier installations. */
#else

  wchar_t next[SPIDER_INSTALLER_PATH];
  if(!game_dir_is_legacy)return 1;
  if(!combine(next,SPIDER_INSTALLER_PATH,launcher_dir,SPIDER_GAME_DIR) ||
     !safe_directory(game_dir,0) ||
     GetFileAttributesW(next)!=INVALID_FILE_ATTRIBUTES){
    message(L"MIGRATE: unsafe source or occupied target; no changes made");return 0;
  }
  if(!MoveFileExW(game_dir,next,MOVEFILE_WRITE_THROUGH)){
    message(L"MIGRATE: cannot rename old game folder to spiderman2001; Win32=%lu",
            GetLastError());return 0;
  }
  wcscpy(game_dir,next);game_dir_is_legacy=0;
  message(L"MIGRATE: verified legacy folder renamed to spiderman2001; saves/INI intact");
  return 1;

#endif
}
static int extension_is(const wchar_t *s,const wchar_t *ext) {
  const wchar_t *dot=wcsrchr(s,L'.');return dot&&!_wcsicmp(dot,ext);
}
static int sha256_file(const wchar_t *path,char result[65]) {
  HANDLE f=INVALID_HANDLE_VALUE;HCRYPTPROV provider=0;HCRYPTHASH hash=0;
  BYTE buffer[SPIDER_INSTALLER_BUFFER], digest[32];DWORD got,sz=sizeof(digest),i;
  int ok=0;
  f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
  if(f==INVALID_HANDLE_VALUE)return 0;
  if(!CryptAcquireContextW(&provider,NULL,NULL,PROV_RSA_AES,CRYPT_VERIFYCONTEXT))goto done;
  if(!CryptCreateHash(provider,CALG_SHA_256,0,0,&hash))goto done;
  do {
    if(!ReadFile(f,buffer,sizeof(buffer),&got,NULL))goto done;
    if(got&&!CryptHashData(hash,buffer,got,0))goto done;
  }while(got);
  if(!CryptGetHashParam(hash,HP_HASHVAL,digest,&sz,0)||sz!=32)goto done;
  for(i=0;i<32;i++)sprintf(result+i*2,"%02x",digest[i]);
  result[64]=0;ok=1;
done:
  if(hash)CryptDestroyHash(hash);
  if(provider)CryptReleaseContext(provider,0);
  if(f!=INVALID_HANDLE_VALUE)CloseHandle(f);
  return ok;
}
static int verified_retail(const wchar_t *path) {
  WIN32_FILE_ATTRIBUTE_DATA attr;ULARGE_INTEGER size;char hash[65];
  if(!regular_file(path)||!GetFileAttributesExW(path,GetFileExInfoStandard,&attr))return 0;
  size.LowPart=attr.nFileSizeLow;size.HighPart=attr.nFileSizeHigh;
  if(size.QuadPart!=RETAIL_EXE_BYTES){
    message(L"VERIFY: unsupported SpideyPC.exe size=%llu (expected %llu)",
      (unsigned long long)size.QuadPart,(unsigned long long)RETAIL_EXE_BYTES);
    return 0;
  }
  if(!sha256_file(path,hash)){
    message(L"VERIFY: cannot SHA-256 the original game executable; Win32=%lu",GetLastError());return 0;
  }
  message(L"VERIFY: SpideyPC.exe SHA-256=%hs",hash);
  if(strcmp(hash,retail_sha)){
    message(L"VERIFY: unsupported original game hash; refusing to install or launch");return 0;
  }
  return 1;
}
/* Logical ISO reads work on both plain 2048-sector ISO and read-only
 * CUE-selected raw data tracks. No full BIN extraction is required for
 * --inspect, so even unknown retail CDs can produce diagnostic inventories. */
static int read_iso(DiscImage *iso,ULONGLONG offset,void *buf,DWORD bytes) {
  LARGE_INTEGER pos;DWORD received=0,done=0;
  BYTE *target=(BYTE*)buf;
  if(offset>iso->length||bytes>iso->length-offset)return 0;
  if(!iso->raw_cue){
    pos.QuadPart=(LONGLONG)offset;
    return SetFilePointerEx(iso->file,pos,NULL,FILE_BEGIN) &&
           ReadFile(iso->file,buf,bytes,&received,NULL) && received==bytes;
  }
  while(done<bytes){
    ULONGLONG logical=offset+done;
    ULONGLONG sector=logical/SPIDER_INSTALLER_BLOCK;
    DWORD within=(DWORD)(logical%SPIDER_INSTALLER_BLOCK);
    DWORD take=bytes-done;
    if(take>SPIDER_INSTALLER_BLOCK-within)take=SPIDER_INSTALLER_BLOCK-within;
    ULONGLONG physical=iso->data_start+
      sector*iso->physical_sector_bytes+iso->sector_payload_offset+within;
    if(physical>iso->physical_length ||
       take>iso->physical_length-physical)return 0;
    pos.QuadPart=(LONGLONG)physical;
    if(!SetFilePointerEx(iso->file,pos,NULL,FILE_BEGIN) ||
       !ReadFile(iso->file,target+done,take,&received,NULL) ||
       received!=take)return 0;
    done+=take;
  }
  return 1;
}
static uint32_t iso_le32(const BYTE *p){
  return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static int iso_extent(DiscImage *iso,DWORD lba,DWORD bytes) {
  ULONGLONG start=(ULONGLONG)lba*SPIDER_INSTALLER_BLOCK;
  return start<=iso->volume_length && (ULONGLONG)bytes<=iso->volume_length-start &&
         start<=iso->length && (ULONGLONG)bytes<=iso->length-start;
}
static int valid_iso_name(const wchar_t *s) {
  size_t i,n=wcslen(s);
  if(!n||n>120||!wcscmp(s,L".")||!wcscmp(s,L".."))return 0;
  for(i=0;i<n;i++){
    if(s[i]<32||wcschr(L"\\/:*?\"<>|",s[i]))return 0;
  }
  return s[n-1]!=L' ' && s[n-1]!=L'.';
}
static int iso_decode_name(const BYTE *data,unsigned len,int joliet,wchar_t *out,size_t cap) {
  unsigned i,n=0;
  if(!len || (joliet && (len&1u)))return 0;
  if(joliet){
    for(i=0;i<len;i+=2){
      wchar_t c=(wchar_t)(((unsigned)data[i]<<8)|data[i+1]);
      if(!c||n+1>=cap)return 0;
      out[n++]=c;
    }
  }else{
    for(i=0;i<len;i++){
      if(!data[i]||data[i]>=128||n+1>=cap)return 0;
      out[n++]=(wchar_t)data[i];
    }
  }
  out[n]=0;
  /* ISO 9660 version suffix ;1 and optional terminal full stop. */
  {wchar_t *semi=wcschr(out,L';');if(semi)*semi=0;}
  n=(unsigned)wcslen(out);
  if(n && out[n-1]==L'.')out[n-1]=0;
  return valid_iso_name(out);
}
static int iso_walk(DiscImage *iso,DWORD extent,DWORD bytes,
                    const wchar_t *prefix,unsigned depth) {
  BYTE sector[SPIDER_INSTALLER_BLOCK];
  ULONGLONG pos=0;
  unsigned visited;
  if(depth>16u||!iso_extent(iso,extent,bytes)||bytes>64u*1024u*1024u)return 0;
  for(visited=0;visited<iso->visited_count;visited++)
    if(iso->visited[visited]==extent)return 0; /* cyclic/duplicate directory */
  if(iso->visited_count>=SPIDER_INSTALLER_MAX_FILES)return 0;
  iso->visited[iso->visited_count++]=extent;
  while(pos<bytes){
    unsigned offset=(unsigned)(pos%SPIDER_INSTALLER_BLOCK), record;
    BYTE *p;
    if(!read_iso(iso,(ULONGLONG)extent*SPIDER_INSTALLER_BLOCK+
                 (pos/SPIDER_INSTALLER_BLOCK)*SPIDER_INSTALLER_BLOCK,
                 sector,SPIDER_INSTALLER_BLOCK))return 0;
    record=sector[offset];
    if(!record){pos+=SPIDER_INSTALLER_BLOCK-offset;continue;}
    if(offset+record>SPIDER_INSTALLER_BLOCK||record<34 ||
       sector[offset+32]>record-33)return 0;
    p=sector+offset;
    if(!(p[32]==1&&(p[33]==0||p[33]==1))){
      wchar_t shortname[256],rel[256];
      DWORD child_extent=iso_le32(p+2),child_size=iso_le32(p+10);
      unsigned dir=(p[25]&2)!=0;
      if(!iso_decode_name(p+33,p[32],iso->joliet,shortname,256))return 0;
      if(prefix && *prefix){
        if(_snwprintf(rel,256,L"%ls/%ls",prefix,shortname)<0||
           wcslen(prefix)+1+wcslen(shortname)>=256)return 0;
      }else wcscpy(rel,shortname);
      if(!iso_extent(iso,child_extent,child_size)||iso->count>=SPIDER_INSTALLER_MAX_FILES)return 0;
      wcscpy(iso->entries[iso->count].name,rel);
      iso->entries[iso->count].lba=child_extent;
      iso->entries[iso->count].bytes=child_size;
      iso->entries[iso->count].directory=dir;
      iso->count++;
      if(dir && !iso_walk(iso,child_extent,child_size,rel,depth+1u))return 0;
    }
    pos+=record;
  }
  return 1;
}
static void iso_close(DiscImage *iso){
  if(iso->file!=INVALID_HANDLE_VALUE)CloseHandle(iso->file);
  free(iso->entries);memset(iso,0,sizeof(*iso));iso->file=INVALID_HANDLE_VALUE;
}
/* Read-only CUE file metadata. Supports MODE1/2048, MODE1/2352
 * and MODE2/2352 data tracks, plus an explicit raw BIN/IMG override.
 * The ISO filesystem parser below remains the single data decoder. */
static int cue_source(const wchar_t *cue,const wchar_t *override,
                      wchar_t physical[SPIDER_INSTALLER_PATH],
                      DWORD *sector_bytes,DWORD *user_offset,
                      ULONGLONG *first_frame) {
  FILE *in=_wfopen(cue,L"rb");
  char line[1024],active[512]={0},selected[512]={0};
  int track_is_data=0,have_track=0,have_index=0;
  unsigned line_no=0;
  if(!in){message(L"CUE: cannot read metadata file");return 0;}
  while(fgets(line,sizeof(line),in)){
    char *p=line;unsigned m=0,sec=0,frame=0;
    size_t n;line_no++;
    if(!strchr(line,'\n') && !feof(in))goto fail; /* bounded input */
    while(*p==' '||*p=='\t')p++;
    if(!_strnicmp(p,"FILE ",5)){
      char *q=p+5,*end;char name[512]={0};
      while(*q==' '||*q=='\t')q++;
      if(*q=='"'){
        q++;end=strchr(q,'"');
        if(!end || (size_t)(end-q)>=sizeof(name))goto fail;
        memcpy(name,q,(size_t)(end-q));name[end-q]=0;
        q=end+1;
      }else{
        end=q;while(*end && *end!=' ' && *end!='\t')end++;
        if(end==q || (size_t)(end-q)>=sizeof(name))goto fail;
        memcpy(name,q,(size_t)(end-q));name[end-q]=0;
        q=end;
      }
      while(*q==' '||*q=='\t')q++;
      if(_strnicmp(q,"BINARY",6))goto fail;
      if(!name[0]||strstr(name,"..")||strchr(name,':')||
         name[0]=='/'||name[0]=='\\')goto fail;
      strcpy(active,name);
    }else if(!_strnicmp(p,"TRACK ",6)){
      unsigned number=0;
      char mode[32]={0};
      if(sscanf(p+6,"%u %31s",&number,mode)!=2)goto fail;
      track_is_data=(!_strnicmp(mode,"MODE1/",6)||
                     !_strnicmp(mode,"MODE2/",6));
      if(track_is_data){
        if(have_track||!active[0])goto fail;
        have_track=1;strcpy(selected,active);
        if(!_stricmp(mode,"MODE1/2048")){
          *sector_bytes=2048;*user_offset=0;
        }else if(!_stricmp(mode,"MODE1/2352")){
          *sector_bytes=2352;*user_offset=16;
        }else if(!_stricmp(mode,"MODE2/2352")){
          *sector_bytes=2352;*user_offset=24;
        }else goto fail;
      }
    }else if(!_strnicmp(p,"INDEX ",6)&&track_is_data){
      unsigned index=0;
      if(sscanf(p+6,"%u %u:%u:%u",&index,&m,&sec,&frame)!=4 ||
         sec>=60||frame>=75)goto fail;
      if(index==1){
        if(have_index)goto fail;
        *first_frame=((ULONGLONG)m*60+sec)*75+frame;
        have_index=1;
      }
    }
    n=strlen(line);if(n==sizeof(line)-1&&!strchr(line,'\n'))goto fail;
  }
  fclose(in);
  if(!have_track||!have_index)return 0;
  if(override && *override){
    if(!regular_file(override) ||
       (!extension_is(override,L".bin")&&!extension_is(override,L".img")))
      return 0;
    if(wcslen(override)>=SPIDER_INSTALLER_PATH)return 0;
    wcscpy(physical,override);
  }else{
    wchar_t directory[SPIDER_INSTALLER_PATH],rel[SPIDER_INSTALLER_PATH];
    wchar_t *slash;
    size_t j;
    if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,selected,-1,
                           rel,SPIDER_INSTALLER_PATH)==0){
      if(MultiByteToWideChar(CP_ACP,0,selected,-1,
                            rel,SPIDER_INSTALLER_PATH)==0)return 0;
    }
    for(j=0;rel[j];j++)if(rel[j]==L'/')rel[j]=L'\\';
    if(wcslen(cue)>=SPIDER_INSTALLER_PATH)return 0;
    wcscpy(directory,cue);
    slash=wcsrchr(directory,L'\\');if(!slash)return 0;
    *slash=0;
    if(!combine(physical,SPIDER_INSTALLER_PATH,directory,rel)||
       !regular_file(physical))return 0;
  }
  if(verbose_mode)message(L"CUE: source data=%ls sector=%lu offset=%lu first_index=%llu",
         physical,*sector_bytes,*user_offset,(unsigned long long)*first_frame);
  return 1;
fail:
  fclose(in);
  message(L"CUE: malformed or unsafe metadata at line %u",line_no);
  return 0;
}
static int iso_open(DiscImage *iso,const wchar_t *path,const wchar_t *raw_override) {
  BYTE sector[SPIDER_INSTALLER_BLOCK],root[34];
  wchar_t physical[SPIDER_INSTALLER_PATH];
  LARGE_INTEGER size;DWORD i;int saw_primary=0,selected=0;
  ULONGLONG index01=0;
  memset(iso,0,sizeof(*iso));iso->file=INVALID_HANDLE_VALUE;
  if(!regular_file(path))return 0;
  if(extension_is(path,L".cue")){
    iso->raw_cue=1;
    if(!cue_source(path,raw_override,physical,
                   &iso->physical_sector_bytes,&iso->sector_payload_offset,
                   &index01))return 0;
  }else if(extension_is(path,L".iso") && !raw_override){
    wcscpy(physical,path);
    iso->physical_sector_bytes=2048;
  }else return 0;
  iso->file=CreateFileW(physical,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
  if(iso->file==INVALID_HANDLE_VALUE){message(L"ISO: cannot open %ls",physical);return 0;}
  if(!GetFileSizeEx(iso->file,&size)||size.QuadPart<18LL*SPIDER_INSTALLER_BLOCK){
    message(L"ISO: file too small or size unavailable");return 0;
  }
  iso->physical_length=(ULONGLONG)size.QuadPart;
  if(iso->raw_cue){
    iso->data_start=index01*iso->physical_sector_bytes;
    if(iso->data_start>=iso->physical_length)return 0;
    iso->length=((iso->physical_length-iso->data_start)/iso->physical_sector_bytes)*2048ULL;
  }else iso->length=iso->physical_length;
  /* ISO9660/Joliet is read through the logical 2048-byte sector view.
   * CUE data tracks use bounded raw-sector mapping without writing an ISO. */
  for(i=16;i<80;i++){
    if(!read_iso(iso,(ULONGLONG)i*SPIDER_INSTALLER_BLOCK,sector,sizeof(sector)))return 0;
    if(memcmp(sector+1,"CD001",5)||sector[6]!=1){message(L"ISO: invalid volume descriptor at %lu",i);return 0;}
    if(sector[0]==255)break;
    if(sector[0]==1 && !saw_primary){
      DWORD blocks=iso_le32(sector+80);
      if(!blocks|| (ULONGLONG)blocks*SPIDER_INSTALLER_BLOCK>iso->length)return 0;
      iso->volume_length=(ULONGLONG)blocks*SPIDER_INSTALLER_BLOCK;
      memcpy(root,sector+156,34);saw_primary=1;
      {unsigned k;for(k=0;k<32;k++)iso->volume[k]=(wchar_t)sector[40+k];iso->volume[32]=0;}
    }
    if(sector[0]==2&&saw_primary&&sector[88]==0x25&&sector[89]==0x2F&&
       (sector[90]==0x40||sector[90]==0x43||sector[90]==0x45)){
      memcpy(root,sector+156,34);iso->joliet=1;selected=1;
    }
  }
  if(!saw_primary){message(L"ISO: ISO9660 primary descriptor absent");return 0;}
  if(!selected)iso->joliet=0;
  if(root[0]<34 || !(root[25]&2) || !iso_extent(iso,iso_le32(root+2),iso_le32(root+10)))return 0;
  iso->entries=(DiscEntry*)calloc(SPIDER_INSTALLER_MAX_FILES,sizeof(DiscEntry));
  if(!iso->entries)return 0;
  if(!iso_walk(iso,iso_le32(root+2),iso_le32(root+10),L"",0)){
    message(L"ISO: unsafe or unsupported directory records; refusing extraction");return 0;
  }
  message(L"ISO: volume='%ls' format=%ls files=%lu size=%llu",
    iso->volume,iso->joliet?L"ISO9660+Joliet":L"ISO9660",iso->count,
    (unsigned long long)iso->length);
  return 1;
}
/* The Wise source %INST% is a single CD directory. Do not accept
 * duplicate case-insensitive names within that directory. */
static DiscEntry* find_disc_file(DiscImage *iso,const wchar_t *name){
  DWORD i;DiscEntry *hit=NULL;
  for(i=0;i<iso->count;i++){
    if(iso->entries[i].directory || _wcsicmp(iso->entries[i].name,name))
      continue;
    if(hit){
      message(L"ISO: ambiguous duplicate source name %ls",name);
      return NULL;
    }
    hit=&iso->entries[i];
  }
  return hit;
}
static int iso_copy(DiscImage *iso,const DiscEntry *item,const wchar_t *dst) {
  BYTE buffer[SPIDER_INSTALLER_BUFFER];
  HANDLE out=INVALID_HANDLE_VALUE;ULONGLONG remain=item->bytes;
  ULONGLONG offset=(ULONGLONG)item->lba*SPIDER_INSTALLER_BLOCK;
  DWORD chunk,wrote;int ok=0;
  if(!iso_extent(iso,item->lba,item->bytes))return 0;
  out=CreateFileW(dst,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
  if(out==INVALID_HANDLE_VALUE)return 0;
  while(remain){
    chunk=(DWORD)(remain>sizeof(buffer)?sizeof(buffer):remain);
    if(!read_iso(iso,offset,buffer,chunk)||
       !WriteFile(out,buffer,chunk,&wrote,NULL)||wrote!=chunk)goto done;
    offset+=chunk;remain-=chunk;
  }
  ok=1;
done:
  CloseHandle(out);
  if(!ok)DeleteFileW(dst);
  return ok;
}
/* Hash logical ISO file data directly; never copy a second 450 MB staging
 * tree merely to authenticate a pre-existing game installation. */
#ifndef SPIDER_UNIFIED_INSTALL
static int sha256_iso_entry(DiscImage *iso,const DiscEntry *item,char result[65]){
  HCRYPTPROV provider=0;HCRYPTHASH hash=0;
  BYTE buffer[SPIDER_INSTALLER_BUFFER],digest[32];
  ULONGLONG offset=(ULONGLONG)item->lba*SPIDER_INSTALLER_BLOCK,remain=item->bytes;
  DWORD chunk,sz=sizeof(digest),i;int ok=0;
  if(!iso_extent(iso,item->lba,item->bytes))return 0;
  if(!CryptAcquireContextW(&provider,NULL,NULL,PROV_RSA_AES,CRYPT_VERIFYCONTEXT))goto done;
  if(!CryptCreateHash(provider,CALG_SHA_256,0,0,&hash))goto done;
  while(remain){
    chunk=(DWORD)(remain>sizeof(buffer)?sizeof(buffer):remain);
    if(!read_iso(iso,offset,buffer,chunk)||
       !CryptHashData(hash,buffer,chunk,0))goto done;
    offset+=chunk;remain-=chunk;
  }
  if(!CryptGetHashParam(hash,HP_HASHVAL,digest,&sz,0)||sz!=32)goto done;
  for(i=0;i<32;i++)sprintf(result+i*2,"%02x",digest[i]);
  result[64]=0;ok=1;
done:
  if(hash)CryptDestroyHash(hash);
  if(provider)CryptReleaseContext(provider,0);
  return ok;
}
#endif /* legacy receipt enrollment intentionally disabled */
/* Normal install takes exactly one adjacent original image. CUE metadata
 * identifies its BIN/IMG track internally; users never pass media positional
 * arguments unless performing --inspect. Do not follow reparse points. */
static int find_adjacent_disc(wchar_t *dest,size_t cap) {
  WIN32_FIND_DATAW entry;HANDLE search;
  wchar_t pattern[SPIDER_INSTALLER_PATH];unsigned n=0;
  if(!combine(pattern,SPIDER_INSTALLER_PATH,launcher_dir,L"*"))return -1;
  search=FindFirstFileW(pattern,&entry);
  if(search==INVALID_HANDLE_VALUE)return 0;
  do{
    if((entry.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||
       (!extension_is(entry.cFileName,L".iso") &&
        !extension_is(entry.cFileName,L".cue")))continue;
    if(++n==1&&!combine(dest,cap,launcher_dir,entry.cFileName))n=2;
  }while(FindNextFileW(search,&entry));
  FindClose(search);
  return n==1?1:n? -1:0;
}
static int deploy_payloads_to(const wchar_t *root);
static int verify_payloads(void);
static int write_install_receipt(const wchar_t *root);
static int verify_install_receipt(const wchar_t *root);
static int write_game_receipt(const wchar_t *root);
static int verify_game_receipt(const wchar_t *root);
static int upgrade_recognized_payloads(void);
/* Common source lookup for fresh installs AND authenticated legacy receipt
 * enrollment. Do not combine files from multiple ISO directories/editions. */
static int find_wise_sources(DiscImage *iso,DiscEntry *parts[ORIGINAL_COUNT]){
  DiscEntry *spidey=NULL;
  wchar_t prefix[256],source[256];
  DWORD n;unsigned i;
  for(n=0;n<iso->count;n++){
    const wchar_t *basename=wcsrchr(iso->entries[n].name,L'/');
    basename=basename?basename+1:iso->entries[n].name;
    if(iso->entries[n].directory || _wcsicmp(basename,L"SpideyPC.exe"))
      continue;
    if(spidey){
      message(L"ISO: ambiguous SpideyPC.exe source directories");return 0;
    }
    spidey=&iso->entries[n];
  }
  if(!spidey){
    message(L"ISO: original Wise source game executable absent");return 0;
  }
  if(spidey->bytes!=RETAIL_EXE_BYTES){
    message(L"ISO: original game executable size mismatch=%lu",spidey->bytes);
    return 0;
  }
  wcscpy(prefix,spidey->name);
  {wchar_t *slash=wcsrchr(prefix,L'/');if(slash)*slash=0;else prefix[0]=0;}
  message(L"WISE-SOURCE: original file directory=%ls; complete Game Files profile",
          *prefix?prefix:L"(disc root)");
  for(i=0;i<ORIGINAL_COUNT;i++){
    int count=*prefix?_snwprintf(source,256,L"%ls/%ls",prefix,original_paths[i]):
                      _snwprintf(source,256,L"%ls",original_paths[i]);
    if(count<0 || count>=256)return 0;
    parts[i]=find_disc_file(iso,source);
    if(!parts[i]){
      message(L"ISO: missing original Wise Game Files source %ls",source);
      return 0;
    }
    if(!parts[i]->bytes){
      message(L"ISO: empty original Wise Game Files source %ls",source);
      return 0;
    }
  }
  return 1;
}
/* Only paths created in the staging directory are cleaned. Never recursively
 * delete arbitrary user directories on the installer's launch root. */
#ifdef SPIDER_UNIFIED_INSTALL
static int discard_unified_new_install(const wchar_t *staging){
  static const wchar_t *bundled[]={
    L"game\\fix.dll",L"game\\SDL3.dll",
    L"docs\\SDL3-LICENSE.txt",L"linux\\spiderman-focus-helper",
    L"docs\\README.md",L"docs\\CHANGELOG.md",L"docs\\LICENSE",
    L"game\\SpideyPC.exe.manifest",
    L"state\\installed-game.sha256",L"state\\installed-resources.sha256"
  };
  static const wchar_t *folders[]={
    L"linux",L"docs",L"state",L"game"
  };
  wchar_t path[SPIDER_INSTALLER_PATH],game[SPIDER_INSTALLER_PATH];
  unsigned i;
  int good=1;
  if(!safe_directory(staging,0) ||
     !combine(game,SPIDER_INSTALLER_PATH,staging,L"game"))return 0;
  for(i=0;i<ORIGINAL_COUNT;i++)
    if(combine(path,SPIDER_INSTALLER_PATH,game,original_paths[i]) &&
       regular_file(path) && !DeleteFileW(path))good=0;
  for(i=0;i<sizeof(bundled)/sizeof(bundled[0]);i++)
    if(combine(path,SPIDER_INSTALLER_PATH,staging,bundled[i]) &&
       regular_file(path) && !DeleteFileW(path))good=0;
  for(i=0;i<sizeof(folders)/sizeof(folders[0]);i++){
    if(!combine(path,SPIDER_INSTALLER_PATH,staging,folders[i]))return 0;
    if(safe_directory(path,0) && !RemoveDirectoryW(path))good=0;
  }
  if(!RemoveDirectoryW(staging))good=0;
  return good;
}
#endif
static int prepare_game_from_iso(DiscImage *iso) {
#ifdef SPIDER_UNIFIED_INSTALL
  /* Prepare the ENTIRE game, fix, dependencies, docs and BOTH receipts in a
   * private sibling before publishing any final directory. state/ is moved
   * last. A crash leaves an invalid/incomplete install that --verify refuses.
   * Rollback is best-effort and never silently deletes an unknown target. */
  static const wchar_t *publish[]={
    L"game",L"docs",L"linux",L"state"
  };
  wchar_t stage[SPIDER_INSTALLER_PATH],stagegame[SPIDER_INSTALLER_PATH];
  wchar_t src[SPIDER_INSTALLER_PATH],dst[SPIDER_INSTALLER_PATH];
  wchar_t exe[SPIDER_INSTALLER_PATH];
  DiscEntry *parts[ORIGINAL_COUNT];
  unsigned i,moved=0;
  int rollback_ok=1,ok=0;
  if(!find_wise_sources(iso,parts))return 0;
  if(!combine(stage,SPIDER_INSTALLER_PATH,launcher_dir,
              L"spiderman2k1fix.unified.installing") ||
     !combine(stagegame,SPIDER_INSTALLER_PATH,stage,L"game"))return 0;
  if(GetFileAttributesW(stage)!=INVALID_FILE_ATTRIBUTES) {
    message(L"UNIFIED: unfinished staging exists; refusing to overwrite it");
    return 0;
  }
  for(i=0;i<sizeof(publish)/sizeof(publish[0]);i++){
    if(!combine(dst,SPIDER_INSTALLER_PATH,launcher_dir,publish[i]) ||
       GetFileAttributesW(dst)!=INVALID_FILE_ATTRIBUTES) {
      message(L"UNIFIED: target directory occupied/unreadable: %ls; no automatic migration",
              publish[i]);
      return 0;
    }
  }
  if(!safe_directory(stage,1))return 0;
  if(!safe_directory(stagegame,1))goto abort_stage;
  for(i=0;i<ORIGINAL_COUNT;i++){
    if(!combine(dst,SPIDER_INSTALLER_PATH,stagegame,original_paths[i]) ||
       !iso_copy(iso,parts[i],dst)) {
      message(L"UNIFIED: cannot stage original Wise file %ls",original_paths[i]);
      goto abort_stage;
    }
  }
  if(!combine(exe,SPIDER_INSTALLER_PATH,stagegame,L"SpideyPC.exe") ||
     !verified_retail(exe) ||
     !deploy_payloads_to(stage) ||
     !write_install_receipt(stage) || !write_game_receipt(stage) ||
     !verify_install_receipt(stage) || !verify_game_receipt(stage)){
    message(L"UNIFIED: payload/hash preflight failed; no final files published");
    goto abort_stage;
  }
  for(i=0;i<sizeof(publish)/sizeof(publish[0]);i++){
    if(!combine(src,SPIDER_INSTALLER_PATH,stage,publish[i]) ||
       !combine(dst,SPIDER_INSTALLER_PATH,launcher_dir,publish[i]) ||
       GetFileAttributesW(dst)!=INVALID_FILE_ATTRIBUTES ||
       !MoveFileExW(src,dst,MOVEFILE_WRITE_THROUGH)) {
      message(L"UNIFIED: cannot publish %ls; rolling back",publish[i]);
      goto rollback;
    }
    moved++;
  }
  if(!verify_install_receipt(managed_root()) ||
     !verify_game_receipt(managed_root()) || !verify_payloads()) {
    message(L"UNIFIED: post-publish verification failed; rolling back");
    goto rollback;
  }
  if(!RemoveDirectoryW(stage)) {
    message(L"UNIFIED: published files OK; empty staging folder could not be removed");
  }
  message(L"UNIFIED: installed game/, docs/, linux/, state/; receipts verified");
  return 1;
 rollback:
  while(moved>0){
    moved--;
    if(!combine(src,SPIDER_INSTALLER_PATH,launcher_dir,publish[moved]) ||
       !combine(dst,SPIDER_INSTALLER_PATH,stage,publish[moved]) ||
       GetFileAttributesW(dst)!=INVALID_FILE_ATTRIBUTES ||
       !MoveFileExW(src,dst,MOVEFILE_WRITE_THROUGH)) {
      message(L"UNIFIED: rollback incomplete for %ls; manual recovery required",
              publish[moved]);
      rollback_ok=0;
    }
  }
  if(!rollback_ok)return 0; /* Keep staging for recovery; never guess. */
 abort_stage:
  ok=discard_unified_new_install(stage);
  if(!ok)message(L"UNIFIED: staged files retained; inspect before retrying");
  return 0;
#else

  /* This is the COMPLETE Game Files superset recorded in the original
   * 38,646-byte Wise script of the SHA-verified owner-supplied Setup EXE.
   * One install-size branch omits media.pkr; the other includes it.
   * We include media.pkr unconditionally for offline play, and include
   * texture.dat plus original retail helper files. Spidey.ini was installed
   * into %WIN%,
   * not into the game directory; never mutate a system location.
   * Wise help/DirectX/registry/shortcuts are not needed for first pass.
   * All files MUST reside in the SAME single directory on the user's CD.
   * Original retail ISO installations observed under Wine and Windows 11. */
  enum { REQUIRED_COUNT=ORIGINAL_COUNT };
  DiscEntry *parts[REQUIRED_COUNT];
  const wchar_t *const *needed=original_paths;
  wchar_t staging[SPIDER_INSTALLER_PATH],target[SPIDER_INSTALLER_PATH];
  unsigned i;int ok=0;
  if(!find_wise_sources(iso,parts))return 0;
  if(!combine(staging,SPIDER_INSTALLER_PATH,launcher_dir,
              L"spiderman2001.installing"))return 0;
  if(GetFileAttributesW(game_dir)!=INVALID_FILE_ATTRIBUTES ||
     GetFileAttributesW(staging)!=INVALID_FILE_ATTRIBUTES){
    message(L"INSTALL: target/staging already exists; refuse overwriting user data");
    return 0;
  }
  if(!safe_directory(staging,1))return 0;
  for(i=0;i<REQUIRED_COUNT;i++){
    if(!combine(target,SPIDER_INSTALLER_PATH,staging,needed[i])||
       !iso_copy(iso,parts[i],target)){
      message(L"INSTALL: unable to copy original %ls",needed[i]);goto abort;
    }
    message(L"INSTALL: copied original %ls bytes=%lu",needed[i],parts[i]->bytes);
  }
  if(!combine(target,SPIDER_INSTALLER_PATH,staging,L"SpideyPC.exe")||
     !verified_retail(target))goto abort;
  if(!deploy_payloads_to(staging) || !write_install_receipt(staging) ||
     !write_game_receipt(staging) || !verify_game_receipt(staging)){
    message(L"INSTALL: cannot stage embedded runtimes or both integrity receipts");goto abort;
  }
  if(!MoveFileExW(staging,game_dir,MOVEFILE_WRITE_THROUGH)){
    message(L"INSTALL: cannot publish fully staged directory Win32=%lu",
            GetLastError());goto abort;
  }
  ok=1;
abort:
  if(!ok){
    static const wchar_t *bundled[]={
      L"winmm.dll",
      L"SpiderMan2k1Fix\\SpiderMan2k1Fix.dll",
      L"SpiderMan2k1Fix\\SDL3.dll",
      L"SpiderMan2k1Fix\\SDL3-LICENSE.txt",
      L"SpiderMan2k1Fix\\README.md",
      L"SpiderMan2k1Fix\\CHANGELOG.md",
      L"SpiderMan2k1Fix\\linux\\spiderman-focus-helper",
      L"SpiderMan2k1Fix\\installed-resources.sha256",
      L"SpiderMan2k1Fix\\installed-game.sha256"
    };
    for(i=0;i<REQUIRED_COUNT;i++)
      if(combine(target,SPIDER_INSTALLER_PATH,staging,needed[i]))
        DeleteFileW(target);
    for(i=0;i<sizeof(bundled)/sizeof(bundled[0]);i++)
      if(combine(target,SPIDER_INSTALLER_PATH,staging,bundled[i]))
        DeleteFileW(target);
    if(combine(target,SPIDER_INSTALLER_PATH,staging,L"SpiderMan2k1Fix\\linux"))
      RemoveDirectoryW(target);
    if(combine(target,SPIDER_INSTALLER_PATH,staging,L"SpiderMan2k1Fix"))
      RemoveDirectoryW(target);
    RemoveDirectoryW(staging);
  }
  return ok;
#endif
}
static int resource_bytes(WORD id,const BYTE **data,DWORD *size) {
  HRSRC res=FindResourceW(NULL,MAKEINTRESOURCEW(id),RT_RCDATA);
  HGLOBAL loaded;
  if(!res)return 0;
  loaded=LoadResource(NULL,res);
  if(!loaded)return 0;
  *data=(const BYTE *)LockResource(loaded);*size=SizeofResource(NULL,res);
  return *data&&*size;
}
static int same_file(const wchar_t *dest,const BYTE *buf,DWORD len) {
  HANDLE file;LARGE_INTEGER size;BYTE chunk[SPIDER_INSTALLER_BUFFER];
  DWORD got;DWORD offset=0;
  if(!regular_file(dest))return 0;
  file=CreateFileW(dest,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
  if(file==INVALID_HANDLE_VALUE)return 0;
  if(!GetFileSizeEx(file,&size)||(ULONGLONG)size.QuadPart!=len){CloseHandle(file);return 0;}
  while(offset<len){
    DWORD slice=len-offset>sizeof(chunk)?sizeof(chunk):len-offset;
    if(!ReadFile(file,chunk,slice,&got,NULL)||got!=slice||memcmp(chunk,buf+offset,slice)){
      CloseHandle(file);return 0;
    }
    offset+=slice;
  }
  CloseHandle(file);return 1;
}
/* Write a bundled resource only into a newly created private staging tree.
 * Published installations are changed solely by the explicit, receipt-
 * authenticated --install-only upgrade path, never routine startup. */
static int resource_install(WORD id,const wchar_t *base,const wchar_t *name){
  const BYTE *bytes;DWORD len,done;
  wchar_t dest[SPIDER_INSTALLER_PATH],temp[SPIDER_INSTALLER_PATH];
  HANDLE output;
  if(!resource_bytes(id,&bytes,&len)||
     !combine(dest,SPIDER_INSTALLER_PATH,base,name))return 0;
  if(GetFileAttributesW(dest)!=INVALID_FILE_ATTRIBUTES){
    message(L"INSTALL: refusing existing bundled asset %ls",name);return 0;
  }
  if(_snwprintf(temp,SPIDER_INSTALLER_PATH,L"%ls.new-%lu",
                dest,GetCurrentProcessId())<0)return 0;
  if(GetFileAttributesW(temp)!=INVALID_FILE_ATTRIBUTES)return 0;
  output=CreateFileW(temp,GENERIC_WRITE,0,NULL,CREATE_NEW,
                     FILE_ATTRIBUTE_NORMAL,NULL);
  if(output==INVALID_HANDLE_VALUE)return 0;
  if(!WriteFile(output,bytes,len,&done,NULL)||done!=len){
    CloseHandle(output);DeleteFileW(temp);return 0;
  }
  if(!FlushFileBuffers(output)){CloseHandle(output);DeleteFileW(temp);return 0;}
  CloseHandle(output);
  if(!same_file(temp,bytes,len)){DeleteFileW(temp);return 0;}
  if(!MoveFileExW(temp,dest,MOVEFILE_WRITE_THROUGH)){
    DeleteFileW(temp);return 0;
  }
  message(L"INSTALL: bundled %ls bytes=%lu",name,len);
  return 1;
}
static int resource_verify(WORD id,const wchar_t *base,const wchar_t *name){
  const BYTE *bytes;DWORD len;wchar_t dest[SPIDER_INSTALLER_PATH];
  if(!resource_bytes(id,&bytes,&len)||
     !combine(dest,SPIDER_INSTALLER_PATH,base,name)||
     !same_file(dest,bytes,len)){
    message(L"VERIFY: resource differs from embedded version or is missing: %ls",name);
    return 0;
  }
  return 1;
}
static int deploy_payloads_to(const wchar_t *root){
#ifdef SPIDER_UNIFIED_INSTALL
  wchar_t game[SPIDER_INSTALLER_PATH],docs[SPIDER_INSTALLER_PATH];
  wchar_t linux[SPIDER_INSTALLER_PATH],state[SPIDER_INSTALLER_PATH];
  if(!safe_directory(root,0) ||
     !combine(game,SPIDER_INSTALLER_PATH,root,L"game") || !safe_directory(game,0) ||
     !combine(docs,SPIDER_INSTALLER_PATH,root,L"docs") || !safe_directory(docs,1) ||
     !combine(linux,SPIDER_INSTALLER_PATH,root,L"linux") || !safe_directory(linux,1) ||
     !combine(state,SPIDER_INSTALLER_PATH,root,L"state") || !safe_directory(state,1))
    return 0;
  return resource_install(RES_FIX,game,L"fix.dll") &&
         resource_install(RES_DPI_MANIFEST,game,L"SpideyPC.exe.manifest") &&
         resource_install(RES_SDL3,game,L"SDL3.dll") &&
         resource_install(RES_SDL3_LICENSE,docs,L"SDL3-LICENSE.txt") &&
         resource_install(RES_X11,linux,L"spiderman-focus-helper") &&
         resource_install(RES_README,docs,L"README.md") &&
         resource_install(RES_CHANGELOG,docs,L"CHANGELOG.md") &&
         resource_install(RES_LICENSE,docs,L"LICENSE");
#else

  wchar_t code[SPIDER_INSTALLER_PATH],linux[SPIDER_INSTALLER_PATH];
  if(!safe_directory(root,0) ||
     !combine(code,SPIDER_INSTALLER_PATH,root,L"SpiderMan2k1Fix")||
     !safe_directory(code,1)||
     !combine(linux,SPIDER_INSTALLER_PATH,code,L"linux")||
     !safe_directory(linux,1))return 0;
  return resource_install(RES_WINMM,root,L"winmm.dll") &&
         resource_install(RES_FIX,code,L"SpiderMan2k1Fix.dll") &&
         resource_install(RES_SDL3,code,L"SDL3.dll") &&
         resource_install(RES_SDL3_LICENSE,code,L"SDL3-LICENSE.txt") &&
         resource_install(RES_X11,linux,L"spiderman-focus-helper") &&
         resource_install(RES_README,code,L"README.md") &&
         resource_install(RES_CHANGELOG,code,L"CHANGELOG.md");

#endif
}
static int verify_payloads(void){
#ifdef SPIDER_UNIFIED_INSTALL
  wchar_t docs[SPIDER_INSTALLER_PATH],linux[SPIDER_INSTALLER_PATH];
  if(!safe_directory(game_dir,0) ||
     !combine(docs,SPIDER_INSTALLER_PATH,launcher_dir,L"docs") || !safe_directory(docs,0) ||
     !combine(linux,SPIDER_INSTALLER_PATH,launcher_dir,L"linux") || !safe_directory(linux,0))
    return 0;
  return resource_verify(RES_FIX,game_dir,L"fix.dll") &&
         resource_verify(RES_DPI_MANIFEST,game_dir,L"SpideyPC.exe.manifest") &&
         resource_verify(RES_SDL3,game_dir,L"SDL3.dll") &&
         resource_verify(RES_SDL3_LICENSE,docs,L"SDL3-LICENSE.txt") &&
         resource_verify(RES_X11,linux,L"spiderman-focus-helper") &&
         resource_verify(RES_README,docs,L"README.md") &&
         resource_verify(RES_CHANGELOG,docs,L"CHANGELOG.md") &&
         resource_verify(RES_LICENSE,docs,L"LICENSE");
#else

  wchar_t code[SPIDER_INSTALLER_PATH],linux[SPIDER_INSTALLER_PATH];
  if(!safe_directory(game_dir,0) ||
     !combine(code,SPIDER_INSTALLER_PATH,game_dir,L"SpiderMan2k1Fix")||
     !safe_directory(code,0)||
     !combine(linux,SPIDER_INSTALLER_PATH,code,L"linux")||
     !safe_directory(linux,0))return 0;
  return resource_verify(RES_WINMM,game_dir,L"winmm.dll") &&
         resource_verify(RES_FIX,code,L"SpiderMan2k1Fix.dll") &&
         resource_verify(RES_SDL3,code,L"SDL3.dll") &&
         resource_verify(RES_SDL3_LICENSE,code,L"SDL3-LICENSE.txt") &&
         resource_verify(RES_X11,linux,L"spiderman-focus-helper") &&
         resource_verify(RES_README,code,L"README.md") &&
         resource_verify(RES_CHANGELOG,code,L"CHANGELOG.md");

#endif
}
/* Installer-owned components only: no original game file, save or user INI
 * is ever updated. In unified mode a mismatched fix.dll triggers a verified
 * automatic replacement on ordinary launch; --verify remains read-only. */
#ifdef SPIDER_UNIFIED_INSTALL
#define OWNED_COUNT 8
#else
#define OWNED_COUNT 7
#endif
#ifdef SPIDER_UNIFIED_INSTALL
static const wchar_t *owned_paths[OWNED_COUNT]={
  L"game\\fix.dll",
  L"game\\SDL3.dll",
  L"docs\\SDL3-LICENSE.txt",
  L"linux\\spiderman-focus-helper",
  L"docs\\README.md",
  L"docs\\CHANGELOG.md",
  L"docs\\LICENSE",
  L"game\\SpideyPC.exe.manifest"
};
static const wchar_t *receipt_name=L"state\\installed-resources.sha256";
#else
static const wchar_t *owned_paths[OWNED_COUNT]={
  L"winmm.dll",
  L"SpiderMan2k1Fix\\SpiderMan2k1Fix.dll",
  L"SpiderMan2k1Fix\\SDL3.dll",
  L"SpiderMan2k1Fix\\SDL3-LICENSE.txt",
  L"SpiderMan2k1Fix\\linux\\spiderman-focus-helper",
  L"SpiderMan2k1Fix\\README.md",
  L"SpiderMan2k1Fix\\CHANGELOG.md"
};
static const wchar_t *receipt_name=L"SpiderMan2k1Fix\\installed-resources.sha256";
#endif
static int write_install_receipt(const wchar_t *root){
  wchar_t dest[SPIDER_INSTALLER_PATH],path[SPIDER_INSTALLER_PATH];
  FILE *out=NULL;unsigned i;char hash[65];int ok=0;
  if(!combine(dest,SPIDER_INSTALLER_PATH,root,receipt_name)||
     GetFileAttributesW(dest)!=INVALID_FILE_ATTRIBUTES)return 0;
  out=_wfopen(dest,L"wb");if(!out)return 0;
  if(fprintf(out,"SpiderMan2k1Fix-Resources-v1\n")<0)goto done;
  for(i=0;i<OWNED_COUNT;i++){
    if(!combine(path,SPIDER_INSTALLER_PATH,root,owned_paths[i])||
       !sha256_file(path,hash)||fprintf(out,"%s\n",hash)<0)goto done;
  }
  ok=fflush(out)==0;
done:
  if(fclose(out)!=0)ok=0;
  if(!ok)DeleteFileW(dest);
  return ok;
}
static int verify_install_receipt(const wchar_t *root){
  wchar_t dest[SPIDER_INSTALLER_PATH],path[SPIDER_INSTALLER_PATH];
  FILE *in;char line[160],hash[65];unsigned i;size_t n;
  if(!combine(dest,SPIDER_INSTALLER_PATH,root,receipt_name)||
     !regular_file(dest)){
    if(verify_only_mode)message(L"VERIFY: resource receipt missing or unsafe: %ls",receipt_name);
    return 0;
  }
  in=_wfopen(dest,L"rb");
  if(!in){
    if(verify_only_mode)message(L"VERIFY: cannot read resource receipt: %ls",receipt_name);
    return 0;
  }
  if(!fgets(line,sizeof(line),in)||
     strcmp(line,"SpiderMan2k1Fix-Resources-v1\n")){
    if(verify_only_mode)message(L"VERIFY: invalid resource receipt header: %ls",receipt_name);
    fclose(in);return 0;
  }
  for(i=0;i<OWNED_COUNT;i++){
    if(!fgets(line,sizeof(line),in)){
      if(verify_only_mode)message(L"VERIFY: missing resource hash for %ls",owned_paths[i]);
      fclose(in);return 0;
    }
    n=strcspn(line,"\r\n");line[n]=0;
    if(n!=64 || !combine(path,SPIDER_INSTALLER_PATH,root,owned_paths[i])){
      if(verify_only_mode)message(L"VERIFY: invalid resource hash or path: %ls",owned_paths[i]);
      fclose(in);return 0;
    }
    if(!regular_file(path)||!sha256_file(path,hash)){
      if(verify_only_mode)message(L"VERIFY: resource missing, unsafe or unreadable: %ls",owned_paths[i]);
      fclose(in);return 0;
    }
    if(strcmp(line,hash)){
      if(verify_only_mode)message(L"VERIFY: resource hash mismatch: %ls",owned_paths[i]);
      fclose(in);return 0;
    }
  }
  if(fgetc(in)!=EOF){
    if(verify_only_mode)message(L"VERIFY: unexpected trailing data in %ls",receipt_name);
    fclose(in);return 0;
  }
  fclose(in);return 1;
}
/* A previous installer-owned DLL may have been replaced by an older test
 * build or by a third-party binary. Only installer-owned DLL slots may
 * differ; all other project files must match the recorded prior receipt.
 * Unified game/fix.dll is not retained as a permanent backup.
 * A missing/invalid receipt cannot authorize adoption of an installation.
 * This relaxed check is NEVER used for --verify or original game files.
 */
static int verify_install_receipt_allow_unknown_dll(const wchar_t *root){
  wchar_t dest[SPIDER_INSTALLER_PATH],path[SPIDER_INSTALLER_PATH];
  FILE *in;char line[160],hash[65];unsigned i;size_t n;
  if(!combine(dest,SPIDER_INSTALLER_PATH,root,receipt_name)){
    message(L"RECEIPT: resource receipt path too long: %ls",receipt_name);return 0;
  }
  if(!regular_file(dest)){
    message(L"RECEIPT: resource receipt missing or unsafe: %ls",receipt_name);return 0;
  }
  in=_wfopen(dest,L"rb");
  if(!in){message(L"RECEIPT: cannot read resource receipt: %ls",receipt_name);return 0;}
  if(!fgets(line,sizeof(line),in)||
     strcmp(line,"SpiderMan2k1Fix-Resources-v1\n")){
    message(L"RECEIPT: invalid resource receipt header: %ls",receipt_name);
    fclose(in);return 0;
  }
  for(i=0;i<OWNED_COUNT;i++){
    DWORD attr;
    if(!fgets(line,sizeof(line),in)){
#ifdef SPIDER_UNIFIED_INSTALL
      /* Older verified unified installations have seven hashes and NO
       * manifest. Only the explicit --install-only path accepts this
       * predecessor; --verify remains strict about all eight resources.
       * Never claim a preexisting unknown manifest as an old installation. */
      if(i==OWNED_COUNT-1u &&
         combine(path,SPIDER_INSTALLER_PATH,root,owned_paths[i])) {
        DWORD old=GetFileAttributesW(path);
        if(old==INVALID_FILE_ATTRIBUTES &&
           GetLastError()==ERROR_FILE_NOT_FOUND){fclose(in);return 1;}
      }
#endif
      message(L"RECEIPT: missing resource hash for %ls (entry %u of %u)",
              owned_paths[i],i+1u,(unsigned)OWNED_COUNT);
      fclose(in);return 0;
    }
    n=strcspn(line,"\r\n");line[n]=0;
    if(n!=64 || strspn(line,"0123456789abcdef")!=64 ||
       !combine(path,SPIDER_INSTALLER_PATH,root,owned_paths[i])){
      message(L"RECEIPT: invalid resource hash or path: %ls (entry %u)",
              owned_paths[i],i+1u);
      fclose(in);return 0;
    }
    attr=GetFileAttributesW(path);
    if(owned_runtime_dll(i) && attr==INVALID_FILE_ATTRIBUTES &&
       GetLastError()==ERROR_FILE_NOT_FOUND){
      message(L"UPGRADE: missing installer-owned runtime DLL %ls; eligible for repair if all receipts pass",
              owned_paths[i]);
      continue;
    }
    if(!regular_file(path) || !sha256_file(path,hash)){
      message(L"RECEIPT: resource missing, unsafe or unreadable: %ls",owned_paths[i]);
      fclose(in);return 0;
    }
    if(strcmp(line,hash)){
      if(!owned_runtime_dll(i))
        message(L"RECEIPT: non-DLL resource hash mismatch: %ls",owned_paths[i]);
      if(!owned_runtime_dll(i)){fclose(in);return 0;}
      message(L"UPGRADE: unknown installer-owned DLL %ls; eligible for replacement if all receipts pass",
              owned_paths[i]);
    }
  }
  if(fgetc(in)!=EOF){
    message(L"RECEIPT: unexpected trailing data in %ls",receipt_name);
    fclose(in);return 0;
  }
  fclose(in);return 1;
}
/* Independent immutable snapshot of the original eight Wise files.
 * These hashes describe the actual owner-supplied retail ISO; only the
 * original EXE has an independently known retail SHA-256 reference. */
#ifdef SPIDER_UNIFIED_INSTALL
static const wchar_t *game_receipt_name=L"state\\installed-game.sha256";
#else
static const wchar_t *game_receipt_name=L"SpiderMan2k1Fix\\installed-game.sha256";
#endif
static int game_file_info(const wchar_t *path,ULONGLONG *bytes,char hash[65]){
  WIN32_FILE_ATTRIBUTE_DATA attr;ULARGE_INTEGER size;
  if(!regular_file(path) ||
     !GetFileAttributesExW(path,GetFileExInfoStandard,&attr))return 0;
  size.LowPart=attr.nFileSizeLow;size.HighPart=attr.nFileSizeHigh;
  if(!sha256_file(path,hash))return 0;
  *bytes=size.QuadPart;return 1;
}
/* CREATE_NEW + no replace: enrollment can only add a missing receipt.
 * Interrupted creation leaves at most a distinct .new-PID file. */
static int write_game_receipt(const wchar_t *root){
  wchar_t dest[SPIDER_INSTALLER_PATH],temp[SPIDER_INSTALLER_PATH];
  wchar_t path[SPIDER_INSTALLER_PATH];
  char content[ORIGINAL_COUNT*100+64],hash[65];
  size_t used;ULONGLONG bytes;unsigned i;
  HANDLE file=INVALID_HANDLE_VALUE;DWORD written=0;
  int n,ok=0;
  if(!combine(dest,SPIDER_INSTALLER_PATH,root,game_receipt_name) ||
     GetFileAttributesW(dest)!=INVALID_FILE_ATTRIBUTES)return 0;
  n=snprintf(content,sizeof(content),"SpiderMan2k1Fix-Game-v1\n");
  if(n<0||(size_t)n>=sizeof(content))return 0;
  used=(size_t)n;
  for(i=0;i<ORIGINAL_COUNT;i++){
    if(!original_installed_path(path,SPIDER_INSTALLER_PATH,root,original_paths[i])||
       !game_file_info(path,&bytes,hash))return 0;
    n=snprintf(content+used,sizeof(content)-used,"%llu %s\n",
               (unsigned long long)bytes,hash);
    if(n<0||(size_t)n>=sizeof(content)-used)return 0;
    used+=(size_t)n;
  }
  n=_snwprintf(temp,SPIDER_INSTALLER_PATH,L"%ls.new-%lu",dest,GetCurrentProcessId());
  if(n<0||(size_t)n>=SPIDER_INSTALLER_PATH)return 0;
  file=CreateFileW(temp,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
  if(file==INVALID_HANDLE_VALUE)return 0;
  if(WriteFile(file,content,(DWORD)used,&written,NULL) && written==used &&
     FlushFileBuffers(file))ok=1;
  CloseHandle(file);
  if(ok && MoveFileExW(temp,dest,MOVEFILE_WRITE_THROUGH))return 1;
  DeleteFileW(temp);return 0;
}
static int verify_game_receipt(const wchar_t *root){
  wchar_t dest[SPIDER_INSTALLER_PATH],path[SPIDER_INSTALLER_PATH];
  char line[160],expected[65],actual[65],extra;
  unsigned long long size;ULONGLONG installed_bytes;
  unsigned i;FILE *in;int good=0;
  if(!combine(dest,SPIDER_INSTALLER_PATH,root,game_receipt_name)||
     !regular_file(dest)){
    if(verify_only_mode)message(L"VERIFY: game receipt missing or unsafe: %ls",game_receipt_name);
    return 0;
  }
  in=_wfopen(dest,L"rb");
  if(!in){
    if(verify_only_mode)message(L"VERIFY: cannot read game receipt: %ls",game_receipt_name);
    return 0;
  }
  if(!fgets(line,sizeof(line),in) ||
     strcmp(line,"SpiderMan2k1Fix-Game-v1\n")){
    if(verify_only_mode)message(L"VERIFY: invalid game receipt header: %ls",game_receipt_name);
    goto done;
  }
  for(i=0;i<ORIGINAL_COUNT;i++){
    if(!fgets(line,sizeof(line),in) ||
       sscanf(line,"%llu %64[0-9a-f] %c",&size,expected,&extra)!=2 ||
       strlen(expected)!=64 ||
       !original_installed_path(path,SPIDER_INSTALLER_PATH,root,original_paths[i]) ||
       !game_file_info(path,&installed_bytes,actual) ||
       installed_bytes!=(ULONGLONG)size || strcmp(expected,actual)){
      message(L"VERIFY: original game file missing/altered: %ls",original_paths[i]);
      goto done;
    }
  }
  if(fgetc(in)==EOF)good=1;
  else if(verify_only_mode)message(L"VERIFY: unexpected trailing data in %ls",game_receipt_name);
done:
  fclose(in);return good;
}
/* Enroll an installation made by the previous 2.0 prototype only when
 * the user's ORIGINAL adjacent ISO/CUE is available. Every installed
 * game byte is compared to its CD counterpart, never to a self-generated
 * hash of an unverified existing directory. Never rewrite any game file. */
#ifndef SPIDER_UNIFIED_INSTALL
static int enroll_game_receipt_from_disc(void){
  wchar_t disc[SPIDER_INSTALLER_PATH],path[SPIDER_INSTALLER_PATH];
  wchar_t receipt[SPIDER_INSTALLER_PATH];
  DiscImage iso;DiscEntry *parts[ORIGINAL_COUNT];
  char cdhash[65],filehash[65];ULONGLONG installed_bytes;
  unsigned i;int scan,ok=0;
  if(!combine(receipt,SPIDER_INSTALLER_PATH,managed_root(),game_receipt_name))return 0;
  if(GetFileAttributesW(receipt)!=INVALID_FILE_ATTRIBUTES){
    message(L"VERIFY: game receipt already exists; refusing replacement");return 0;
  }
  scan=find_adjacent_disc(disc,SPIDER_INSTALLER_PATH);
  if(scan!=1){
    message(L"ENROLL: place exactly one original ISO/CUE beside launcher and retry --install-only (state=%d)",scan);
    return 0;
  }
  message(L"ENROLL: checking existing eight game files against original ISO/CUE");
  if(!iso_open(&iso,disc,NULL)){iso_close(&iso);return 0;}
  if(!find_wise_sources(&iso,parts))goto done;
  for(i=0;i<ORIGINAL_COUNT;i++){
    if(!combine(path,SPIDER_INSTALLER_PATH,game_dir,original_paths[i])||
       !game_file_info(path,&installed_bytes,filehash) ||
       installed_bytes!=parts[i]->bytes ||
       !sha256_iso_entry(&iso,parts[i],cdhash) ||
       strcmp(filehash,cdhash) ||
       (i==0 && strcmp(cdhash,retail_sha))){
      message(L"ENROLL: original file mismatch or unreadable: %ls; no changes made",
              original_paths[i]);
      goto done;
    }
  }
  if(!write_game_receipt(managed_root())){
    message(L"ENROLL: cannot publish immutable game receipt; no game files touched");
    goto done;
  }
  ok=verify_game_receipt(managed_root());
  if(ok)message(L"ENROLL: OK eight original game files match CD, game receipt written");
done:
  iso_close(&iso);
  return ok;
}
#endif /* legacy receipt enrollment intentionally disabled */
static void discard_upgrade_staging(const wchar_t *staging){
#ifdef SPIDER_UNIFIED_INSTALL
  wchar_t file[SPIDER_INSTALLER_PATH],dir[SPIDER_INSTALLER_PATH];
  static const wchar_t *files[]={
    L"game\\fix.dll",L"game\\SDL3.dll",
    L"docs\\SDL3-LICENSE.txt",L"linux\\spiderman-focus-helper",
    L"docs\\README.md",L"docs\\CHANGELOG.md",L"docs\\LICENSE",
    L"game\\SpideyPC.exe.manifest",
    L"state\\installed-resources.sha256",
    L"previous-bak-0" /* private rollback slot for replaced fix.dll */
  };
  static const wchar_t *folders[]={
    L"state",L"docs",L"linux",L"game"
  };
  unsigned i;
  for(i=0;i<sizeof(files)/sizeof(files[0]);i++)
    if(combine(file,SPIDER_INSTALLER_PATH,staging,files[i]))DeleteFileW(file);
  for(i=0;i<sizeof(folders)/sizeof(folders[0]);i++)
    if(combine(dir,SPIDER_INSTALLER_PATH,staging,folders[i]))RemoveDirectoryW(dir);
  RemoveDirectoryW(staging);
#else

  wchar_t path[SPIDER_INSTALLER_PATH];unsigned i;
  for(i=0;i<OWNED_COUNT;i++){
    if(combine(path,SPIDER_INSTALLER_PATH,staging,owned_paths[i]))
      DeleteFileW(path);
  }
  if(combine(path,SPIDER_INSTALLER_PATH,staging,receipt_name))
    DeleteFileW(path);
  if(combine(path,SPIDER_INSTALLER_PATH,staging,L"SpiderMan2k1Fix\\linux"))
    RemoveDirectoryW(path);
  if(combine(path,SPIDER_INSTALLER_PATH,staging,L"SpiderMan2k1Fix"))
    RemoveDirectoryW(path);
  RemoveDirectoryW(staging);

#endif
}
/* Upgrade only the installer-owned project files and receipt.
 * Original game EXE/assets, saves and INI remain immutable. Require trusted
 * prior receipts and verify staged bytes before changing anything.
 *
 * Unified fix.dll: hold old bytes ONLY in the private rollback staging
 * slot, then discard after success. Never create or touch fix.dll.bak.
 * Other DLLs retain legacy .bak behavior. Non-DLL assets and receipt use
 * transient .bak for rollback and may never overwrite foreign content.
 */
static int upgrade_recognized_payloads(void){
  static const WORD resource_ids[OWNED_COUNT]={
#ifdef SPIDER_UNIFIED_INSTALL
    RES_FIX,RES_SDL3,RES_SDL3_LICENSE,RES_X11,RES_README,
    RES_CHANGELOG,RES_LICENSE,RES_DPI_MANIFEST
#else
    RES_WINMM,RES_FIX,RES_SDL3,RES_SDL3_LICENSE,RES_X11,
    RES_README,RES_CHANGELOG
#endif
  };
  wchar_t staging[SPIDER_INSTALLER_PATH];
  wchar_t src[SPIDER_INSTALLER_PATH],dst[SPIDER_INSTALLER_PATH];
  wchar_t backup[SPIDER_INSTALLER_PATH],previous[SPIDER_INSTALLER_PATH];
  const wchar_t *all_paths[OWNED_COUNT+1];
  int changed[OWNED_COUNT+1]={0};
  int moved_original[OWNED_COUNT+1]={0};
  int installed_new[OWNED_COUNT+1]={0};
  int stashed_old_bak[OWNED_COUNT+1]={0};
  unsigned i,k,n=OWNED_COUNT+1,changes=0u;
  int rollback_ok=1;
  const BYTE *bytes=NULL;DWORD len=0;
  if(!verify_install_receipt(managed_root()) &&
     !verify_install_receipt_allow_unknown_dll(managed_root())){
    message(L"UPGRADE: missing/invalid prior receipt or modified non-DLL runtime; refusing any overwrite");
    return 0;
  }
  /* The original game receipt must be valid before even staging a DLL. */
  if(!verify_game_receipt(managed_root())){
    message(L"UPGRADE: original game receipt invalid; refusing project runtime update");
    return 0;
  }
  for(i=0;i<OWNED_COUNT;i++)all_paths[i]=owned_paths[i];
  all_paths[OWNED_COUNT]=receipt_name;
  if(!combine(staging,SPIDER_INSTALLER_PATH,launcher_dir,
              L"SpiderMan2k1Fix.updating") ||
     GetFileAttributesW(staging)!=INVALID_FILE_ATTRIBUTES){
    message(L"UPGRADE: pre-existing or inaccessible staging directory; refusing update");
    return 0;
  }
  if(!safe_directory(staging,1))return 0;
#ifdef SPIDER_UNIFIED_INSTALL
  { wchar_t game[SPIDER_INSTALLER_PATH];
    if(!combine(game,SPIDER_INSTALLER_PATH,staging,L"game") ||
       !safe_directory(game,1)){ discard_upgrade_staging(staging); return 0; }
  }
#endif
  if(!deploy_payloads_to(staging)||!write_install_receipt(staging)){
    message(L"UPGRADE: new bundled payload cannot be staged");
    discard_upgrade_staging(staging);return 0;
  }
  /* Determine differences from the bytes embedded in THIS launcher.
   * A new launcher may carry a newer DLL but identical SDL3/README.
   * Preserve .bak for an unchanged DLL instead of gratuitously rotating it. */
  for(i=0;i<OWNED_COUNT;i++){
    if(!combine(dst,SPIDER_INSTALLER_PATH,managed_root(),all_paths[i])||
       !resource_bytes(resource_ids[i],&bytes,&len))goto abort_staging;
    changed[i]=!same_file(dst,bytes,len);
    if(changed[i])++changes;
  }
  if(!changes){
    discard_upgrade_staging(staging);
    return verify_payloads() && verify_install_receipt(managed_root());
  }
  changed[OWNED_COUNT]=1; /* refresh receipt after component changes */
  /* All destination and backup paths are checked BEFORE any mutation.
   * A directory, symlink/reparse point or unexpected old backup is never
   * overwritten by these DLL-only replacement rules. */
  for(i=0;i<n;i++){
    DWORD attr,bak_attr;
    if(!changed[i])continue;
    if(!combine(dst,SPIDER_INSTALLER_PATH,managed_root(),all_paths[i])||
       _snwprintf(backup,SPIDER_INSTALLER_PATH,L"%ls.bak",dst)<0)
      goto abort_staging;
    attr=GetFileAttributesW(dst);
    if(attr==INVALID_FILE_ATTRIBUTES){
      int allow_missing=owned_runtime_dll(i);
#ifdef SPIDER_UNIFIED_INSTALL
      /* The new manifest is the ONLY allowed absent non-DLL resource
       * when upgrading a receipt-authenticated seven-resource install. */
      if(i==OWNED_COUNT-1u)allow_missing=1;
#endif
      if(!allow_missing || GetLastError()!=ERROR_FILE_NOT_FOUND){
        message(L"UPGRADE: missing non-DLL resource or inaccessible file %ls",all_paths[i]);
        goto abort_staging;
      }
    }else if(!regular_file(dst)){
      message(L"UPGRADE: unsafe original destination %ls",all_paths[i]);
      goto abort_staging;
    }
    if(replace_fix_without_backup(i)){
      /* This slot is unique to a private, newly created staging directory.
       * Any older game/fix.dll.bak is left untouched. */
      if(_snwprintf(previous,SPIDER_INSTALLER_PATH,
                    L"%ls\\previous-bak-%u",staging,i)<0 ||
         GetFileAttributesW(previous)!=INVALID_FILE_ATTRIBUTES ||
         GetLastError()!=ERROR_FILE_NOT_FOUND)goto abort_staging;
      continue;
    }
    bak_attr=GetFileAttributesW(backup);
    if(bak_attr!=INVALID_FILE_ATTRIBUTES){
      if(!owned_runtime_dll(i) || !regular_file(backup)){
        message(L"UPGRADE: existing non-DLL or unsafe backup %ls; refusing overwrite",backup);
        goto abort_staging;
      }
    }else if(GetLastError()!=ERROR_FILE_NOT_FOUND){
      message(L"UPGRADE: cannot inspect prior backup %ls",backup);
      goto abort_staging;
    }
  }
  for(i=0;i<n;i++){
    DWORD old_attr,bak_attr;
    if(!changed[i])continue;
    if(!combine(src,SPIDER_INSTALLER_PATH,staging,all_paths[i])||
       !combine(dst,SPIDER_INSTALLER_PATH,managed_root(),all_paths[i])||
       _snwprintf(backup,SPIDER_INSTALLER_PATH,L"%ls.bak",dst)<0||
       _snwprintf(previous,SPIDER_INSTALLER_PATH,L"%ls\\previous-bak-%u",
                 staging,i)<0)break;
    old_attr=GetFileAttributesW(dst);
    bak_attr=GetFileAttributesW(backup);
    if(!replace_fix_without_backup(i) &&
       owned_runtime_dll(i) && old_attr!=INVALID_FILE_ATTRIBUTES &&
       bak_attr!=INVALID_FILE_ATTRIBUTES){
      /* Preserve existing .bak until all replacements succeed. */
      if(!MoveFileExW(backup,previous,MOVEFILE_WRITE_THROUGH)){
        message(L"UPGRADE: cannot stage old DLL backup %ls (Win32=%lu)",
                all_paths[i],GetLastError());
        break;
      }
      stashed_old_bak[i]=1;
    }
    if(old_attr!=INVALID_FILE_ATTRIBUTES){
      const wchar_t *rollback_slot=replace_fix_without_backup(i)?previous:backup;
      if(!MoveFileExW(dst,rollback_slot,MOVEFILE_WRITE_THROUGH)){
        message(L"UPGRADE: cannot stage previous %ls (Win32=%lu)",
                all_paths[i],GetLastError());
        break;
      }
      moved_original[i]=1;
      if(replace_fix_without_backup(i))
        message(L"UPGRADE: replacing game\\fix.dll; temporary rollback only, no .bak");
      else if(owned_runtime_dll(i))
        message(L"UPGRADE: previous DLL %ls saved as .bak (older .bak replaced)",
                all_paths[i]);
    }
    if(!MoveFileExW(src,dst,MOVEFILE_WRITE_THROUGH)){
      message(L"UPGRADE: cannot publish %ls (Win32=%lu)",
              all_paths[i],GetLastError());
      break;
    }
    installed_new[i]=1;
  }
  /* Do not discard the temporary fix.dll rollback copy until BOTH the
   * newly installed resources and their new authenticated receipt verify.
   * On any post-publish mismatch restore the old project files and receipt. */
  if(i==n && (!verify_payloads() ||
              !verify_install_receipt(managed_root()))) {
    message(L"UPGRADE: post-publish verification failed; rolling back project resources");
    i=0; /* enter the same reverse-order transaction rollback below */
  }
  if(i<n){
    for(k=n;k>0;k--){
      unsigned j=k-1;
      if(!changed[j] || (!installed_new[j] && !moved_original[j] &&
                          !stashed_old_bak[j]))continue;
      if(!combine(dst,SPIDER_INSTALLER_PATH,managed_root(),all_paths[j])||
         _snwprintf(backup,SPIDER_INSTALLER_PATH,L"%ls.bak",dst)<0||
         _snwprintf(previous,SPIDER_INSTALLER_PATH,L"%ls\\previous-bak-%u",
                   staging,j)<0){
        rollback_ok=0;continue;
      }
      if(installed_new[j] && !DeleteFileW(dst)){
        message(L"UPGRADE: ROLLBACK FAILED removing replacement %ls",all_paths[j]);
        rollback_ok=0;continue;
      }
      if(moved_original[j] &&
         !MoveFileExW(replace_fix_without_backup(j)?previous:backup,
                      dst,MOVEFILE_WRITE_THROUGH)){
        message(L"UPGRADE: ROLLBACK FAILED for %ls; backup retained",all_paths[j]);
        rollback_ok=0;continue;
      }
      if(stashed_old_bak[j] &&
         !MoveFileExW(previous,backup,MOVEFILE_WRITE_THROUGH)){
        message(L"UPGRADE: ROLLBACK FAILED restoring prior DLL backup %ls",all_paths[j]);
        rollback_ok=0;
      }
    }
    /* Never delete the private rollback material if an error left
     * an original file or previous .bak stranded in staging. */
    if(rollback_ok)discard_upgrade_staging(staging);
    else message(L"UPGRADE: incomplete rollback; staging retained for recovery");
    return 0;
  }
  for(i=0;i<n;i++){
    if(!changed[i])continue;
    if(replace_fix_without_backup(i)){
      /* The old fix.dll has no value once the new runtime and receipt are
       * committed. Discard it; never create or rotate a permanent .bak. */
      if(moved_original[i] &&
         _snwprintf(previous,SPIDER_INSTALLER_PATH,
                    L"%ls\\previous-bak-%u",staging,i)>=0 &&
         !DeleteFileW(previous))
        message(L"UPGRADE: warning could not discard temporary fix.dll rollback copy");
      continue;
    }
    if(owned_runtime_dll(i)){
      /* Other managed DLLs retain their one-backup policy. */
      if(!stashed_old_bak[i])continue;
      if(_snwprintf(previous,SPIDER_INSTALLER_PATH,
                    L"%ls\\previous-bak-%u",staging,i)<0)continue;
      if(!DeleteFileW(previous))
        message(L"UPGRADE: obsolete prior DLL backup still present %ls",previous);
      continue;
    }
    if(!combine(dst,SPIDER_INSTALLER_PATH,managed_root(),all_paths[i])||
       _snwprintf(backup,SPIDER_INSTALLER_PATH,L"%ls.bak",dst)<0)
      continue;
    if(moved_original[i] && !DeleteFileW(backup))
      message(L"UPGRADE: previous backup still present: %ls",backup);
  }
  discard_upgrade_staging(staging);
#ifdef SPIDER_UNIFIED_INSTALL
  message(L"UPGRADE: bundled resources updated; original game/INI/saves unchanged");
#else
  message(L"UPGRADE: bundled runtimes updated; previous DLL saved as .bak; original game/INI/saves unchanged");
#endif
  return verify_payloads() && verify_install_receipt(managed_root());
 abort_staging:
  discard_upgrade_staging(staging);
  return 0;
}
/* Preserve independent evidence of an actual game-process exception.
 * The next ordinary launch truncates SpiderMan2k1Fix.log, which otherwise
 * irreversibly erases the first-failure evidence. Never overwrite an older
 * crash record or treat an unchanged, stale game log as new evidence. */
static void preserve_crashed_game_log(
    DWORD code,const wchar_t *runtime_log,
    const WIN32_FILE_ATTRIBUTE_DATA *before,int existed){
  WIN32_FILE_ATTRIBUTE_DATA after;
  wchar_t target[SPIDER_INSTALLER_PATH];
  if((code&0xC0000000UL)!=0xC0000000UL)return;
  message(L"LAUNCH: child exception status=0x%08lX (Windows NTSTATUS; inspect runtime diagnostics)",
          (unsigned long)code);
  if(!GetFileAttributesExW(runtime_log,GetFileExInfoStandard,&after) ||
     (after.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) ||
     (existed &&
       CompareFileTime(&before->ftLastWriteTime,&after.ftLastWriteTime)==0 &&
       before->nFileSizeLow==after.nFileSizeLow &&
       before->nFileSizeHigh==after.nFileSizeHigh)){
    message(L"LAUNCH: no fresh game runtime log; no crash snapshot copied");
    return;
  }
  if(!combine(target,SPIDER_INSTALLER_PATH,launcher_dir,
              L"SpiderMan2k1Fix_failed-launch.log"))return;
  if(CopyFileW(runtime_log,target,TRUE))
    message(L"LAUNCH: failed-run runtime log preserved as SpiderMan2k1Fix_failed-launch.log");
  else if(GetLastError()==ERROR_FILE_EXISTS)
    message(L"LAUNCH: previous failed-run log already preserved; not overwritten");
  else
    message(L"LAUNCH: cannot preserve failed-run log Win32=%lu",GetLastError());
}
/* Experimental launcher-only path. Never compile it into the currently
 * released WinMM installer. The original retail EXE is SHA checked before
 * the Windows loader begins its import resolution.
 *
 * NOTE: This is a launch mechanism, not a substitute for the validated
 * multi-directory game/state/docs installation protocol. */
#ifdef SPIDER_UNIFIED_INSTALL
/* Windows compatibility layers are applied at PROCESS STARTUP, before the
 * game creates its HWND. The existing external game manifest is not enough
 * on every Windows 11 installation. Never change the registry or the
 * original retail EXE; the shim is inherited by the child only. */
static int spider_compat_has_token(const wchar_t *layers,const wchar_t *name) {
  const wchar_t *p=layers;size_t size=wcslen(name);
  if(!p)return 0;
  while(*p) {
    const wchar_t *first;
    size_t count;
    while(*p==L' ' || *p==L'\t' || *p==L';')++p;
    first=p;
    while(*p && *p!=L' ' && *p!=L'\t' && *p!=L';')++p;
    count=(size_t)(p-first);
    if(count==size && _wcsnicmp(first,name,size)==0)return 1;
  }
  return 0;
}
static int launch_unified_game(int verify_exe) {
  wchar_t path[SPIDER_INSTALLER_PATH],cmd[SPIDER_INSTALLER_PATH+4];
  wchar_t runtime_log[SPIDER_INSTALLER_PATH],first_ini[SPIDER_INSTALLER_PATH];
  wchar_t old_launcher[SPIDER_INSTALLER_PATH];
  wchar_t old_compat[SPIDER_INSTALLER_PATH],child_compat[SPIDER_INSTALLER_PATH];
  wchar_t old_state_gate[SPIDER_INSTALLER_PATH];
  STARTUPINFOW si;PROCESS_INFORMATION pi;
  WIN32_FILE_ATTRIBUTE_DATA log_before;
  DWORD exit_code=1,old_len=0,previous_last_error=0,compat_len=0;
  int had_launcher=0,had_prior_log=0,launched=0,ok=0;
  int had_compat=0,compat_changed=0;
  int first_run_auto_log=0;
  int had_state_gate=0,state_gate_changed=0,state_gate_enabled=0;
  DWORD state_gate_len=0;
  (void)verify_exe; /* Authenticated game EXE is always mandatory in unified mode. */
  if(!combine(path,SPIDER_INSTALLER_PATH,game_dir,L"SpideyPC.exe") ||
     !combine(runtime_log,SPIDER_INSTALLER_PATH,launcher_dir,
              L"SpiderMan2k1Fix.log") ||
     !combine(first_ini,SPIDER_INSTALLER_PATH,launcher_dir,
              L"SpiderMan2k1Fix.ini"))return 0;
  if(!verified_retail(path)) {
    message(L"UNIFIED: unsupported or altered SpideyPC.exe; no game launch");
    return 0;
  }
  if(!resource_verify(RES_FIX,game_dir,L"fix.dll")) {
    message(L"UNIFIED: fix.dll missing or differs from the installed launcher payload");
    return 0;
  }
  if(!resource_verify(RES_DPI_MANIFEST,game_dir,L"SpideyPC.exe.manifest")) {
    message(L"UNIFIED: system-DPI manifest absent or altered; refusing unprotected screen geometry");
    return 0;
  }
  /* First-run diagnostics append beside the launcher. Never follow a
   * pre-existing junction/symlink or attempt to log into a directory. */
  {
    DWORD attr=GetFileAttributesW(runtime_log);
    if(attr!=INVALID_FILE_ATTRIBUTES &&
       (attr&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))){
      message(L"FIRST-RUN-LOG: unsafe existing log path; refusing launch");
      return 0;
    }
  }
  old_len=GetEnvironmentVariableW(L"SPIDERMAN2K1FIX_LAUNCHER_DIR",
                                  old_launcher,SPIDER_INSTALLER_PATH);
  previous_last_error=GetLastError();
  if(old_len>=SPIDER_INSTALLER_PATH)return 0;
  had_launcher=old_len>0 || previous_last_error!=ERROR_ENVVAR_NOT_FOUND;
  /* Explicitly avoid a process-unaware compatibility override: this game
   * mixes physical DirectDraw buffers and Win32 HWND geometry. Preserve all
   * unrelated compatibility flags, and restore the parent's environment
   * immediately after the child is successfully created. */
  compat_len=GetEnvironmentVariableW(L"__COMPAT_LAYER",old_compat,
                                   SPIDER_INSTALLER_PATH);
  previous_last_error=GetLastError();
  if(compat_len>=SPIDER_INSTALLER_PATH)return 0;
  had_compat=compat_len>0 || previous_last_error!=ERROR_ENVVAR_NOT_FOUND;
  if(!compat_len)old_compat[0]=0;
  if(spider_compat_has_token(old_compat,L"DPIUNAWARE") ||
     spider_compat_has_token(old_compat,L"GDIDPISCALING")) {
    message(L"DPI-LAUNCH: conflicting inherited DPI-unaware compatibility override; refusing unsafe geometry");
    return 0;
  }
  if(!spider_compat_has_token(old_compat,L"HIGHDPIAWARE")) {
    size_t existing=wcslen(old_compat),addition=wcslen(L"HIGHDPIAWARE");
    if(existing+addition+2u>=SPIDER_INSTALLER_PATH)return 0;
    wcscpy(child_compat,old_compat);
    if(existing)wcscat(child_compat,L" ");
    wcscat(child_compat,L"HIGHDPIAWARE");
    if(!SetEnvironmentVariableW(L"__COMPAT_LAYER",child_compat))
      return 0;
    compat_changed=1;
  }
  if(!SetEnvironmentVariableW(L"SPIDERMAN2K1FIX_LAUNCHER_DIR",launcher_dir))
    goto restore_environment;
  memset(&si,0,sizeof(si));memset(&pi,0,sizeof(pi));si.cb=sizeof(si);
  if(_snwprintf(cmd,sizeof(cmd)/sizeof(cmd[0]),L"\"%ls\"",path)<0)
    goto restore_environment;
  had_prior_log=GetFileAttributesExW(
    runtime_log,GetFileExInfoStandard,&log_before)!=0;
  /* A fresh first-session log must NOT append to any stale diagnostic.
   * Prepare it BEFORE the game starts, so the runtime can append its first
   * startup messages to the launcher's pre-game FIRST-RUN-LOG line.
   * Later Log=1 sessions are truncated by the core at their first log line.
   * Do not touch existing INI: [Debug] Log remains user-controlled. */
  first_run_auto_log=SpiderFirstRunLog_IniMissingW(first_ini);
  if(first_run_auto_log){
    FILE *startup=_wfopen(runtime_log,L"wb");
    if(startup){
      int wrote=fprintf(startup,
        "FIRST-RUN-LOG: initial launcher startup; effective Log=1 for this session only; persistent INI default Log=0\r\n");
      if(wrote<0 || fflush(startup)!=0)
        message(L"FIRST-RUN-LOG: warning could not flush startup diagnostics");
      if(fclose(startup)!=0)
        message(L"FIRST-RUN-LOG: warning could not close startup diagnostics");
    }else{
      message(L"FIRST-RUN-LOG: warning cannot open SpiderMan2k1Fix.log");
    }
    message(L"FIRST-RUN-LOG: first game session; diagnostic log automatic, subsequent sessions use user INI Log value");
  }
  /* Experimental timer lease: explicitly opt in, only in the authenticated
   * unified child. Overwrite inherited values even when disabled. */
  SetLastError(ERROR_SUCCESS);
  state_gate_len=GetEnvironmentVariableW(L"SPIDERMAN2K1FIX_STATE_TIMER_GATE",
                                        old_state_gate,SPIDER_INSTALLER_PATH);
  previous_last_error=GetLastError();
  if(state_gate_len>=SPIDER_INSTALLER_PATH)goto restore_environment;
  had_state_gate=state_gate_len>0 || previous_last_error!=ERROR_ENVVAR_NOT_FOUND;
  if(!state_gate_len)old_state_gate[0]=0;
  state_gate_enabled=GetPrivateProfileIntW(L"Debug",L"Log",0,first_ini)==1 &&
        GetPrivateProfileIntW(L"Debug",L"FPSTimingTrace",0,first_ini)==1 &&
        GetPrivateProfileIntW(L"Debug",L"SaveStateTimerGate",0,first_ini)==1;
  message(L"SAVESTATE-TIMER: launcher opt-in=%d (requires Log=1, FPSTimingTrace=1, SaveStateTimerGate=1)",state_gate_enabled);
  if(!SetEnvironmentVariableW(L"SPIDERMAN2K1FIX_STATE_TIMER_GATE",state_gate_enabled?L"1":L"0")){
    message(L"UNIFIED: could not set child timer experiment marker");goto restore_environment;
  }
  state_gate_changed=1;
  /* The first resumed game instruction may only see a fully prepared in-
   * memory import alias plus exact signature-gated No-CD patch. */
  if(!CreateProcessW(path,cmd,NULL,NULL,FALSE,CREATE_SUSPENDED,
                     NULL,game_dir,&si,&pi)) {
    message(L"UNIFIED: CreateProcess(CREATE_SUSPENDED) failed Win32=%lu",
            GetLastError());
    goto restore_environment;
  }
  launched=1;
  if(state_gate_changed){
    if(SetEnvironmentVariableW(L"SPIDERMAN2K1FIX_STATE_TIMER_GATE",had_state_gate?old_state_gate:NULL))
      state_gate_changed=0;
    else message(L"UNIFIED: warning cannot restore parent timer experiment marker");
  }
  /* The child inherited its environment at CreateProcessW. Do NOT leave a
   * modified __COMPAT_LAYER active in the long-lived parent launcher. */
  if(compat_changed) {
    if(!SetEnvironmentVariableW(L"__COMPAT_LAYER",
                                 had_compat?old_compat:NULL))
      message(L"DPI-LAUNCH: warning cannot restore parent compatibility environment");
    compat_changed=0;
  }
  message(L"DPI-LAUNCH: requested HIGHDPIAWARE for child only (Win32/Wine; no registry modification)");
  if(!SpiderUnified_AliasSuspendedDDraw(pi.hProcess)) {
    message(L"UNIFIED: PE32 DirectDraw import alias failed (requires original two-method DDRAW import); terminating suspended game");
    goto stop_child;
  }
  message(L"UNIFIED: PE32 DirectDraw import alias OK (CreateEx + EnumerateExA)");
  if(!SpiderUnified_PatchSuspendedNoCD(pi.hProcess)) {
    message(L"UNIFIED: No-CD signature/patch failed; terminating suspended game");
    goto stop_child;
  }
  message(L"UNIFIED: No-CD memory patch OK");
  if(!SpiderUnified_PatchSuspendedPrimaryNullStop(pi.hProcess)) {
    message(L"UNIFIED: DirectSound primary NULL Stop guard failed; terminating suspended game");
    goto stop_child;
  }
  message(L"UNIFIED: DirectSound primary NULL Stop guard OK");
  message(L"UNIFIED: all three suspended-process startup patches installed");
  if(ResumeThread(pi.hThread)==(DWORD)-1) {
    message(L"UNIFIED: ResumeThread failed Win32=%lu",GetLastError());
    goto stop_child;
  }
  CloseHandle(pi.hThread);pi.hThread=NULL;
  WaitForSingleObject(pi.hProcess,INFINITE);
  if(!GetExitCodeProcess(pi.hProcess,&exit_code))goto stop_child;
  message(L"UNIFIED: game exit code=%lu",(unsigned long)exit_code);
  preserve_crashed_game_log(exit_code,runtime_log,&log_before,had_prior_log);
  ok=exit_code==0;
  goto close_child;
 stop_child:
  if(launched) {
    TerminateProcess(pi.hProcess,0xC0000142u);
    WaitForSingleObject(pi.hProcess,INFINITE);
  }
 close_child:
  if(pi.hThread)CloseHandle(pi.hThread);
  if(pi.hProcess)CloseHandle(pi.hProcess);
 restore_environment:
  if(state_gate_changed)
    SetEnvironmentVariableW(L"SPIDERMAN2K1FIX_STATE_TIMER_GATE",had_state_gate?old_state_gate:NULL);
  if(compat_changed)
    SetEnvironmentVariableW(L"__COMPAT_LAYER",had_compat?old_compat:NULL);
  if(had_launcher)
    SetEnvironmentVariableW(L"SPIDERMAN2K1FIX_LAUNCHER_DIR",old_launcher);
  else
    SetEnvironmentVariableW(L"SPIDERMAN2K1FIX_LAUNCHER_DIR",NULL);
  return ok;
}
#endif
static int launch_game(int verify_exe){
#ifdef SPIDER_UNIFIED_INSTALL
  return launch_unified_game(verify_exe);
#else
  wchar_t path[SPIDER_INSTALLER_PATH],cmd[SPIDER_INSTALLER_PATH+4];
  STARTUPINFOW si;PROCESS_INFORMATION pi;DWORD exit_code=0;
  wchar_t runtime_log[SPIDER_INSTALLER_PATH];
  WIN32_FILE_ATTRIBUTE_DATA log_before;
  int had_prior_log=0;
  if(!combine(path,SPIDER_INSTALLER_PATH,game_dir,L"SpideyPC.exe") ||
     !combine(runtime_log,SPIDER_INSTALLER_PATH,launcher_dir,
              L"SpiderMan2k1Fix.log"))return 0;
  /* Normal starts remain SHA-256 locked. The explicit diagnostic override
   * skips all launcher-side checks without modifying/injecting any game
   * executable. The OS still requires a real runnable process. */
  if(verify_exe && !verified_retail(path))return 0;
  memset(&si,0,sizeof(si));memset(&pi,0,sizeof(pi));si.cb=sizeof(si);
  if(_snwprintf(cmd,sizeof(cmd)/sizeof(cmd[0]),L"\"%ls\"",path)<0)return 0;
  /* The winmm native proxy must be selected on Wine. Explicit child-only
   * environment inheritance; never mutate the user's profile or registry. */
  {
    wchar_t previous[1024];DWORD len=GetEnvironmentVariableW(L"WINEDLLOVERRIDES",previous,1024);
    if(!len){SetEnvironmentVariableW(L"WINEDLLOVERRIDES",L"winmm=n,b");}
    else if(len<1024 && !wcsstr(previous,L"winmm=")){
      wchar_t value[1100];
      if(_snwprintf(value,1100,L"%ls;winmm=n,b",previous)>0)
        SetEnvironmentVariableW(L"WINEDLLOVERRIDES",value);
    }
  }
  /* Pass the standalone launcher's directory to the game child so its
   * winmm proxy and core write a shared log beside SpiderMan2k1Fix.exe. */
  if(!SetEnvironmentVariableW(L"SPIDERMAN2K1FIX_LAUNCHER_DIR",launcher_dir)){
    message(L"LAUNCH: cannot set runtime log directory");return 0;
  }
  had_prior_log=GetFileAttributesExW(runtime_log,GetFileExInfoStandard,&log_before)!=0;
  message(L"LAUNCH: %ls; runtime log beside standalone launcher",path);
  if(!CreateProcessW(path,cmd,NULL,NULL,FALSE,0,NULL,game_dir,&si,&pi)){
    message(L"LAUNCH: CreateProcess failed Win32=%lu",GetLastError());return 0;
  }
  CloseHandle(pi.hThread);WaitForSingleObject(pi.hProcess,INFINITE);
  if(!GetExitCodeProcess(pi.hProcess,&exit_code)){CloseHandle(pi.hProcess);return 0;}
  CloseHandle(pi.hProcess);
  message(L"LAUNCH: game exit code=%lu",exit_code);
  preserve_crashed_game_log(exit_code,runtime_log,&log_before,had_prior_log);
  return exit_code==0;
#endif
}
static void usage(void){
  message(L"SpiderMan2k1Fix v%hs (standalone retail ISO installer)",SPIDERMAN2K1FIX_VERSION);
#ifdef SPIDER_UNIFIED_INSTALL
  message(L"EXPERIMENTAL UNIFIED INSTALLER (NOT RELEASE): install/verify/launch game/ with fix.dll");
#else
  message(L"SpiderMan2k1Fix.exe                   Install/verify/launch in spiderman2001/");
#endif
#ifdef SPIDER_UNIFIED_INSTALL
  message(L"SpiderMan2k1Fix.exe --install-only    Install/upgrade without launching; no legacy migration");
  message(L"SpiderMan2k1Fix.exe --launch-no-verify  Skip receipts; retail EXE and bundled fix.dll still checked");
  message(L"SpiderMan2k1Fix.exe --verify          Read-only SHA-256 checks for 8 game files + 8 resources");
#else
  message(L"SpiderMan2k1Fix.exe --install-only    Install/upgrade; enroll legacy game receipt from original ISO");
  message(L"SpiderMan2k1Fix.exe --launch-no-verify  Direct launch without file checks");
  message(L"SpiderMan2k1Fix.exe --verify          Read-only SHA-256 checks for 8 game files + 7 resources");
#endif
  message(L"SpiderMan2k1Fix.exe --inspect image.iso");
  message(L"SpiderMan2k1Fix.exe --inspect image.cue [track.bin|track.img]");
  message(L"SpiderMan2k1Fix.exe --verbose         Extra diagnostics (combinable)");
  message(L"SpiderMan2k1Fix.exe --version");
  message(L"SpiderMan2k1Fix.exe --help | -h");
  message(L"Inspection report: SpiderMan2k1Fix_inspect.log beside the launcher");
  message(L"Installer/runtime logs: SpiderMan2k1Fix_installer.log, SpiderMan2k1Fix.log");
}
static int abs_path(const wchar_t *p){
  return p && ((p[0] && p[1]==L':') || (p[0]==L'\\' && p[1]==L'\\'));
}
static int resolved_path(wchar_t *out,size_t cap,const wchar_t *input){
  if(!input||!*input)return 0;
  if(abs_path(input)){
    if(wcslen(input)>=cap)return 0;
    wcscpy(out,input);return 1;
  }
  if(!wcscmp(input,L".")||!wcscmp(input,L"..")||
     wcsstr(input,L"..\\")||wcsstr(input,L"../"))return 0;
  return combine(out,cap,launcher_dir,input);
}
int wmain(int argc,wchar_t **argv) {
  wchar_t executable[SPIDER_INSTALLER_PATH],*slash,path[SPIDER_INSTALLER_PATH];
  wchar_t raw[SPIDER_INSTALLER_PATH],gameexe[SPIDER_INSTALLER_PATH];
  DiscImage iso;int result=1,scan,install_only=0,inspect=0,i,clean=1;
  DWORD length=GetModuleFileNameW(NULL,executable,SPIDER_INSTALLER_PATH);
  if(!length||length>=SPIDER_INSTALLER_PATH)return 2;
  slash=wcsrchr(executable,L'\\');if(!slash)return 2;
  *slash=0;wcscpy(launcher_dir,executable);
  /* Strip one optional --verbose modifier. Media parameters are ONLY legal
   * following --inspect, never positional installation inputs. */
  for(i=1;i<argc;i++){
    if(!wcscmp(argv[i],L"--verbose")){
      if(verbose_mode)return 2;
      verbose_mode=1;
    }else argv[clean++]=argv[i];
  }
  argc=clean;
  inspect=(argc>=2 && !wcscmp(argv[1],L"--inspect"));
  if(!combine(game_dir,SPIDER_INSTALLER_PATH,launcher_dir,SPIDER_GAME_DIR)||
     !combine(log_path,SPIDER_INSTALLER_PATH,launcher_dir,
              inspect?L"SpiderMan2k1Fix_inspect.log":L"SpiderMan2k1Fix_installer.log"))
    return 2;
  logfile=_wfopen(log_path,L"w, ccs=UTF-8");
  if(!logfile)return 2;
#ifdef SPIDER_UNIFIED_INSTALL
  message(L"EXPERIMENTAL UNIFIED INSTALLER: TEST ONLY; no migration from previous layouts");
#endif
  message(L"START: SpiderMan2k1Fix v%hs mode=%ls verbose=%d",
    SPIDERMAN2K1FIX_VERSION,inspect?L"inspect":L"installer",verbose_mode);
  if(inspect){
    if((argc!=3 && argc!=4)||
       (!extension_is(argv[2],L".iso")&&!extension_is(argv[2],L".cue")) ||
       (argc==4 && (!extension_is(argv[2],L".cue")||
          (!extension_is(argv[3],L".bin")&&!extension_is(argv[3],L".img"))))){
      message(L"INSPECT: expected --inspect image.iso or image.cue [track.bin|track.img]");
      goto done;
    }
    if(!resolved_path(path,SPIDER_INSTALLER_PATH,argv[2]) || !regular_file(path)){
      message(L"INSPECT: ISO/CUE source missing or unsafe");goto done;
    }
    raw[0]=0;
    if(argc==4 && (!resolved_path(raw,SPIDER_INSTALLER_PATH,argv[3])||
                   !regular_file(raw))){
      message(L"INSPECT: explicit BIN/IMG track missing or unsafe");goto done;
    }
    message(L"INSPECT: source=%ls raw_track=%ls",path,*raw?raw:L"(none)");
    if(!iso_open(&iso,path,*raw?raw:NULL)){
      message(L"INSPECT_RESULT=FAILED (cannot parse ISO/CUE)");
      iso_close(&iso);goto done;
    }
    {
      DWORD n,files=0;
      message(L"INSPECT: volume=%ls Joliet=%d entries=%lu logical_bytes=%llu",
        iso.volume,iso.joliet,iso.count,(unsigned long long)iso.length);
      for(n=0;n<iso.count;n++){
        const DiscEntry *e=&iso.entries[n];
        message(L"ENTRY: path=%ls type=%ls size=%lu lba=%lu",
          e->name,e->directory?L"DIR":L"FILE",e->bytes,e->lba);
        if(!e->directory)files++;
      }
      message(L"INSPECT_RESULT=COMPLETE files=%lu",files);
    }
    iso_close(&iso);result=0;goto done;
  }
  if(argc>2){usage();goto done;}
  if(argc==2 && (!wcscmp(argv[1],L"--help")||
                 !wcscmp(argv[1],L"-h"))){usage();result=0;goto done;}
  if(argc==2 && !wcscmp(argv[1],L"--version")){result=0;goto done;}
  if(!select_game_directory())goto done;
  if(verbose_mode)message(L"VERBOSE: launcher=%ls game_directory=%ls",launcher_dir,game_dir);
  if(argc==2 && !wcscmp(argv[1],L"--launch-no-verify")){
    message(L"LAUNCH: --launch-no-verify; no file presence or integrity preflight");
    result=launch_game(0)?0:1;goto done;
  }
  if(!combine(gameexe,SPIDER_INSTALLER_PATH,game_dir,L"SpideyPC.exe"))goto done;
  if(argc==2 && !wcscmp(argv[1],L"--verify")){
    verify_only_mode=1;
    if(verified_retail(gameexe)&&verify_install_receipt(managed_root())&&
       verify_game_receipt(managed_root())&&verify_payloads()){
#ifdef SPIDER_UNIFIED_INSTALL
      message(L"VERIFY: OK original game EXE, 8 game files/receipt, 8 bundled components/receipt");
#else
      message(L"VERIFY: OK original game EXE, 8 game files/receipt, 7 bundled components/receipt");
#endif
      result=0;
    }else{
      message(L"VERIFY: FAILED game EXE, 8 game files/receipt or bundled components");
    }
    goto done;
  }
  install_only=argc==2 && !wcscmp(argv[1],L"--install-only");
  if(argc==2 && !install_only){
    usage();goto done;
  }
  if((argc==1 || install_only) && regular_file(gameexe)){
    /* Published installations MUST have an authenticated resource receipt.
     * There was no stable pre-2.0 standalone installer: deliberately do not
     * adopt arbitrary prototype/runtime directories based on matching names.
     * Updates remain strictly opt-in, using only receipt-verified prior bytes. */
    if(!verified_retail(gameexe) ||
       (!verify_install_receipt(managed_root()) &&
        !verify_install_receipt_allow_unknown_dll(managed_root()))){
      message(L"VERIFY: missing or invalid install receipt; no changes made");
      goto done;
    }
    /* Legacy installations cannot mint a self-asserted game receipt.
     * Only --install-only may enroll against an unchanged original ISO;
     * a present but corrupt receipt must never be replaced or adopted. */
#ifdef SPIDER_UNIFIED_INSTALL
    /* A new unified installation is never self-enrolled from a previous
     * directory. Both receipts are minted only with original ISO extraction. */
    if(!verify_game_receipt(managed_root())) {
      message(L"UNIFIED: missing/corrupt game receipt; no automatic migration or enrollment");
      goto done;
    }
#else
    if(install_only && !verify_game_receipt(managed_root())){
      wchar_t receipt[SPIDER_INSTALLER_PATH];DWORD attr;
      if(!combine(receipt,SPIDER_INSTALLER_PATH,managed_root(),game_receipt_name))
        goto done;
      attr=GetFileAttributesW(receipt);
      if(attr!=INVALID_FILE_ATTRIBUTES || GetLastError()!=ERROR_FILE_NOT_FOUND){
        message(L"VERIFY: existing game receipt invalid; refusing replacement");
        goto done;
      }
      if(!enroll_game_receipt_from_disc())goto done;
    }
#endif
    if(!verify_game_receipt(managed_root())){
      message(L"VERIFY: original game data missing/modified or receipt absent; no changes made");
      goto done;
    }
    /* --verify is read-only; only valid game+receipt may move. */
    if(!migrate_legacy_game_directory())goto done;
    if(install_only){
      if(verify_payloads()){
        message(L"INSTALL: --install-only existing installation verified; no update needed; game not launched");
      }else{
        if(!upgrade_recognized_payloads())goto done;
        message(L"INSTALL: --install-only authenticated bundled components updated; game not launched");
      }
      result=0;goto done;
    }
    if(!verify_payloads()){
#ifdef SPIDER_UNIFIED_INSTALL
      /* Only a missing/mismatched managed runtime DLL triggers automatic
       * repair. The same receipt-gated transaction preserves version cohesion.
       * Non-DLL discrepancies alone still require --install-only. */
      int fix_current=resource_verify(RES_FIX,game_dir,L"fix.dll");
      int sdl_current=resource_verify(RES_SDL3,game_dir,L"SDL3.dll");
      if(fix_current && sdl_current){
        message(L"UNIFIED: non-runtime resources differ; use --install-only for authenticated update");
        goto done;
      }
      if(!fix_current)
        message(L"UPGRADE: game\\fix.dll differs from embedded version; replacing automatically without .bak");
      if(!sdl_current)
        message(L"UPGRADE: game\\SDL3.dll differs from embedded version; repairing automatically");
      if(!upgrade_recognized_payloads()){
        if(!fix_current)
          message(L"UNIFIED: automatic fix.dll replacement refused; original game and receipts preserved");
        else
          message(L"UNIFIED: automatic SDL3.dll repair refused; original game and receipts preserved");
        goto done;
      }
      if(!verify_payloads() || !verify_install_receipt(managed_root())){
        message(L"UNIFIED: post-upgrade resources/receipt invalid; refusing launch");
        goto done;
      }
#else
      /* A newer launcher updates only installer-owned resources, after
       * authenticating all eight original game files and receipt. Unknown
       * project DLLs get one overwriteable .bak; no game file is touched. */
      if(!upgrade_recognized_payloads()){
        message(L"VERIFY: existing installation invalid; safe runtime upgrade refused");
        goto done;
      }
      message(L"INSTALL: verified bundled runtimes automatically updated before launch");
#endif
    }
    result=launch_game(1)?0:1;goto done;
  }
  scan=find_adjacent_disc(path,SPIDER_INSTALLER_PATH);
  if(scan!=1){
    message(L"DISC: expected one adjacent .iso or .cue; detected none or multiple (state=%d)",scan);
    goto done;
  }
  message(L"DISC: inspecting %ls",path);
  if(!iso_open(&iso,path,NULL)){iso_close(&iso);goto done;}
  /* Keep routine install logs short. Detailed per-file CD inventories
   * belong to --inspect, or to --verbose during normal installation.
   * This is logging-only: never skip input validation or source copying. */
  {DWORD n,listed=0;
    for(n=0;n<iso.count;n++)if(!iso.entries[n].directory){
      if(verbose_mode)
        message(L"ISO-FILE: %ls size=%lu lba=%lu",iso.entries[n].name,
                iso.entries[n].bytes,iso.entries[n].lba);
      listed++;
    }
    message(L"ISO: inspected %lu regular files",listed);
  }
  /* --inspect is handled before any installation state or source scanning. */
  if(!prepare_game_from_iso(&iso)){
    message(L"INSTALL: original Wise source file map incomplete or unsafe; no partial game published");
    iso_close(&iso);goto done;
  }
  iso_close(&iso);
  /* The original game and project resources are installed atomically.
   * Normal launches never update them; explicit --install-only may upgrade
   * authenticated project-owned resources in a later revision. */
  if(install_only){
    message(L"INSTALL: --install-only complete; game was not launched");
    result=0;goto done;
  }
  result=launch_game(1)?0:1;
done:
  message(L"END: status=%d",result);
  if(logfile)fclose(logfile);
  return result;
}

