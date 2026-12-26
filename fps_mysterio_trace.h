#ifndef SPIDER_FPS_MYSTERIO_TRACE_H
#define SPIDER_FPS_MYSTERIO_TRACE_H
/* Native Mysterio laser sweep time normalization at 60 FPS, independent
 * of the opt-in beam observer and its bounded logging. Native calls are
 * made exactly once and return values are preserved. Only the authenticated
 * sweep task's rotation coefficient may change; no direct gameplay writes. */
#include "fps_mysterio_metrics.h"
#include "fps_rotation_time_policy.h"
#include "fps_mysterio_runtime_policy.h"

typedef void (__attribute__((thiscall)) *FPSMystAttackFn)(void *);
typedef int (__attribute__((thiscall)) *FPSMystBeamFn)(void *,const int32_t *,const int16_t *);
typedef struct FPSMystSample {
    uint32_t state,sub,stage,cooldown,delta,tick,ms,resource,difficulty;
} FPSMystSample;
static void (*fps_myst_log)(const char *);
static DWORD fps_myst_thread;
static unsigned fps_myst_cap,fps_myst_id,fps_myst_reports,fps_myst_mode;
static struct {
    void *owner;
    unsigned active,scope,updates,sub2_updates;
    uint32_t delta_sum,start_ms,start_tick,report_ms;
    FPSMystSample last,current;
    FPSMystBeamMetrics beam[2];
    void *rotation_task;
    FPSRotationTimePolicy rotation_policy;
    unsigned rot_tasks,rot_calls,rot_scaled,rot_fallback,rot_same_tick,rot_ticks;
    unsigned rot_ref_coeff,rot_used_coeff,rot_ref_step,rot_used_step;
    uint32_t rot_last_tick;
    unsigned rot_tick_valid;
} fps_myst;

static int fps_myst_sample(void *owner,FPSMystSample *s){
    char level[7];
    uint32_t gates[2];
    uintptr_t p=(uintptr_t)owner;
    if(p<0x10000u || p>UINT32_MAX-0x398u ||
       !fps_timing_read(0x68285cu,level,sizeof(level)) ||
       memcmp(level,"l7a5_t",sizeof(level)) ||
       !fps_timing_read(0x5fae98u,&gates[0],4) ||
       !fps_timing_read(0x60cfb0u,&gates[1],4) ||
       gates[0] || gates[1] ||
       !fps_timing_read(0x6b4668u,&s->resource,4) || !s->resource ||
       !fps_timing_read(0x6b4ca8u,&s->tick,4) ||
       !fps_timing_read(0x54d474u,&s->difficulty,4) ||
       !fps_timing_read(p+0x31cu,&s->state,4) ||
       !fps_timing_read(p+0x320u,&s->sub,4) ||
       !fps_timing_read(p+0x378u,&s->stage,4) ||
       !fps_timing_read(p+0x394u,&s->cooldown,4) ||
       !fps_timing_read(p+0x80u,&s->delta,4))return 0;
    s->ms=GetTickCount();return 1;
}

/* Discover the actual native sweep task from its construction inside
 * attack substate 1. This avoids applying the generic policy to any other
 * rotation task, boss setup rotation, or NPC. */
typedef void *(__attribute__((thiscall)) *FPSMystRotateCreateFn)(void *,void *,int,int,int,int);
typedef int (__attribute__((thiscall)) *FPSMystRotateFn)(void *,int,int);
static void * __attribute__((thiscall)) fps_myst_rotation_create(void *task,void *owner,
        int target,int signal,int coefficient,int threshold){
    FPSMystRotateCreateFn native=(FPSMystRotateCreateFn)(uintptr_t)0x4012f0u;
    void *result=native(task,owner,target,signal,coefficient,threshold);
    if(fps_myst.active && fps_myst.scope && fps_myst.owner==owner &&
       fps_myst_thread==GetCurrentThreadId() && fps_myst.current.sub==1u &&
       signal==1 && threshold==200 && coefficient>0 && coefficient<=32 && result==task && result){
        fps_myst.rotation_task=result;
        memset(&fps_myst.rotation_policy,0,sizeof(fps_myst.rotation_policy));
        fps_myst.rot_tick_valid=0;++fps_myst.rot_tasks;
    }
    return result;
}

