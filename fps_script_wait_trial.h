#ifndef SPIDER_FPS_SCRIPT_WAIT_TRIAL_H
#define SPIDER_FPS_SCRIPT_WAIT_TRIAL_H
#include "script_wait_model.h"
/* Opt-in native timer experiment and passive observation at a common CBody first-update
 * boundary. Existing site2 hook only. Never edit TRG, clocks, input,
 * heading, positions or event queue. Native class update/pulse/retire
 * remain responsible for their own ordering. No retained actor pointers.
 * The empirical 20Hz reference is not a permanent engine decision. */
/* Active means the common observer is armed, not permission to write. */
static int fps_script_trial_active,fps_script_trial_attempted,fps_script_trial_verified;
static unsigned fps_script_trial_reports;
static int fps_script_trial_collect;
static long fps_script_trial_flip;

/* Counts per contiguous eligible gameplay segment; no actor pointers
 * retained. The V50 eligibility predicates are unchanged.
 * Observed and adjusted are mutually exclusive outcomes. */
typedef struct FPSScriptCoverage {
    uint32_t resource;
    char name[9];
    long first,last_report;
    unsigned epoch,initial,environment,state,table,layout,recheck,adjusted,short_adjusted,detail_omitted,observed,short_observed;
} FPSScriptCoverage;
static FPSScriptCoverage fps_script_coverage;
static unsigned fps_script_coverage_epoch,fps_script_coverage_reports;
static int fps_script_coverage_open;

static void fps_script_coverage_report(long flip,const char *reason){
    FPSScriptCoverage *c=&fps_script_coverage;
    char line[640];
    if(!fps_script_coverage_open || fps_script_coverage_reports>=128u)return;
    snprintf(line,sizeof(line),"FPS-SCRIPT-COVERAGE: epoch=%u name=%s first_flip=%ld flip=%ld reason=%s initial=%u environment_refused=%u state_refused=%u table_refused=%u layout_refused=%u recheck_refused=%u adjusted=%u short_adjusted=%u detail_omitted=%u observed=%u short_observed=%u mode=%s; cumulative segment, not unique actors",
        c->epoch,c->name,c->first,flip,reason,c->initial,c->environment,c->state,
        c->table,c->layout,c->recheck,c->adjusted,c->short_adjusted,c->detail_omitted,
        c->observed,c->short_observed,fps_timing_script_trial?"adjust":"observe");
    fps_timing_log(line);c->last_report=flip;
    if(++fps_script_coverage_reports==128u)
        fps_timing_log("FPS-SCRIPT-COVERAGE: summary report cap; wait policy unchanged");
}
static void fps_script_coverage_boundary(long flip,int eligible,const char name[9],uint32_t resource){
    FPSScriptCoverage *c=&fps_script_coverage;
    if(fps_script_coverage_open && (!eligible || resource!=c->resource || strcmp(name,c->name))){
        fps_script_coverage_report(flip,"boundary");fps_script_coverage_open=0;
    }
    if(!eligible)return;
    if(!fps_script_coverage_open){
        memset(c,0,sizeof(*c));c->resource=resource;memcpy(c->name,name,9);
        c->first=c->last_report=flip;c->epoch=++fps_script_coverage_epoch;
        fps_script_coverage_open=1;
    }else if(flip-c->last_report>=120L && fps_script_coverage_reports<128u){
        fps_script_coverage_report(flip,"sample");
    }
}


