#ifndef SPIDER_FPS_PLAYER_AIR_HEADING_H
#define SPIDER_FPS_PLAYER_AIR_HEADING_H
/* V45. Two independent native consumers of camera-relative input:
 * 4B71ED (facing, original RET8) and 4B75BD (physical vector).
 * Keep the established V44 world heading through the SAME held
 * action9, cursor4038/4046, only mode2/4. No field or camera writes.
 * Both sites are preflighted and installed together. */
#define FPS_HEADING_AIR_MAX 128u
static unsigned fps_heading_air_reports;
static int fps_heading_air_attempted,fps_heading_air_installed;

static uint32_t fps_heading_air_choose(void *obj,uint32_t requested,unsigned site){
    const FPSPlayerScriptSample *s=&fps_player_air_sample;
    uint32_t root=0,mode=0,resource=0,cam=0,bounds[4],vt=0,actual=requested&4095u;
    uint16_t local=0,cam_angle=0;
    BYTE axes[2],skip=1,context=0;
    unsigned first,previous_call;
    uint32_t previous_tick;
    char line[384];
    if(!fps_timing_heading_trial || !fps_heading_air_installed ||
       !fps_player_air_window || !fps_player_active || !fps_timing_enabled ||
       GetCurrentThreadId()!=fps_player_thread || !fps_heading_anchor.locked ||
       fps_heading_air_failed || fps_heading_air_reports>=FPS_HEADING_AIR_MAX)
        return actual;
    if(!fps_timing_read(0x6a9038u,&root,4) || root!=(uintptr_t)obj ||
       !fps_timing_read(root+0xe1cu,&mode,4))goto refuse;
    /* The transitional mode0x40 is not an air steering candidate. */
    if(mode!=2u && mode!=4u)return actual;
    if(s->delta>6u ||
       !fps_timing_read(root+0x1acu,&context,1) || context!=1u ||
       !fps_timing_read(root+0xe2du,axes,2) || axes[0]!=0u || axes[1]!=127u ||
       !fps_timing_read(root+0xe32u,&local,2) ||
       !fps_timing_read(0x60cfc4u,&skip,1) || skip ||
       !fps_timing_read(0x6b4668u,&resource,4) || resource!=s->resource ||
       resource!=fps_heading_last_resource ||
       !fps_timing_read(0x60d214u,bounds,sizeof(bounds)) ||
       !fps_timing_read(0x56f3b8u,&cam,4) || cam!=fps_heading_last_camera ||
       bounds[2]>=bounds[3] || cam<bounds[2] || cam>=bounds[3] ||
       bounds[3]-cam<0x2f4u || (cam&31u) ||
       !fps_timing_read(cam,&vt,4) || vt!=0x53b4bcu ||
       !fps_timing_read(cam+0x23au,&cam_angle,2))goto refuse;
    first=fps_heading_air_last_call==0u;
    previous_call=first?fps_heading_last_call:fps_heading_air_last_call;
    previous_tick=first?fps_heading_last_tick:fps_heading_air_last_tick;
    if(!previous_call ||
       !spider_heading_air_continuous(fps_player_calls-previous_call,s->tick-previous_tick,first) ||
       (local&4095u)!=fps_heading_anchor.local ||
       actual!=(((uint32_t)local+cam_angle)&4095u))goto refuse;
    actual=spider_heading_air(&fps_heading_anchor,requested,local,cam_angle,1,1);
    fps_heading_air_last_call=fps_player_calls;fps_heading_air_last_tick=s->tick;
    ++fps_heading_air_reports;
    snprintf(line,sizeof(line),"FPS-PLAYER-AIR-HEADING: flip_before=%ld call=%u tick=%u cursor=%u site=%s mode=%u requested=%u local=%u camera=%u anchor=%u applied=%u changed=%d; existing ground anchor only",
        fps_player_flip,fps_player_calls,s->tick,s->cursor,site?"vector":"facing",
        mode,requested&4095u,local&4095u,cam_angle&4095u,
        fps_heading_anchor.heading,actual,actual!=(requested&4095u));
    fps_timing_log(line);
    return actual;
refuse:
    fps_heading_air_failed=1;
    fps_timing_log("FPS-PLAYER-AIR-HEADING: continuation refused; native angle preserved");
    return requested&4095u;
}

static void __attribute__((fastcall)) fps_heading_air_facing(void *obj,void *edx,uint32_t angle,uint32_t context){
    uint32_t actual=fps_heading_air_choose(obj,angle,0u);
    fps_heading_original(obj,edx,(angle&~4095u)|actual,context);
}