/* The generic task updater can process a chain. Authenticate the captured
 * task identity and its live inputs before changing the native call argument.
 * No assumed register allocation or unbounded traversal. */
static int fps_myst_rotation_matches(void *owner,int target,int coefficient){
    uint32_t task=0;
    unsigned i,found=0;
    if(!fps_myst.rotation_task ||
       !fps_timing_read((uintptr_t)owner+0x28cu,&task,4))return 0;
    for(i=0;i<16u && task>=0x10000u && task<=UINT32_MAX-0x40u;++i){
        uint32_t fields[16];
        if(!fps_timing_read((uintptr_t)task,fields,0x20u))return 0;
        if(fields[0]==0x53b248u && fields[1]==(uint32_t)(uintptr_t)owner && !(fields[4]&7u)){
            if(!fps_timing_read((uintptr_t)task+0x20u,fields+8,0x20u))return 0;
            if((uintptr_t)task==(uintptr_t)fps_myst.rotation_task){
                if(fields[2]!=0x103u || (int)(int16_t)(uint16_t)fields[8]!=target ||
                   fields[15]!=(uint32_t)coefficient)return 0;
                found=1;
            }else if(fields[15]==(uint32_t)coefficient){
                /* Another eligible rotation task could own this call: fail closed. */
                return 0;
            }
        }
        if(task==fields[7])return 0;
        task=fields[7];
    }
    return task==0u && found;
}
static int __attribute__((thiscall)) fps_myst_rotate(void *owner,int target,int coefficient){
    FPSMystRotateFn native=(FPSMystRotateFn)(uintptr_t)0x4030c0u;
    FPSMystSample s;
    int16_t yaw;
    int error;
    unsigned chosen;
    if(!fps_myst.active || fps_myst.owner!=owner ||
       fps_myst_thread!=GetCurrentThreadId() || !(fps_myst_mode&FPS_MYST_ROTATION) ||
       coefficient<=0 || coefficient>32 || !fps_myst_sample(owner,&s) ||
       s.state!=6u || s.sub!=2u || s.stage!=3u ||
       s.resource!=fps_myst.current.resource || s.tick-fps_myst.current.tick>6u ||
       s.ms-fps_myst.current.ms>250u ||
       !fps_myst_rotation_matches(owner,target,coefficient) ||
       !fps_timing_read((uintptr_t)owner+0x16u,&yaw,2))
        return native(owner,target,coefficient);

    ++fps_myst.rot_calls;
    error=target-(int)yaw;
    if(error< -2048)error+=4096;
    if(error>2048)error-=4096;
    /* Use the same live elapsed tick as the boss timer. Duplicate updates or
     * abnormal deltas preserve native behavior rather than invent a time. */
    if(fps_myst.rot_tick_valid && s.tick==fps_myst.rot_last_tick){
        ++fps_myst.rot_same_tick;
        return native(owner,target,coefficient);
    }
    fps_myst.rot_tick_valid=1;fps_myst.rot_last_tick=s.tick;
    if(!s.delta || s.delta>3u || error< -2048 || error>2048){
        ++fps_myst.rot_fallback;
        memset(&fps_myst.rotation_policy,0,sizeof(fps_myst.rotation_policy));
        return native(owner,target,coefficient);
    }
    chosen=fps_rotation_time_coefficient(&fps_myst.rotation_policy,error,(unsigned)coefficient,s.delta);
    fps_myst.rot_ticks+=s.delta;
    fps_myst.rot_ref_coeff+=(unsigned)coefficient;
    fps_myst.rot_used_coeff+=chosen;
    fps_myst.rot_ref_step+=(unsigned)fps_rotation_abs(fps_rotation_step(error,(unsigned)coefficient));
    fps_myst.rot_used_step+=(unsigned)fps_rotation_abs(fps_rotation_step(error,chosen));
    fps_myst.rot_scaled+=chosen!=(unsigned)coefficient;
    return native(owner,target,(int)chosen);
}

