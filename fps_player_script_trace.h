#ifndef SPIDER_FPS_PLAYER_SCRIPT_TRACE_H
#define SPIDER_FPS_PLAYER_SCRIPT_TRACE_H
#include "player_script_model.h"
/* Exact original CPlayer CutScene update CALL: 0x4BD572 -> 0x4BC300.
 * No game data writes; call original exactly once. Opt-in Catch Venom
 * only. Separate from CVenom so that player release is observable even
 * after Venom stops updating. No pointer retained between calls. */
#define FPS_PLAYER_REPORT_MAX 256u
#define FPS_PLAYER_CALL_MAX 30000u
#define FPS_PLAYER_MOTION_MAX 256u
typedef void (__attribute__((fastcall)) *FPSPlayerScriptCall)(void *,void *);
static FPSPlayerScriptCall const fps_player_original=(FPSPlayerScriptCall)(uintptr_t)0x4bc300u;
typedef struct FPSPlayerScriptSample {
    uint32_t resource,tick,delta,context,enabled,allow,event,elapsed,step;
    uint32_t cursor_valid,cursor,delay_valid,delay,next_opcode,skip;
    uint32_t queue_present,queue_valid,op,words,arg[4],pos[3],anim,frame,done;
    uint32_t input_x,input_y;
    /* V42: inline scalar observations only, no contact pointers. */
    uint32_t motion_valid,mode,contact_flags,contact_b,contact_c;
    uint32_t normal_b_y,normal_c_y,orientation[3],movement[3],motion_params[3];
} FPSPlayerScriptSample;
static int fps_player_attempted,fps_player_installed,fps_player_active,fps_player_busy;
static DWORD fps_player_thread;
static unsigned fps_player_calls,fps_player_reports,fps_player_motion_reports;
static long fps_player_flip;
static int fps_player_heading_window,fps_player_air_window;
static FPSPlayerScriptSample fps_player_heading_sample,fps_player_air_sample;
static FPSPlayerScriptSample fps_player_previous_route;
static SpiderPlayerRouteRun fps_player_route_run;
static unsigned fps_player_previous_call;
static int fps_player_previous_valid;
static int fps_player_same_route(const FPSPlayerScriptSample *a,
    const FPSPlayerScriptSample *b){
    return a->queue_valid && b->queue_valid && a->cursor_valid && b->cursor_valid &&
        a->context && a->context==b->context && !a->skip && !b->skip &&
        a->resource==b->resource && a->cursor==b->cursor && a->op==b->op &&
        a->words==b->words && !memcmp(a->arg,b->arg,sizeof(a->arg));
}
static void fps_player_reset_route(void){
    fps_player_previous_valid=0;
    memset(&fps_player_route_run,0,sizeof(fps_player_route_run));
}

