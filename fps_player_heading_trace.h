#ifndef SPIDER_FPS_PLAYER_HEADING_TRACE_H
#define SPIDER_FPS_PLAYER_HEADING_TRACE_H
#include "player_heading_model.h"
/* Retail CALL 0x4B7168, the mode-0x10 camera-relative heading path.
 * ECX=this, two DWORD stack args, native RET 8. Keep the low-byte
 * context argument and all other calls unchanged. Install only
 * with existing opt-in diagnostic. Optional trial default OFF.
 * The only experimental change is the native heading argument. */
#define FPS_HEADING_MAX 128u
typedef void (__attribute__((fastcall)) *FPSHeadingCall)(void *,void *,uint32_t,uint32_t);
static FPSHeadingCall const fps_heading_original=(FPSHeadingCall)(uintptr_t)0x4c6970u;
static SpiderHeadingAnchor fps_heading_anchor;
static unsigned fps_heading_reports,fps_heading_last_call;
static uint32_t fps_heading_last_tick,fps_heading_last_resource,fps_heading_last_camera;
static int fps_heading_attempted,fps_heading_installed;
static unsigned fps_heading_air_last_call;
static uint32_t fps_heading_air_last_tick;
static int fps_heading_air_failed;
static void fps_heading_reset(void){
    memset(&fps_heading_anchor,0,sizeof(fps_heading_anchor));
    fps_heading_last_call=0;fps_heading_air_last_call=0;fps_heading_air_failed=0;
}
static void __attribute__((fastcall)) fps_heading_hook(void *obj,void *edx,uint32_t angle,uint32_t context){
    uint32_t root=0,cam=0,bounds[4],vt=0,mode=0,resource=0,actual=angle&4095u;
    uint16_t local=0,cam_angle=0;
    BYTE axes[2],skip=1;
    const FPSPlayerScriptSample *s=&fps_player_heading_sample;
    char line[384];
    int watch=fps_player_heading_window && fps_player_active && fps_timing_enabled &&
        GetCurrentThreadId()==fps_player_thread && fps_heading_reports<FPS_HEADING_MAX;
    if(watch){
        fps_player_heading_window=0;
        if((context&255u)==1u && s->delta<=6u &&
           fps_timing_read(0x6a9038u,&root,4) && root==(uintptr_t)obj &&
           fps_timing_read(root+0xe1cu,&mode,4) && mode==0x10u &&
           fps_timing_read(root+0xe2du,axes,2) && axes[0]==0u && axes[1]==127u &&
           fps_timing_read(root+0xe32u,&local,2) &&
           fps_timing_read(0x60cfc4u,&skip,1) && !skip &&
           fps_timing_read(0x6b4668u,&resource,4) && resource==s->resource &&
           fps_timing_read(0x60d214u,bounds,sizeof(bounds)) &&
           fps_timing_read(0x56f3b8u,&cam,4) &&
           bounds[2]<bounds[3] && cam>=bounds[2] && cam<bounds[3] &&
           bounds[3]-cam>=0x2f4u && !(cam&31u) &&
           fps_timing_read(cam,&vt,4) && vt==0x53b4bcu &&
           fps_timing_read(cam+0x23au,&cam_angle,2)){
            int continuity=fps_heading_last_call+1u==fps_player_calls &&
                fps_heading_last_resource==resource && fps_heading_last_camera==cam &&
                s->tick-fps_heading_last_tick<=6u;
            int reference=spider_heading_reference(s->anim,s->movement);
            actual=spider_heading_step(&fps_heading_anchor,angle,local,cam_angle,
                reference,continuity,fps_timing_heading_trial);
            ++fps_heading_reports;
            snprintf(line,sizeof(line),"FPS-PLAYER-HEADING: flip_before=%ld call=%u tick=%u cursor=4030 requested=%u local=%u camera=%u anchor=%u locked=%u reference=%d applied=%u trial=%d changed=%d movement=%ld,%ld,%ld; scene-local native heading",
                fps_player_flip,fps_player_calls,s->tick,angle&4095u,local&4095u,
                cam_angle&4095u,fps_heading_anchor.heading,fps_heading_anchor.locked,
                reference,actual,fps_timing_heading_trial,actual!=(angle&4095u),
                (long)(int32_t)s->movement[0],(long)(int32_t)s->movement[1],
                (long)(int32_t)s->movement[2]);
            fps_timing_log(line);
            fps_heading_last_call=fps_player_calls;fps_heading_last_tick=s->tick;
            fps_heading_last_resource=resource;fps_heading_last_camera=cam;
        }else fps_heading_reset();
    }
    fps_heading_original(obj,edx,(angle&~4095u)|actual,context);
}
static int fps_heading_install(void){
    static const BYTE ctx[32]={
        0x0e,0x00,0x00,0x8a,0x86,0xac,0x01,0x00,0x00,0x66,0x03,0xca,0x50,0x51,0x8b,0xce,
        0xe8,0x03,0xf8,0x00,0x00,0xeb,0x10,0x83,0xf9,0x01,0x75,0x58,0x84,0xdb,0x75,0x07};
    static const BYTE entry[16]={
        0x56,0x57,0x8b,0x7c,0x24,0x0c,0x8b,0xf1,0x81,0xe7,0xff,0x0f,0x00,0x00,0xe8,0x1d};
    const uintptr_t site=0x4b7168u;
    BYTE patch[5]={0xe8,0,0,0,0};
    uint32_t rel;
    DWORD protection,ignored;
    int ok=0;
    if(fps_heading_attempted)return fps_heading_installed;
    fps_heading_attempted=1;
    if(!fps_timing_sig(site-16u,ctx,sizeof(ctx)) ||
       !fps_timing_sig(0x4c6970u,entry,sizeof(entry)))goto done;
    rel=(uint32_t)((uintptr_t)fps_heading_hook-(site+5u));
    memcpy(patch+1,&rel,4);
    if(!VirtualProtect((void*)site,5,PAGE_EXECUTE_READWRITE,&protection))goto done;
    memcpy((void*)site,patch,5);
    ok=FlushInstructionCache(GetCurrentProcess(),(void*)site,5)!=0;
    if(!ok){
        memcpy((void*)site,ctx+16,5);
        FlushInstructionCache(GetCurrentProcess(),(void*)site,5);
    }
    if(!VirtualProtect((void*)site,5,protection,&ignored))
        fps_timing_log("FPS-PLAYER-HEADING: warning: page protection not restored");
done:
    fps_heading_installed=ok;
    fps_timing_log(ok?"FPS-PLAYER-HEADING: authenticated native heading CALL installed":
                      "FPS-PLAYER-HEADING: signature/install refused");
    return ok;
}
#include "fps_player_air_heading.h"
static void fps_heading_onflip(int eligible){
    if(!eligible){fps_heading_reset();return;}
    if(fps_player_active && fps_heading_install() && fps_timing_heading_trial &&
       !fps_heading_air_install()){
        fps_timing_heading_trial=0;
        fps_heading_reset();
        fps_timing_log("FPS-HEADING-TRIAL: disabled; paired air preflight/install refused");
    }
}
#endif