static void fps_myst_report(const char *event,const FPSMystSample *s){
    char line[768];
    unsigned i;
    if(!fps_myst_trace_live(fps_myst_mode,fps_myst_reports))return;
    ++fps_myst_reports;
    snprintf(line,sizeof(line),
        "MYSTERIO-TRACE: id=%u event=%s fps_cap=%u difficulty_raw=%u stage_raw=%u state=%u sub=%u cooldown=%u delta=%u "
        "start_ms=%u ms=%u elapsed_ms=%u start_tick=%u tick=%u elapsed_ticks=%u updates=%u sub2_updates=%u delta_sum=%u",
        fps_myst_id,event,fps_myst_cap,(unsigned)s->difficulty,(unsigned)s->stage,
        (unsigned)s->state,(unsigned)s->sub,(unsigned)s->cooldown,(unsigned)s->delta,
        (unsigned)fps_myst.start_ms,(unsigned)s->ms,(unsigned)(s->ms-fps_myst.start_ms),
        (unsigned)fps_myst.start_tick,(unsigned)s->tick,(unsigned)(s->tick-fps_myst.start_tick),
        fps_myst.updates,fps_myst.sub2_updates,(unsigned)fps_myst.delta_sum);
    fps_myst_log(line);
    for(i=0;i<2;++i){
        const FPSMystBeamMetrics *m=&fps_myst.beam[i];
        if(!m->samples)continue;
        snprintf(line,sizeof(line),
            "MYSTERIO-BEAM: id=%u event=%s channel=%u samples=%u contact_attempts=%u angle_samples=%u "
            "intervals=%u gaps=%u first_ms=%u last_ms=%u first_tick=%u last_tick=%u observed_ms=%u observed_ticks=%u "
            "min_ms=%u max_ms=%u min_ticks=%u max_ticks=%u yaw_travel_4096=%u max_yaw_step_4096=%u",
            fps_myst_id,event,i,(unsigned)m->samples,(unsigned)m->contacts,(unsigned)m->angle_samples,
            (unsigned)m->intervals,(unsigned)m->gaps,(unsigned)m->first_ms,(unsigned)m->last_ms,
            (unsigned)m->first_tick,(unsigned)m->last_tick,(unsigned)m->active_ms,(unsigned)m->active_ticks,
            (unsigned)m->min_ms,(unsigned)m->max_ms,(unsigned)m->min_ticks,(unsigned)m->max_ticks,
            (unsigned)m->yaw_travel,(unsigned)m->max_yaw_step);
        fps_myst_log(line);
    }
    if((fps_myst_mode&FPS_MYST_ROTATION) && (fps_myst.rot_tasks || fps_myst.rot_calls)){
        snprintf(line,sizeof(line),
            "MYSTERIO-ROTATION: id=%u event=%s tasks=%u calls=%u scaled=%u fallback=%u same_tick=%u ticks=%u "
            "ref_coeff_sum=%u used_coeff_sum=%u ref_step_sum=%u used_step_sum=%u",
            fps_myst_id,event,fps_myst.rot_tasks,fps_myst.rot_calls,fps_myst.rot_scaled,
            fps_myst.rot_fallback,fps_myst.rot_same_tick,fps_myst.rot_ticks,
            fps_myst.rot_ref_coeff,fps_myst.rot_used_coeff,fps_myst.rot_ref_step,fps_myst.rot_used_step);
        fps_myst_log(line);
    }
    if(fps_myst_reports==FPS_MYST_REPORT_LIMIT)
        fps_myst_log("MYSTERIO-TRACE: report cap reached; built-in rotation policy unchanged");
}