static int fps_player_sample(uintptr_t actor,FPSPlayerScriptSample *out){
    FPSPlayerScriptSample s={0};
    uint32_t bounds[4],root=0,mode=1,g1=1,g2=1,ip,q,raw[7],i;
    BYTE body[0x1c0],axes[2],skip,magic[12],pair[4];
    char name[9];
    if(!fps_timing_read(0x68285cu,name,sizeof(name)) || memcmp(name,"l5a1_t",7) ||
       !fps_timing_read(0x60cfa4u,&mode,4) || mode ||
       !fps_timing_read(0x5fae98u,&g1,4) || g1 ||
       !fps_timing_read(0x60cfb0u,&g2,4) || g2 ||
       !fps_timing_read(0x60d214u,bounds,sizeof(bounds)) ||
       bounds[2]>=bounds[3] || bounds[3]-bounds[2]>SPIDER_STATE_ARENA_MAX ||
       !fps_timing_read(0x6a9038u,&root,4) || actor!=root ||
       actor<bounds[2] || actor>=bounds[3] || bounds[3]-actor<0xefcu ||
       (actor&31u) || !fps_timing_read(actor,body,sizeof(body)) ||
       spider_state_le32(body)!=0x53c464u ||
       !fps_timing_read(actor+0xe2du,axes,sizeof(axes)) ||
       !fps_timing_read(0x6b4668u,&s.resource,4) || !s.resource ||
       !fps_timing_read(0x6b4ca8u,&s.tick,4) ||
       !fps_timing_read(0x60cfc4u,&skip,1))return 0;
    s.skip=skip;s.delta=spider_state_le32(body+0x80u);
    s.context=body[0x1acu];s.enabled=body[0x1b4u];s.allow=body[0x1a4u];
    s.event=spider_animation_word(body+0x44u)&1u;
    s.elapsed=spider_state_le32(body+0x1b0u);s.step=spider_state_le32(body+0x1a8u);
    s.anim=spider_animation_word(body+0x12au);
    s.frame=spider_animation_word(body+0x128u);s.done=body[0x142u];
    s.input_x=axes[0];s.input_y=axes[1];
    for(i=0;i<3u;++i)s.pos[i]=spider_state_le32(body+8u+4u*i);
    ip=spider_state_le32(body+0x1b8u);
    if(ip>=s.resource && ip-s.resource>=SPIDER_PHASE_TABLE_END &&
       ip-s.resource<=SPIDER_STATE_VENOM_TRG_BYTES-2u && !(ip&1u) &&
       s.resource>=bounds[2] && s.resource<bounds[3] &&
       bounds[3]-s.resource>=SPIDER_STATE_VENOM_TRG_BYTES &&
       fps_timing_read(s.resource,magic,sizeof(magic)) &&
       spider_state_le32(magic)==0x4752545fu &&
       spider_state_le32(magic+4)==0x10002u &&
       spider_state_le32(magic+8)==SPIDER_PHASE_NODES){
        s.cursor_valid=1;s.cursor=ip-s.resource;
        if(s.enabled && s.cursor<=SPIDER_STATE_VENOM_TRG_BYTES-4u &&
           fps_timing_read(ip,pair,sizeof(pair))){
            s.delay_valid=1;s.delay=spider_animation_word(pair);
            s.next_opcode=spider_animation_word(pair+2);
        }
    }
    q=spider_state_le32(body+0x1bcu);
    s.queue_present=q!=0u;
    if(q && q>=bounds[2] && q<bounds[3] && bounds[3]-q>=12u &&
       !(q&31u) && fps_timing_read(q,raw,8)){
        s.op=raw[0];s.words=raw[1];
        if(spider_player_command_words(s.op)==s.words && s.words>=3u &&
           bounds[3]-q>=4u*s.words && fps_timing_read(q,raw,4u*s.words) &&
           raw[0]==s.op && raw[1]==s.words){
            s.queue_valid=1;
            /* Exclude final link and unknown operands. Only the known
             * scalar words of movement 2/5, timer 9 or look/action 3/8. */
            if(s.op==2u || s.op==5u || s.op==3u || s.op==8u || s.op==9u)
                for(i=0;i<s.words-3u && i<4u;++i)s.arg[i]=raw[i+2u];
        }
    }
    /* Exact field sequence located in the V41 comparison. Restrict
     * the extra reads to this sequence, independent of report rate.
     * B/C are two native contact candidates, not authenticated
     * contact objects; retain only presence and raw normal Y. */
    if(s.context && s.cursor_valid && !s.skip &&
       s.cursor>=4022u && s.cursor<=4058u &&
       fps_player_motion_reports<FPS_PLAYER_MOTION_MAX){
        BYTE b[0x16],c[0x16],motion[0x70];
        if(fps_timing_read(actor+0xb74u,b,sizeof(b)) &&
           fps_timing_read(actor+0xc18u,c,sizeof(c)) &&
           fps_timing_read(actor+0xe1cu,motion,sizeof(motion))){
            s.motion_valid=1;s.mode=spider_state_le32(motion);
            s.contact_flags=spider_animation_word(body+0xe0u);
            s.contact_b=spider_state_le32(b)!=0u;
            s.contact_c=spider_state_le32(c)!=0u;
            s.normal_b_y=spider_animation_word(b+0x12u);
            s.normal_c_y=spider_animation_word(c+0x12u);
            for(i=0;i<3u;++i){
                s.orientation[i]=spider_animation_word(body+0xa8u+2u*i);
                s.movement[i]=spider_state_le32(body+0x60u+4u*i);
                s.motion_params[i]=spider_state_le32(motion+0x64u+4u*i);
            }
        }
    }
    *out=s;return 1;
}
static void fps_player_motion_line(const FPSPlayerScriptSample *a,
    const FPSPlayerScriptSample *b,int after_ok){
    char line[640];
    if(!a->motion_valid || fps_player_motion_reports>=FPS_PLAYER_MOTION_MAX)return;
    ++fps_player_motion_reports;
    /* One line per sampled input interpreter call, with pre-position
     * and after axes. Physics runs later in the outer AI; the next
     * call is the next observation, not an immediate physics result.
     * Normal words are raw unsigned 16-bit, not decoded surfaces. */
    snprintf(line,sizeof(line),"FPS-PLAYER-MOTION: seq=%u flip_before=%ld call=%u tick=%u delta=%u cursor=%u,%u after_ok=%d context=%u,%u head_valid=%u,%u op=%u,%u action=%u remain=%u axes=%u,%u->%u,%u mode=%08X flags=%04X contact=%u,%u normal_y=%u,%u orientation=%u,%u,%u movement=%ld,%ld,%ld params=%ld,%ld,%ld xyz=%ld,%ld,%ld anim=%u,%u,%u; pre-input state, no collision function called",
        fps_player_motion_reports,fps_player_flip,fps_player_calls,a->tick,a->delta,
        a->cursor,b->cursor,after_ok,a->context,b->context,
        a->queue_valid,b->queue_valid,a->op,b->op,
        a->op==3u && a->queue_valid?a->arg[0]:65535u,
        a->op==3u && a->queue_valid?a->arg[1]:0u,
        a->input_x,a->input_y,b->input_x,b->input_y,(unsigned)a->mode,
        (unsigned)a->contact_flags,a->contact_b,a->contact_c,a->normal_b_y,a->normal_c_y,
        a->orientation[0],a->orientation[1],a->orientation[2],
        (long)(int32_t)a->movement[0],(long)(int32_t)a->movement[1],(long)(int32_t)a->movement[2],
        (long)(int32_t)a->motion_params[0],(long)(int32_t)a->motion_params[1],(long)(int32_t)a->motion_params[2],
        (long)(int32_t)a->pos[0],(long)(int32_t)a->pos[1],(long)(int32_t)a->pos[2],
        a->anim,a->frame,a->done);
    fps_timing_log(line);
    if(fps_player_motion_reports==FPS_PLAYER_MOTION_MAX)
        fps_timing_log("FPS-PLAYER-MOTION: diagnostic sample cap reached");
}
static void __attribute__((fastcall)) fps_player_hook(void *obj,void *edx){
    FPSPlayerScriptSample a={0},b={0};
    SpiderVenomDelayGate gate={0};
    SpiderPlayerWaitStep wait={0};
    int watch=fps_timing_enabled && fps_player_active && !fps_player_busy &&
        GetCurrentThreadId()==fps_player_thread &&
        fps_player_reports<FPS_PLAYER_REPORT_MAX && fps_player_calls<FPS_PLAYER_CALL_MAX;
    SpiderPlayerDistance dist={0},after_dist={0};
    int before_ok=0,after_ok,gate_ok,wait_ok,dist_ok=0,after_dist_ok=0,retreat=0;
    int same_route=0,continuous=0,entered=0;
    char line[640];
    if(watch){
        fps_player_heading_window=0;fps_player_air_window=0;
        fps_player_busy=1;++fps_player_calls;
        before_ok=fps_player_sample((uintptr_t)obj,&a);
    }
    fps_player_original(obj,edx);
    if(!watch)return;
    if(before_ok){
        after_ok=fps_player_sample((uintptr_t)obj,&b) && a.resource==b.resource;
        fps_player_motion_line(&a,&b,after_ok);
        if(after_ok && b.motion_valid && b.context==1u && b.cursor_valid &&
           b.cursor==4030u && !b.skip && b.queue_valid && b.op==3u &&
           b.arg[0]==9u && b.mode==0x10u && b.input_x==0u && b.input_y==127u){
            fps_player_heading_sample=b;
            fps_player_heading_window=1;
        }
        /* Same held direction, next two script cursors only.
         * The native state dispatcher can change mode after this sample;
         * the actual air sites recheck the live mode. */
        if(after_ok && b.motion_valid && b.context==1u && b.cursor_valid &&
           (b.cursor==4038u || b.cursor==4046u) && !b.skip &&
           b.queue_valid && b.op==3u && b.arg[0]==9u &&
           b.input_x==0u && b.input_y==127u){
            fps_player_air_sample=b;
            fps_player_air_window=1;
        }
        gate_ok=after_ok && a.delay_valid && !a.skip &&
            spider_venom_delay_gate(a.elapsed,a.delta,a.delay,&gate);
        wait_ok=after_ok && a.queue_valid && a.op==9u && !a.skip &&
            spider_player_wait_step(a.arg[0],a.delta,&wait);
        dist_ok=a.queue_valid && a.context && !a.skip &&
            spider_player_distance(a.op,a.arg,a.pos,&dist);
        if(dist_ok){
            continuous=fps_player_previous_valid &&
                fps_player_previous_call+1u==fps_player_calls &&
                a.tick-fps_player_previous_route.tick<=6u &&
                fps_player_same_route(&fps_player_previous_route,&a);
            entered=dist.inside && (!continuous || !fps_player_route_run.inside_seen);
            retreat=spider_player_route_observe(&fps_player_route_run,continuous,&dist);
            same_route=after_ok && fps_player_same_route(&a,&b);
            after_dist_ok=same_route && spider_player_distance(b.op,b.arg,b.pos,&after_dist);
        }else fps_player_reset_route();
        if(!after_ok || entered || retreat || (dist_ok && !same_route) ||
           fps_player_calls==1u || a.context!=b.context ||
           a.enabled!=b.enabled || a.cursor_valid!=b.cursor_valid || a.cursor!=b.cursor ||
           a.queue_present!=b.queue_present || a.op!=b.op || a.event!=b.event ||
           a.anim!=b.anim || a.done!=b.done || fps_player_calls%30u==0u){
            ++fps_player_reports;
            snprintf(line,sizeof(line),"FPS-PLAYER-SCRIPT: id=%u flip_before=%ld call=%u after_ok=%d context=%u,%u enabled=%u,%u cursor_valid=%u,%u cursor=%u,%u op=%u,%u queue_valid=%u,%u event=%u,%u tick=%u,%u delta=%u,%u elapsed=%u,%u anim=%u,%u,%u->%u,%u,%u; original call preserved",
                fps_player_reports,fps_player_flip,fps_player_calls,after_ok,
                a.context,b.context,a.enabled,b.enabled,a.cursor_valid,b.cursor_valid,a.cursor,b.cursor,
                a.op,b.op,a.queue_valid,b.queue_valid,a.event,b.event,a.tick,b.tick,a.delta,b.delta,
                a.elapsed,b.elapsed,a.anim,a.frame,a.done,b.anim,b.frame,b.done);
            fps_timing_log(line);
            snprintf(line,sizeof(line),"FPS-PLAYER-ROUTE: id=%u flip_before=%ld after_ok=%d head=%u words=%u args=%ld,%ld,%ld,%ld xyz=%ld,%ld,%ld axes_raw=%u,%u->%u,%u gate_valid=%d delay=%u next_opcode=%u accumulated=%u ready=%u excess=%u wait_valid=%d wait_expired=%u wait_next=%u; first gate/head only",
                fps_player_reports,fps_player_flip,after_ok,a.op,a.words,
                (long)(int32_t)a.arg[0],(long)(int32_t)a.arg[1],(long)(int32_t)a.arg[2],(long)(int32_t)a.arg[3],
                (long)(int32_t)a.pos[0],(long)(int32_t)a.pos[1],(long)(int32_t)a.pos[2],
                a.input_x,a.input_y,b.input_x,b.input_y,gate_ok,a.delay,a.next_opcode,
                gate.elapsed,gate.ready,gate.overshoot,wait_ok,wait.complete,wait.next);
            fps_timing_log(line);
            if(dist_ok){
                snprintf(line,sizeof(line),"FPS-PLAYER-DISTANCE: id=%u flip_before=%ld op=%u sq=%u inside=%u min_sq=%u samples=%u retreat=%d same_route=%d after_valid=%d after_sq=%u after_inside=%u; numeric continuity only, threshold_sq=4096",
                    fps_player_reports,fps_player_flip,a.op,dist.squared,dist.inside,
                    fps_player_route_run.min_sq,fps_player_route_run.count,retreat,
                    same_route,after_dist_ok,after_dist.squared,after_dist.inside);
                fps_timing_log(line);
            }
        }
        if(dist_ok && same_route && after_dist_ok){
            fps_player_previous_route=b;
            fps_player_previous_call=fps_player_calls;
            fps_player_previous_valid=1;
        }else fps_player_reset_route();
    }else if(fps_player_calls==1u || fps_player_calls%120u==0u){
        ++fps_player_reports;
        snprintf(line,sizeof(line),"FPS-PLAYER-SCRIPT: id=%u flip_before=%ld call=%u sample refused; original call preserved",
            fps_player_reports,fps_player_flip,fps_player_calls);
        fps_timing_log(line);
    }
    if(!before_ok)fps_player_reset_route();
    fps_player_busy=0;
}
static int fps_player_install(void){
    static const BYTE context[32]={
        0xd9,0x0a,0x00,0x00,0x88,0x5a,0x40,0x5e,0x5b,0xc3,0x3a,0xc3,0x74,0x09,0x8b,0xce,
        0xe8,0x89,0xed,0xff,0xff,0xeb,0x77,0x8b,0x86,0x0c,0x0e,0x00,0x00,0x83,0xb8,0x6c};
    static const BYTE entry[16]={
        0x83,0xec,0x64,0x55,0x56,0x33,0xed,0x57,0x8b,0xf1,0x89,0x2d,0xa4,0x4c,0x6b,0x00};
    const uintptr_t site=0x4bd572u;
    DWORD protection,ignored;
    BYTE patch[5]={0xe8,0,0,0,0};
    uint32_t rel;
    int ok=0;
    if(fps_player_attempted)return fps_player_installed;
    fps_player_attempted=1;
    if(!fps_timing_sig(site-16u,context,sizeof(context)) ||
       !fps_timing_sig(0x4bc300u,entry,sizeof(entry)))goto done;
    rel=(uint32_t)((uintptr_t)fps_player_hook-(site+5u));
    memcpy(patch+1,&rel,4);
    if(!VirtualProtect((void*)site,5,PAGE_EXECUTE_READWRITE,&protection))goto done;
    fps_player_thread=GetCurrentThreadId();
    memcpy((void*)site,patch,5);
    ok=FlushInstructionCache(GetCurrentProcess(),(void*)site,5)!=0;
    if(!ok){
        memcpy((void*)site,context+16,5);
        FlushInstructionCache(GetCurrentProcess(),(void*)site,5);
    }
    if(!VirtualProtect((void*)site,5,protection,&ignored))
        fps_timing_log("FPS-PLAYER-SCRIPT: warning: page protection not restored");
done:
    fps_player_installed=ok;
    fps_timing_log(ok?"FPS-PLAYER-SCRIPT: authenticated interpreter CALL observer installed":
                      "FPS-PLAYER-SCRIPT: signature/install refused");
    return ok;
}
static void fps_player_onflip(long flip,int eligible){
    fps_player_active=0;fps_player_flip=flip;fps_player_heading_window=0;fps_player_air_window=0;
    if(!eligible)fps_player_reset_route();
    if(eligible && fps_player_reports<FPS_PLAYER_REPORT_MAX &&
       fps_player_calls<FPS_PLAYER_CALL_MAX && fps_player_install())fps_player_active=1;
}
#endif
