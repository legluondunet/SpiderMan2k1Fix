#ifndef SPIDER_FPS_MYSTERIO_TRACE_H
#define SPIDER_FPS_MYSTERIO_TRACE_H
/* Opt-in observer for the original PE32 boss attack. Native calls are made
 * exactly once, with unchanged arguments and return values. No boss, damage,
 * movement, animation or timer fields are modified. */
#include "fps_mysterio_metrics.h"

typedef void (__attribute__((thiscall)) *FPSMystAttackFn)(void *);
typedef int (__attribute__((thiscall)) *FPSMystBeamFn)(void *,const int32_t *,const int16_t *);
typedef struct FPSMystSample {
    uint32_t state,sub,stage,cooldown,delta,tick,ms,resource,difficulty;
} FPSMystSample;
static void (*fps_myst_log)(const char *);
static DWORD fps_myst_thread;
static unsigned fps_myst_cap,fps_myst_id,fps_myst_reports;
static struct {
    void *owner;
    unsigned active,scope,updates,sub2_updates;
    uint32_t delta_sum,start_ms,start_tick,report_ms;
    FPSMystSample last,current;
    FPSMystBeamMetrics beam[2];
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

static void fps_myst_report(const char *event,const FPSMystSample *s){
    char line[768];
    unsigned i;
    if(fps_myst_reports>=600u)return;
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
    if(fps_myst_reports==600u)fps_myst_log("MYSTERIO-TRACE: report cap reached; native execution unchanged");
}

static int fps_myst_beam_call(unsigned channel,void *beam,const int32_t *origin,const int16_t *angles){
    int16_t a[3];
    int watch=fps_myst.scope && fps_myst_thread==GetCurrentThreadId();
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
       fps_myst_reports>=600u){native(owner);return;}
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
    static const uintptr_t sites[]={0x45f489u,0x45d3abu,0x45d44eu};
    const uintptr_t targets[]={(uintptr_t)fps_myst_attack,(uintptr_t)fps_myst_beam0,(uintptr_t)fps_myst_beam1};
    BYTE original[3][5],replacement[3][5];
    SYSTEM_INFO si;uintptr_t pages[3];DWORD prot[3],discard;
    unsigned n=0,i,j,changed=0;int ok=0;
    if(!fps_timing_native_supported() ||
       !fps_timing_sig(0x45f479u,dispatch,sizeof(dispatch)) ||
       !fps_timing_sig(0x45d39du,call0,sizeof(call0)) ||
       !fps_timing_sig(0x45d440u,call1,sizeof(call1)) ||
       !fps_timing_sig(0x45d200u,attack,sizeof(attack)) ||
       !fps_timing_sig(0x45b5e0u,beam,sizeof(beam)) ||
       !fps_timing_sig(0x45b76au,contact,sizeof(contact)) ||
       !fps_timing_sig(0x45ba93u,result,sizeof(result)))return 0;
    GetSystemInfo(&si);
    if(!si.dwPageSize)return 0;
    for(i=0;i<3;++i){
        uintptr_t page=sites[i]-(sites[i]%si.dwPageSize);
        uint32_t rel=(uint32_t)(targets[i]-(sites[i]+5u));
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
    for(i=0;i<3;++i)memcpy((void *)sites[i],replacement[i],5);
    ok=FlushInstructionCache(GetCurrentProcess(),NULL,0)!=0;
    if(!ok){
        for(i=0;i<3;++i)memcpy((void *)sites[i],original[i],5);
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
    if(!logger || !debug_enabled ||
       GetEnvironmentVariableA("SPIDERMAN2K1FIX_MYSTERIO_TRACE",value,sizeof(value))!=1u ||
       value[0]!='1')return;
    fps_myst_log=logger;fps_myst_cap=fps_cap;
    if(!fps_myst_install()){
        logger("MYSTERIO-TRACE: refused; native signature or hook setup failed");return;
    }
    logger("MYSTERIO-TRACE: armed; read-only native attack/beam observer; 4096 angle units per turn; contacts are not accepted damage");
}
#endif