static int fps_myst_beam_call(unsigned channel,void *beam,const int32_t *origin,const int16_t *angles){
    int16_t a[3];
    int watch=fps_myst_trace_live(fps_myst_mode,fps_myst_reports) &&
        fps_myst.scope && fps_myst_thread==GetCurrentThreadId();
    int angle_ok=watch && fps_timing_read((uintptr_t)angles,a,sizeof(a));
    int hit=((FPSMystBeamFn)(uintptr_t)0x45b5e0u)(beam,origin,angles);
    if(watch)fps_myst_measure(&fps_myst.beam[channel],fps_myst.current.ms,
        fps_myst.current.tick,angle_ok,angle_ok?(unsigned)(uint16_t)a[1]:0u,hit);
    return hit;
}
static int __attribute__((thiscall)) fps_myst_beam0(void *beam,const int32_t *origin,const int16_t *angles){
    return fps_myst_beam_call(0,beam,origin,angles);
}
static int __attribute__((thiscall)) fps_myst_beam1(void *beam,const int32_t *origin,const int16_t *angles){
    return fps_myst_beam_call(1,beam,origin,angles);
}
static void __attribute__((thiscall)) fps_myst_attack(void *owner){
    FPSMystAttackFn native=(FPSMystAttackFn)(uintptr_t)0x45d200u;
    FPSMystSample before,after;
    DWORD thread=GetCurrentThreadId();
    if((fps_myst_thread && fps_myst_thread!=thread) || fps_myst.scope ||
       !fps_myst_track_live(fps_myst_mode,fps_myst_reports)){native(owner);return;}
    if(!fps_myst_sample(owner,&before) || before.state!=6u){
        if(fps_myst.active){fps_myst_report("context_lost",&fps_myst.last);fps_myst.active=0;}
        native(owner);return;
    }
    fps_myst_thread=thread;
    if(fps_myst.active && (fps_myst.owner!=owner ||
       before.resource!=fps_myst.last.resource || before.ms-fps_myst.last.ms>1000u ||
       before.tick-fps_myst.last.tick>60u)){
        fps_myst_report("gap",&fps_myst.last);fps_myst.active=0;
    }
    if(!fps_myst.active){
        memset(&fps_myst,0,sizeof(fps_myst));
        fps_myst.owner=owner;fps_myst.active=1;++fps_myst_id;
        fps_myst.start_ms=fps_myst.report_ms=before.ms;
        fps_myst.start_tick=before.tick;
        fps_myst_report("start",&before);
    }
    fps_myst.current=before;fps_myst.scope=1;++fps_myst.updates;
    fps_myst.sub2_updates+=before.sub==2u;
    fps_myst.delta_sum+=before.delta;
    native(owner);
    fps_myst.scope=0;fps_myst.last=before;
    if(!fps_myst_sample(owner,&after)){
        fps_myst_report("context_lost",&before);fps_myst.active=0;return;
    }
    fps_myst.last=after;
    if(after.state!=6u){
        fps_myst_report("end",&after);fps_myst.active=0;
    }else if(after.sub!=before.sub || after.stage!=before.stage ||
             after.ms-fps_myst.report_ms>=1000u){
        fps_myst_report(after.sub!=before.sub || after.stage!=before.stage?"transition":"sample",&after);
        fps_myst.report_ms=after.ms;
    }
}

