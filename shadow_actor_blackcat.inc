/* Black Cat's exact native class has no shadow enable in its constructor.
 * Assist only that class in the normal body-update shadow branch, not in
 * the animation or draw routines. The original ground query and original
 * receiver allocation/update/destruction remain responsible for lifetime.
 * Use temporary shadow-only plane fields during the native update and
 * retain only the native shadow-enable flag/receiver. */
typedef int32_t (__cdecl *SABlackCatFloor)(const int32_t *,int,int,void *);
typedef void (__attribute__((thiscall)) *SABlackCatShadow)(void *);
static uintptr_t shadow_blackcat_owner;
static uint32_t shadow_blackcat_receiver;
static LONG shadow_blackcat_last_log=-1;
static int __cdecl shadow_blackcat_update(uintptr_t actor)
  __asm__("shadow_blackcat_update") __attribute__((used,noinline));
static int __cdecl shadow_blackcat_update(uintptr_t actor){
  unsigned char body[0xd8];
  uint32_t receiver;
  int32_t at[3],floor[3],ground;
  int64_t delta;
  unsigned owned,visible;
  uint16_t type,shadow_fields[3],temp_fields[3];
  LONG flip;
  SABlackCatFloor cast=(SABlackCatFloor)(uintptr_t)0x4e6840u;
  SABlackCatShadow update=(SABlackCatShadow)(uintptr_t)0x4605a0u;
  if(GetCurrentThreadId()!=shadow_mesh_thread || !shadow_trace_read(actor,body,sizeof(body)) ||
     spider_shadow_u32(body)!=0x53b448u)return 0;
  memcpy(&type,body+0x38,2);if(type!=0x13fu)return 0;
  receiver=spider_shadow_u32(body+0xcc);
  owned=actor==shadow_blackcat_owner && receiver && receiver==shadow_blackcat_receiver;
  /* Do not take over a receiver created by the original script itself. */
  if(!owned && (receiver || (body[0x46]&8u)))return 0;
  visible=shadow_projection_mode==2u && shadow_hd_enabled && !(body[4]&1u);
  memcpy(at,body+8,12);
  ground=visible?cast(at,32,512,NULL):-1;
  delta=(int64_t)ground-at[1];
  if(ground==-1 || delta< -32*4096 || delta>512*4096){
    if(owned){
      *(volatile unsigned char*)(actor+0x46u)&=(unsigned char)~8u;
      update((void*)actor);shadow_blackcat_owner=0;shadow_blackcat_receiver=0;
      return 1;
    }
    return 0;
  }
  floor[0]=at[0];floor[1]=ground;floor[2]=at[2];
  memcpy(shadow_fields,body+0xd0,sizeof(shadow_fields));
  temp_fields[0]=50u; /* native generic humanoid receiver radius */
  temp_fields[1]=(uint16_t)(delta>0?delta/4096:0);
  temp_fields[2]=shadow_fields[2]>=128u && shadow_fields[2]<=1024u?shadow_fields[2]:300u;
  /* If fully faded at this height, do not introduce a floating oval. */
  if(temp_fields[1]>=temp_fields[2]){
    if(owned){
      *(volatile unsigned char*)(actor+0x46u)&=(unsigned char)~8u;
      update((void*)actor);shadow_blackcat_owner=0;shadow_blackcat_receiver=0;
      return 1;
    }
    return 0;
  }
  memcpy((void*)(actor+0xb8u),floor,sizeof(floor));
  memcpy((void*)(actor+0xd0u),temp_fields,sizeof(temp_fields));
  *(volatile unsigned char*)(actor+0x46u)|=8u;
  update((void*)actor);
  memcpy((void*)(actor+0xb8u),body+0xb8,sizeof(floor));
  memcpy((void*)(actor+0xd0u),shadow_fields,sizeof(shadow_fields));
  if(!shadow_trace_read(actor+0xccu,&receiver,4) || !receiver)return 1;
  flip=InterlockedCompareExchange(&flip_count,0,0);
  if(!owned || (flip%120==119 && shadow_blackcat_last_log!=flip)){
    char line[200];shadow_blackcat_last_log=flip;
    snprintf(line,sizeof(line),"SHADOW-BLACKCAT: native receiver flip=%ld owner=%08lX quad=%08lX floor-distance=%ld existing=%u",
      (long)flip,(unsigned long)actor,(unsigned long)receiver,(long)(delta/4096),owned);
    log_line(line);
  }
  shadow_blackcat_owner=actor;shadow_blackcat_receiver=receiver;
  return 1;
}
static void __attribute__((naked,noinline,used)) shadow_blackcat_gate(void){
  __asm__ volatile(
    "pushfl\n\tcmpl $0x53b448,(%esi)\n\tjne 1f\n\t"
    "pushal\n\tpushl %esi\n\tcall shadow_blackcat_update\n\taddl $4,%esp\n\t"
    "testl %eax,%eax\n\tjz 2f\n\tpopal\n\tpopfl\n\tpushl $0x461147\n\tret\n\t"
    "2: popal\n\t1: popfl\n\ttestb $8,0x46(%esi)\n\tjnz 3f\n\t"
    "cmpl %ebp,0xcc(%esi)\n\tje 4f\n\t3: pushl $0x461140\n\tret\n\t4: pushl $0x461147\n\tret");
}
static int shadow_blackcat_install(void){
  static const BYTE original[]={0xf6,0x46,0x46,0x08,0x75,0x08,0x39,0xae,0xcc,0x00,0x00,0x00,0x74,0x07};
  static const BYTE tail[]={0x8b,0xce,0xe8,0x59,0xf4,0xff,0xff,0x8b,0x74,0x24,0x14};
  static const BYTE cls[]={0xc7,0x06,0x48,0xb4,0x53,0x00};
  static const BYTE cast[]={0x81,0xec,0xa4,0x00,0x00,0x00,0x8b,0x84,0x24,0xa8,0x00,0x00,0x00};
  static const BYTE update[]={0x64,0xa1,0x00,0x00,0x00,0x00,0x6a,0xff,0x68,0xcb,0x7d,0x53,0x00};
  /* The 60 FPS simulation's body clock CALL at 461126 authenticates
   * [461116,461136). Preserve the native TEST at 461132..461135.
   * Begin at the following JNZ; the trampoline re-evaluates the TEST
   * after the helper. The two features may install in either order. */
  enum { shadow_gate_offset=4 };
  BYTE patch[sizeof(original)-shadow_gate_offset]={0xe9};
  void *site=(void*)(uintptr_t)0x461136u;
  DWORD old,ignored;uint32_t rel=(uint32_t)((uintptr_t)shadow_blackcat_gate-0x46113bu);int ok;
  if(!shadow_trace_signature(0x461132u,original,sizeof(original)) ||
     !shadow_trace_signature(0x461140u,tail,sizeof(tail)) ||
     !shadow_trace_signature(0x4139cau,cls,sizeof(cls)) ||
     !shadow_trace_signature(0x4e6840u,cast,sizeof(cast)) ||
     !shadow_trace_signature(0x4605a0u,update,sizeof(update)))return 0;
  memset(patch+5,0x90,sizeof(patch)-5);memcpy(patch+1,&rel,4);
  if(!VirtualProtect(site,sizeof(patch),PAGE_EXECUTE_READWRITE,&old))return 0;
  memcpy(site,patch,sizeof(patch));ok=FlushInstructionCache(GetCurrentProcess(),site,sizeof(patch))!=0;
  if(!ok){memcpy(site,original+shadow_gate_offset,sizeof(patch));FlushInstructionCache(GetCurrentProcess(),site,sizeof(patch));}
  if(!VirtualProtect(site,sizeof(patch),old,&ignored))log_line("SHADOW-BLACKCAT: protection restore warning");
  return ok;
}