/* Exact eight displaced bytes: add edi,edx; and edi,0xfff.
 * After the native arithmetic save FLAGS and all general registers.
 * Saved EDI is the first DWORD at the PUSHAD stack top; the
 * C helper's sole returned value replaces that saved EDI.
 * All other registers/flags are restored. Native following
 * MOV/TEST replaces flags before any branch. Explicit asm label
 * avoids compiler-dependent cdecl name decoration. */
static uint32_t __attribute__((cdecl,used,noinline,force_align_arg_pointer))
fps_heading_air_vector_apply(void *obj,uint32_t angle) __asm__("fps_heading_air_vector_apply");
static uint32_t __attribute__((cdecl,used,noinline,force_align_arg_pointer))
fps_heading_air_vector_apply(void *obj,uint32_t angle){
    return fps_heading_air_choose(obj,angle,1u);
}
static void __attribute__((naked,noinline,used)) fps_heading_air_vector_stub(void){
    __asm__ __volatile__(
        "addl %edx,%edi\n\t"
        "andl $4095,%edi\n\t"
        "pushfl\n\t"
        "pushal\n\t"
        "pushl %edi\n\t"
        "pushl %esi\n\t"
        "call fps_heading_air_vector_apply\n\t"
        "addl $8,%esp\n\t"
        "movl %eax,(%esp)\n\t"
        "popal\n\t"
        "popfl\n\t"
        "ret\n\t");
}

static int fps_heading_air_install(void){
    static const BYTE face_ctx[32]={
        0x74,0x99,0x66,0x8b,0x86,0x32,0x0e,0x00,0x00,0x55,0x66,0x03,0xc2,0x8b,0xce,0x50,
        0xe8,0x7e,0xf7,0x00,0x00,0xeb,0x8b,0x66,0x8b,0x8e,0xf0,0x0d,0x00,0x00,0x89,0xae};
    static const BYTE vec_ctx[32]={
        0x56,0x00,0x66,0x8b,0xbe,0x32,0x0e,0x00,0x00,0x66,0x8b,0x91,0x3a,0x02,0x00,0x00,
        0x03,0xfa,0x81,0xe7,0xff,0x0f,0x00,0x00,0x8a,0x86,0xe5,0x0a,0x00,0x00,0x84,0xc0};
    const uintptr_t facing=0x4b71edu,vector=0x4b75bdu;
    BYTE face_patch[5]={0xe8,0,0,0,0};
    BYTE vec_patch[8]={0xe8,0,0,0,0,0x90,0x90,0x90};
    uint32_t rel;
    DWORD protection,ignored;
    SYSTEM_INFO si;
    SIZE_T length=vector+8u-facing;
    int ok=0;
    if(fps_heading_air_attempted)return fps_heading_air_installed;
    fps_heading_air_attempted=1;
    if(!fps_heading_installed || !fps_timing_sig(facing-16u,face_ctx,32) ||
       !fps_timing_sig(vector-16u,vec_ctx,32))goto done;
    GetSystemInfo(&si);
    if(!si.dwPageSize || facing/si.dwPageSize!=(vector+7u)/si.dwPageSize)goto done;
    rel=(uint32_t)((uintptr_t)fps_heading_air_facing-(facing+5u));
    memcpy(face_patch+1,&rel,4);
    rel=(uint32_t)((uintptr_t)fps_heading_air_vector_stub-(vector+5u));
    memcpy(vec_patch+1,&rel,4);
    if(!VirtualProtect((void*)facing,length,PAGE_EXECUTE_READWRITE,&protection))goto done;
    memcpy((void*)facing,face_patch,5);
    memcpy((void*)vector,vec_patch,8);
    ok=FlushInstructionCache(GetCurrentProcess(),(void*)facing,length)!=0;
    if(!ok){
        memcpy((void*)facing,face_ctx+16,5);
        memcpy((void*)vector,vec_ctx+16,8);
        FlushInstructionCache(GetCurrentProcess(),(void*)facing,length);
    }
    if(!VirtualProtect((void*)facing,length,protection,&ignored))
        fps_timing_log("FPS-PLAYER-AIR-HEADING: warning: page protection not restored");
done:
    fps_heading_air_installed=ok;
    fps_timing_log(ok?"FPS-PLAYER-AIR-HEADING: paired facing/vector sites installed":
                       "FPS-PLAYER-AIR-HEADING: paired preflight/install refused");
    return ok;
}
#endif