static int fps_myst_install(void){
    static const BYTE dispatch[]={0xdb,0xff,0xff,0xeb,0x32,0x8b,0xce,0xe8,0xab,0xe1,0xff,0xff,0xeb,0x29,0x8b,0xce,0xe8,0x72,0xdd,0xff,0xff,0xeb,0x20,0x8b,0xce,0xe8,0x49,0xe4,0xff,0xff,0xeb,0x17};
    static const BYTE call0[]={0x89,0x15,0x84,0xd9,0x60,0x00,0x8d,0x54,0x24,0x14,0x8b,0xcf,0x52,0x53,0xe8,0x30,0xe2,0xff,0xff,0x85,0xc0,0x0f,0x85,0xa3,0x00,0x00,0x00,0x8b,0x86,0x50,0x03,0x00};
    static const BYTE call1[]={0x89,0x15,0x8c,0xd9,0x60,0x00,0x8d,0x54,0x24,0x14,0x8b,0xcf,0x52,0x53,0xe8,0x8d,0xe1,0xff,0xff,0x85,0xc0,0x0f,0x84,0xb9,0x01,0x00,0x00,0xc7,0x86,0x1c,0x03,0x00};
    static const BYTE attack[]={0x6a,0xff,0x68,0xe1,0x7c,0x53,0x00,0x64,0xa1,0x00,0x00,0x00,0x00,0x50,0x64,0x89,0x25,0x00,0x00,0x00,0x00,0x83,0xec,0x14,0x53,0x55,0x56,0x8b,0xf1,0x33,0xed,0x57};
    static const BYTE beam[]={0x6a,0xff,0x68,0x5e,0x7b,0x53,0x00,0x64,0xa1,0x00,0x00,0x00,0x00,0x50,0x64,0x89,0x25,0x00,0x00,0x00,0x00,0x81,0xec,0xa8,0x00,0x00,0x00,0x8b,0x41,0x3c,0x53,0x33};
    static const BYTE contact[]={0x8b,0xf8,0x83,0xc4,0x18,0x3b,0xfb,0x0f,0x84,0xbb,0x00,0x00,0x00,0xa0,0xf4,0xcc,0x5f,0x00,0xc7,0x44,0x24,0x44,0x01,0x00,0x00,0x00,0xa8,0x01,0x74,0x1c,0x6a,0x02};
    static const BYTE result[]={0x8b,0x4c,0x24,0x44,0x33,0xc0,0x3b,0xcb,0x8b,0x8c,0x24,0xb8,0x00,0x00,0x00,0x5f,0xc6,0x45,0x44,0x01,0x5e,0x5d,0x0f,0x95,0xc0,0x5b,0x64,0x89,0x0d,0x00,0x00,0x00};
    static const BYTE rot_create_call[]={0x24,0x28,0x68,0xc8,0x00,0x00,0x00,0x51,0x03,0xd6,0x6a,0x01,0x52,0x57,0x8b,0xc8,0xe8,0x1c,0x43,0xfa,0xff,0x8b,0x4c,0x24,0x14,0x5f,0x5e,0x5b,0x64,0x89,0x0d,0x00};
    static const BYTE rot_update_call[]={0xeb,0x03,0x8b,0x46,0x3c,0x0f,0xbf,0x54,0x24,0x0e,0x50,0x52,0xe8,0x93,0x1b,0x00,0x00,0x85,0xc0,0x7d,0x11,0x8b,0x4e,0x04,0x8b,0x91,0xac,0x02,0x00,0x00,0x81,0xca};
    static const BYTE rot_ctor[]={0x6a,0xff,0x68,0x48,0x59,0x53,0x00,0x64,0xa1,0x00,0x00,0x00,0x00,0x50,0x64,0x89,0x25,0x00,0x00,0x00,0x00,0x51,0x56,0x8b,0xf1,0x57,0x89,0x74,0x24,0x08,0x8b,0x7c};
    static const BYTE rot_primitive[]={0x53,0x55,0x8b,0x6c,0x24,0x0c,0x56,0x8b,0xf1,0x57,0x8b,0xc5,0x0f,0xbf,0x7e,0x16,0x2b,0xc7,0x3d,0x00,0xf8,0xff,0xff,0x7d,0x05,0x05,0x00,0x10,0x00,0x00,0x3d,0x00};
    static const BYTE rot_step[]={0x8b,0xd0,0x0f,0xaf,0x54,0x24,0x18,0xc1,0xfa,0x08,0x66,0x01,0x56,0x16,0x66,0x8b,0x4e,0x16,0x2b,0xc2,0x3b,0xd3,0x74,0x19,0x0f,0xbf,0xc9,0x2b,0xcd,0x33,0xd2,0x85};
    static const BYTE rot_class[]={0xc7,0x46,0x08,0x03,0x01,0x00,0x00,0x89,0x46,0x14,0x8b,0x8f,0x88,0x02,0x00,0x00,0xf7,0xd0,0x23,0xc8,0x8b,0x44,0x24,0x20,0x89,0x8f,0x88,0x02,0x00,0x00,0x8b,0xca};
    static const BYTE rot_coeff[]={0x89,0x46,0x38,0x8b,0xc1,0x5f,0xc1,0xf8,0x1f,0x8b,0xd0,0x33,0xd1,0x2b,0xd0,0x8b,0x46,0x04,0x89,0x56,0x3c,0x8b,0x88,0xa8,0x02,0x00,0x00,0x81,0xe1,0xff,0xff,0xff};
    static const uintptr_t sites[]={0x45f489u,0x45d3abu,0x45d44eu,0x45cfcfu,0x401528u};
    const uintptr_t targets[]={(uintptr_t)fps_myst_attack,(uintptr_t)fps_myst_beam0,(uintptr_t)fps_myst_beam1,
        (uintptr_t)fps_myst_rotation_create,(uintptr_t)fps_myst_rotate};
    BYTE original[5][5],replacement[5][5];
    SYSTEM_INFO si;uintptr_t pages[5];DWORD prot[5],discard;
    unsigned n=0,i,j,changed=0,mask=fps_myst_hook_mask(fps_myst_mode);int ok=0;
    if(!fps_timing_native_supported() ||
       !fps_timing_sig(0x45f479u,dispatch,sizeof(dispatch)) ||
       !fps_timing_sig(0x45d200u,attack,sizeof(attack)))return 0;
    if((fps_myst_mode&FPS_MYST_TRACE) &&
       (!fps_timing_sig(0x45d39du,call0,sizeof(call0)) ||
        !fps_timing_sig(0x45d440u,call1,sizeof(call1)) ||
        !fps_timing_sig(0x45b5e0u,beam,sizeof(beam)) ||
        !fps_timing_sig(0x45b76au,contact,sizeof(contact)) ||
        !fps_timing_sig(0x45ba93u,result,sizeof(result))))return 0;
    if((fps_myst_mode&FPS_MYST_ROTATION) &&
       (!fps_timing_sig(0x45cfbfu,rot_create_call,sizeof(rot_create_call)) ||
        !fps_timing_sig(0x40151cu,rot_update_call,sizeof(rot_update_call)) ||
        !fps_timing_sig(0x4012f0u,rot_ctor,sizeof(rot_ctor)) ||
        !fps_timing_sig(0x4030c0u,rot_primitive,sizeof(rot_primitive)) ||
        !fps_timing_sig(0x403105u,rot_step,sizeof(rot_step)) ||
        !fps_timing_sig(0x401356u,rot_class,sizeof(rot_class)) ||
        !fps_timing_sig(0x401390u,rot_coeff,sizeof(rot_coeff))))return 0;
    GetSystemInfo(&si);
    if(!si.dwPageSize)return 0;
    for(i=0;i<5u;++i){
        uintptr_t page;
        uint32_t rel;
        if(!(mask&(1u<<i)))continue;
        page=sites[i]-(sites[i]%si.dwPageSize);
        rel=(uint32_t)(targets[i]-(sites[i]+5u));
        if(sites[i]+5u-page>si.dwPageSize ||
           !fps_timing_read(sites[i],original[i],5) || original[i][0]!=0xe8)return 0;
        replacement[i][0]=0xe8;memcpy(replacement[i]+1,&rel,4);
        for(j=0;j<n && pages[j]!=page;++j){}
        if(j==n)pages[n++]=page;
    }
    for(i=0;i<n;++i){
        if(!VirtualProtect((void *)pages[i],si.dwPageSize,PAGE_EXECUTE_READWRITE,&prot[i]))goto done;
        ++changed;
    }
    for(i=0;i<5u;++i)if(mask&(1u<<i))memcpy((void *)sites[i],replacement[i],5);
    ok=FlushInstructionCache(GetCurrentProcess(),NULL,0)!=0;
    if(!ok){
        for(i=0;i<5u;++i)if(mask&(1u<<i))memcpy((void *)sites[i],original[i],5);
        FlushInstructionCache(GetCurrentProcess(),NULL,0);
    }
done:
    for(i=0;i<changed;++i)
        if(!VirtualProtect((void *)pages[i],si.dwPageSize,prot[i],&discard) && fps_myst_log)
            fps_myst_log("MYSTERIO-TRACE: warning: code-page protection restoration failed");
    return ok;
}