static uint32_t fps_script_trial_u32(const BYTE *p){
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 |
           (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
static void fps_script_trial_onflip(long flip,int eligible,const char name[9],uint32_t resource){
    static const BYTE wait_code[16]={0x8b,0x86,0x30,0x02,0x00,0x00,0x3b,0xc3,0x74,0x22,0x8b,0x8e,0x80,0x00,0x00,0x00};
    static const BYTE terminal_code[16]={0x38,0x9e,0x34,0x02,0x00,0x00,0x74,0x47,0x38,0x1d,0xc4,0xcf,0x60,0x00,0x74,0x3f};
    static const BYTE store_code[16]={0x89,0xbe,0x30,0x02,0x00,0x00,0xe8,0xa2,0x87,0x0d,0x00,0x3d,0x03,0x08,0x00,0x00};
    static const BYTE ctor_code[16]={0x89,0xbe,0x4c,0x02,0x00,0x00,0x66,0x81,0x3f,0x00,0x41,0x74,0x5c,0x8b,0x86,0x4c};
    static const BYTE layout_code[16]={0x8b,0xc1,0x74,0x09,0x8a,0x48,0x01,0x40,0x80,0xf9,0xff,0x75,0xf7,0x8d,0x70,0x04};
    fps_script_trial_active=0;fps_script_trial_flip=flip;
    /* Keep the legacy heading experiment isolated. FPSTimingTrace
     * is already required by the enclosing diagnostic entry point. */
    fps_script_trial_collect=fps_timing_enabled && fps_timing_reports<FPS_TIMING_LIMIT;
    if(!eligible || fps_timing_heading_trial || (!fps_script_trial_collect && !fps_timing_script_trial)){
        if(fps_script_trial_collect)fps_script_coverage_boundary(flip,0,name,resource);
        return;
    }
    if(!fps_script_trial_attempted){
        fps_script_trial_attempted=1;
        fps_script_trial_verified=fps_timing_sig(0x4078abu,wait_code,sizeof(wait_code)) &&
            fps_timing_sig(0x407957u,terminal_code,sizeof(terminal_code)) &&
            fps_timing_sig(0x405fc3u,store_code,sizeof(store_code)) &&
            fps_timing_sig(0x407638u,ctor_code,sizeof(ctor_code)) &&
            fps_timing_sig(0x4defc2u,layout_code,sizeof(layout_code));
        fps_timing_log(fps_script_trial_verified?
            "FPS-SCRIPT-CADENCE: common terminal-wait native signatures verified":
            "FPS-SCRIPT-CADENCE: refused native signatures; waits unchanged");
    }
    fps_script_trial_active=fps_script_trial_verified;
    if(fps_script_trial_collect)fps_script_coverage_boundary(flip,fps_script_trial_active,name,resource);
}

static void fps_script_trial_adjust(void *obj){
    uintptr_t actor=(uintptr_t)obj,field;
    uint32_t vt,mode=1,g1=1,g2=1,bounds[4],trg[3],again[3],pair[2],node,ip,duration,current;
    uint16_t init_flags;
    BYTE body[0x330],header[12],raw[512],skip=1;
    size_t command,node_size;
    MEMORY_BASIC_INFORMATION mbi;
    SpiderScriptWaitTrial plan;
    char line[384];
    if(!fps_timing_read(actor,&vt,4) || vt!=0x53b2e8u ||
       !fps_timing_read(actor+0x46u,&init_flags,2) || !(init_flags&4u))return;
    if(fps_script_trial_collect)++fps_script_coverage.initial;
    if(!fps_timing_read(0x60cfa4u,&mode,4) || mode ||
       !fps_timing_read(0x5fae98u,&g1,4) || g1 ||
       !fps_timing_read(0x60cfb0u,&g2,4) || g2 ||
       !fps_timing_read(0x60cfc4u,&skip,1) || skip ||
       !fps_timing_read(0x60d214u,bounds,sizeof(bounds)) ||
       bounds[2]>=bounds[3] || bounds[3]-bounds[2]>0x2000000u ||
       actor<bounds[2] || actor>=bounds[3] || (actor&31u) ||
       bounds[3]-actor<sizeof(body) ||
       !fps_timing_read(actor,body,sizeof(body))){if(fps_script_trial_collect)++fps_script_coverage.environment;return;}
    /* Initial live class, literal terminal wait, no motion, special
     * effect cadence, event or auxiliary counters. Other wait forms
     * (including movement precomputation on certain levels) unchanged. */
    if(fps_script_trial_u32(body)!=vt ||
       spider_wait_word(body+0x38u)!=203u ||
       (spider_wait_word(body+0x46u)&0x44u)!=4u ||
       body[0x20cu]!=1u || body[0x210u] || body[0x211u] ||
       (body[0x44u]&1u) || (fps_script_trial_u32(body+0x218u)&0x180u) ||
       (fps_script_trial_u32(body+0x2a8u)&0x4000u) ||
       fps_script_trial_u32(body+0x238u) ||
       fps_script_trial_u32(body+0x2b0u) || fps_script_trial_u32(body+0x2b4u) ||
       fps_script_trial_u32(body+0x60u) || fps_script_trial_u32(body+0x64u) ||
       fps_script_trial_u32(body+0x68u) || spider_wait_word(body+0x88u) ||
       spider_wait_word(body+0x8au) || spider_wait_word(body+0x8cu) ||
       fps_script_trial_u32(body+0x328u) ||
       spider_wait_word(body+0x32cu)!=0xffffu){if(fps_script_trial_collect)++fps_script_coverage.state;return;}
    current=fps_script_trial_u32(body+0x230u);
    if(!current || current>65535u){if(fps_script_trial_collect)++fps_script_coverage.state;return;}
    node=spider_wait_word(body+0xdeu);ip=fps_script_trial_u32(body+0x24cu);
    if(!fps_timing_read(0x6b4668u,trg,sizeof(trg)) ||
       trg[0]<bounds[2] || trg[0]>=bounds[3] || (trg[0]&3u) ||
       trg[2]<2u || trg[2]>8192u || node>=trg[2]-1u ||
       bounds[3]-trg[0]<12u+4u*trg[2] || trg[1]!=trg[0]+12u ||
       !fps_timing_read(trg[0],header,sizeof(header)) ||
       fps_script_trial_u32(header)!=0x4752545fu ||
       fps_script_trial_u32(header+4)!=0x10002u ||
       fps_script_trial_u32(header+8)!=trg[2] ||
       !fps_timing_read(trg[1]+4u*node,pair,sizeof(pair)) ||
       pair[0]<trg[0]+12u+4u*trg[2] || pair[1]<=pair[0] ||
       pair[1]>bounds[3] || (pair[0]&1u) || (pair[1]&1u)){if(fps_script_trial_collect)++fps_script_coverage.table;return;}
    node_size=pair[1]-pair[0];
    if(node_size>sizeof(raw) || !fps_timing_read(pair[0],raw,node_size) ||
       !spider_wait_single_node(raw,node_size,pair[0]&3u,trg[2],&command,&duration) ||
       ip!=pair[0]+command+4u || current!=duration ||
       !(fps_timing_script_trial?spider_wait_trial_plan_for_cap(duration,fps_timing_script_cap,&plan):
         spider_wait_trial_plan(duration,&plan))){if(fps_script_trial_collect)++fps_script_coverage.layout;return;}
    field=actor+0x230u;
    /* Recheck the live resource and wait field; write exactly one
     * aligned DWORD in the native writable object, before its first
     * timing update. No retained pointer or repeated initialization. */
    if(!fps_timing_read(0x6b4668u,again,sizeof(again)) || memcmp(trg,again,sizeof(trg)) ||
       !fps_timing_read(actor+0x46u,&init_flags,2) || (init_flags&0x44u)!=4u ||
       !fps_timing_read(field,&current,4) || current!=duration ||
       VirtualQuery((void*)field,&mbi,sizeof(mbi))!=sizeof(mbi) ||
       mbi.State!=MEM_COMMIT || mbi.Protect!=PAGE_READWRITE ||
       field<(uintptr_t)mbi.BaseAddress ||
       mbi.RegionSize<4u || field-(uintptr_t)mbi.BaseAddress>mbi.RegionSize-4u){if(fps_script_trial_collect)++fps_script_coverage.recheck;return;}
    /* In control runs, use exactly the same authentication and
     * eligibility checks but never write the native wait. The model
     * is the hypothetical 30Hz plan. Actual adjustments use the cap
     * model; neither is a measured wait duration. */
    if(!fps_timing_script_trial){
        if(!fps_script_trial_collect)return;
        ++fps_script_coverage.observed;
        if(duration<=4u)++fps_script_coverage.short_observed;
        if(fps_script_trial_reports<256u){
            ++fps_script_trial_reports;
            snprintf(line,sizeof(line),"FPS-SCRIPT-OBSERVE: id=%u flip_before=%ld node=%u original=%u epoch=%u name=%s; native wait unchanged",
                fps_script_trial_reports,fps_script_trial_flip,node,duration,
                fps_script_coverage.epoch,fps_script_coverage.name);
            fps_timing_log(line);
            if(fps_script_trial_reports==256u)
                fps_timing_log("FPS-SCRIPT-OBSERVE: report cap; native waits unchanged");
        }else ++fps_script_coverage.detail_omitted;
        return;
    }
    memcpy((void*)field,&plan.adjusted,4);
    if(!fps_script_trial_collect)return;
    ++fps_script_coverage.adjusted;
    if(duration<=4u)++fps_script_coverage.short_adjusted;
    if(fps_script_trial_reports<256u){
        ++fps_script_trial_reports;
        snprintf(line,sizeof(line),"FPS-SCRIPT-CADENCE: id=%u flip_before=%ld node=%u original=%u adjusted=%u native_span=%u reference_span=%u trial_span=%u epoch=%u name=%s cap=%u; modeled common terminal wait (phase zero)",
            fps_script_trial_reports,fps_script_trial_flip,node,duration,plan.adjusted,
            plan.native_span,plan.reference_span,plan.trial_span,
            fps_script_coverage.epoch,fps_script_coverage.name,fps_timing_script_cap);
        fps_timing_log(line);
        if(fps_script_trial_reports==256u)
            fps_timing_log("FPS-SCRIPT-CADENCE: report cap; trial remains enabled");
    }else ++fps_script_coverage.detail_omitted;
}
#endif