static void SpiderMysterioTrace_Init(int debug_enabled,unsigned fps_cap,void (*logger)(const char *)){
    char value[8];
    int trace_requested,rotation_disabled;
    if(!logger)return;
    trace_requested=GetEnvironmentVariableA("SPIDERMAN2K1FIX_MYSTERIO_TRACE",value,sizeof(value))==1u &&
        value[0]=='1';
    rotation_disabled=GetEnvironmentVariableA("SPIDERMAN2K1FIX_MYSTERIO_ROTATION_FIX",value,sizeof(value))==1u &&
        value[0]=='0';
    fps_myst_mode=fps_myst_select_mode(debug_enabled,trace_requested,fps_cap,rotation_disabled);
    if(!fps_myst_mode)return;
    fps_myst_log=logger;fps_myst_cap=fps_cap;
    if(!fps_myst_install()){
        logger("MYSTERIO: refused; native signature or hook setup failed");
        fps_myst_mode=0u;return;
    }
    if(fps_myst_mode&FPS_MYST_TRACE)
        logger("MYSTERIO-TRACE: armed; read-only native attack/beam observer; 4096 angle units per turn; contacts are not accepted damage");
    if(fps_myst_mode&FPS_MYST_ROTATION)
        logger("MYSTERIO-ROTATION: built-in ACTIVE; scoped native laser sweep task; 20Hz reference, live tick quantization; independent of logging; no other actor or phase changes");
}
#endif
