#ifndef SPIDER_FPS_TIMING_TRACE_H
#define SPIDER_FPS_TIMING_TRACE_H
/* Read-only #152 reconnaissance. Original PE32 SHA-256 verified by caller.
 * Names are native level requests, not proof of completed level load.
 * V3 adds opt-in diagnostic CALL observers in fps_object_timing_trace.h. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define FPS_TIMING_LIMIT 512u
#define FPS_TIMING_INTERVAL 120u
static int fps_timing_enabled,fps_timing_heading_trial,fps_timing_script_trial;
/* Functional policy is independent of diagnostic logging and its report cap. */
static int fps_timing_fixed60;
static unsigned fps_timing_script_cap;
static void (*fps_timing_log)(const char *);
static DWORD fps_timing_thread;
static unsigned fps_timing_reports;

static int fps_timing_read(uintptr_t address,void *out,SIZE_T length) {
    SIZE_T got=0;
    return ReadProcessMemory(GetCurrentProcess(),(LPCVOID)address,out,length,&got)
      && got==length;
}

static int fps_timing_sig(uintptr_t address,const BYTE *bytes,SIZE_T length) {
    BYTE found[32];
    return length<=sizeof(found) && fps_timing_read(address,found,length)
      && !memcmp(found,bytes,length);
}

#include "savestate_timer_native.h"
#include "effect_wait_policy.h"

/* Shared signature gate, independent of debug sampling or FPS policy. */
static int fps_timing_native_supported(void) {
    static const BYTE level_copy[]={
        0x8d,0x0c,0x80,0x6a,0x09,0x68,0x5c,0x28,0x68,0x00,
        0x8b,0x14,0x8d,0x1c,0xa5,0x54,0x00,0x52,0xe8,0x67,0x07,0x09,0x00};
    static const BYTE level_id[]={
        0xa0,0x5c,0x28,0x68,0x00,0x0f,0xbe,0x0d,0x5d,0x28,0x68,0x00};
    static const BYTE resource_store[]={0xa3,0x68,0x46,0x6b,0x00};
    static const BYTE timer[]={
        0xa1,0x98,0xae,0x5f,0x00,0x85,0xc0,0x75,0x16,
        0xa1,0xb0,0xcf,0x60,0x00,0x85,0xc0,0x75,0x0d,
        0x8b,0x15,0xa8,0x4c,0x6b,0x00,0x42,0x89,0x15,0xa8,0x4c,0x6b,0x00};
    static const BYTE body_time[]={0x56,0x8b,0xf1,0x66,0x8b,0x46,0x46,0xa8,0x04,0x74,0x27};
    if(sizeof(void*)!=4 || (uintptr_t)GetModuleHandleA(NULL)!=0x400000u ||
       !fps_timing_sig(0x455e62u,level_copy,sizeof(level_copy)) ||
       !fps_timing_sig(0x4de770u,level_id,sizeof(level_id)) ||
       !fps_timing_sig(0x4dec2bu,resource_store,sizeof(resource_store)) ||
       !fps_timing_sig(0x4e5d2bu,timer,sizeof(timer)) ||
       !fps_timing_sig(0x460ed0u,body_time,sizeof(body_time)))return 0;
    return 1;
}

#include "fps_mysterio_trace.h"

static void SpiderFPSTiming_Init(int enabled,int timer_requested,int heading_trial,unsigned fps_cap,void (*logger)(const char *)) {
    int script_trial=spider_effect_wait_requested(fps_cap);
    fps_timing_enabled=0;fps_timing_heading_trial=0;fps_timing_script_trial=0;fps_timing_fixed60=0;
    if((!enabled && !script_trial && fps_cap!=60u) || !logger)return;
    if(!fps_timing_native_supported()){
        logger("FPS-TIMING: refused; original native signatures differ");
        return;
    }
    fps_timing_log=logger;fps_timing_enabled=enabled;
    fps_timing_script_trial=script_trial;
    fps_timing_script_cap=fps_cap;
    fps_timing_fixed60=fps_cap==60u;
    if(fps_timing_fixed60)logger("FPS-FIXED-LOGIC: built-in 60 FPS policy armed independently of diagnostics");
    fps_timing_heading_trial=enabled && heading_trial && !script_trial;
    if(!enabled){
        logger("FPS-SCRIPT-CADENCE: built-in >20 FPS/uncapped correction without timing diagnostics");
        return;
    }
    spider_state_timer_report_startup(timer_requested);
    logger(fps_timing_heading_trial?"FPS-HEADING-TRIAL: enabled for configured 30 FPS; guarded scene-local experiment":
                         "FPS-HEADING-TRIAL: disabled; native heading unchanged");
    logger(script_trial?"FPS-SCRIPT-CADENCE: built-in >20 FPS/uncapped terminal-wait normalization; heading workaround OFF":
                        "FPS-SCRIPT-CADENCE: disabled; native terminal waits unchanged; passive candidate observation when heading trial OFF");
    logger("FPS-TIMING: level/timer sampling armed; no FPS changes; trace_version=52; F7 expected release / F8 control regained; F3/F4 detached allocation lifecycle and opcode15 observation; no live restore; optional heading trial separately reported");
}

typedef struct SpiderFPSTimingSample {
    char name[9];
    uint32_t resource,timer[3],gate1,gate2;
    unsigned context;
    DWORD ms;
    long flip;
} SpiderFPSTimingSample;

/* Copy only a strict ordinary chapter/act name. Other modes deliberately
 * remain unknown; no unbounded string reads or pointer dereferencing. */
static void fps_timing_name(char dest[9],const char raw[9]) {
    memset(dest,0,9);
    if(raw[0]=='l' && raw[1]>='1' && raw[1]<='9' &&
       raw[2]=='a' && raw[3]>='1' && raw[3]<='9' &&
       raw[4]=='_' && raw[5]=='t' && raw[6]==0)
        memcpy(dest,raw,7);
    else memcpy(dest,"unknown",8);
}

#include "fps_object_timing_trace.h"

/* User-observed milestones, independent of automatic window reports.
 * High bit only; no key injection, key consumption hook or pad changes.
 * Re-arm after release, and never inherit a held key on context entry. */
static void fps_timing_marker(const SpiderFPSTimingSample *s,int eligible,int valid_window) {
    static unsigned armed,sequence;
    unsigned held=0,edges,i,j;
    uint32_t owner=0,step=0,ip=0,mode=0;
    BYTE script[0x18],request=0,space=0;
    int script_ok,mode_ok,request_ok,space_ok;
    SYSTEMTIME local;
    char line[640];
    if(!eligible){armed=0;return;}
    if(sequence>=64u)return;
    if(GetAsyncKeyState(VK_F7)&0x8000)held|=1u;
    if(GetAsyncKeyState(VK_F8)&0x8000)held|=2u;
    edges=held&armed;
    armed=(~held)&3u;
    if(!edges)return;
    GetLocalTime(&local);
    /* Existing SHA-matched script manager fields (quick_exit_f12.c);
     * candidate state, not proof of actual player control. Read once,
     * never write or call the script manager. */
    script_ok=fps_timing_read(0x6a9038u,&owner,sizeof(owner)) &&
        owner>=0x10000u && owner<=UINT32_MAX-0x1bcu &&
        fps_timing_read((uintptr_t)owner+0x1a4u,script,sizeof(script));
    if(script_ok){memcpy(&step,script+4,4);memcpy(&ip,script+0x14,4);}
    mode_ok=fps_timing_read(0x60cfa4u,&mode,sizeof(mode));
    request_ok=fps_timing_read(0x60cfc4u,&request,sizeof(request));
    space_ok=fps_timing_read(0x661200u,&space,sizeof(space));
    for(i=0;i<2u && sequence<64u;++i){
        if(!(edges&(1u<<i)))continue;
        ++sequence;
        snprintf(line,sizeof(line),
            "FPS-MARK: id=%u key=F%u event=%s flip=%ld local=%04u-%02u-%02uT%02u:%02u:%02u.%03u ms=%lu "
            "name=%s context=0x%02X resource=%u ticks=%u,%u,%u gate1=%u gate2=%u "
            "script_read=%d script_context=%d script_active=%d script_allow=%d script_step=%u script_ip=%08lX "
            "mode_read=%d mode_request=%u skip_read=%d skip_request=%u action_read=%d space_action_raw=%u",
            sequence,7u+i,i?"control_regained":"expected_release",s->flip,
            (unsigned)local.wYear,(unsigned)local.wMonth,(unsigned)local.wDay,
            (unsigned)local.wHour,(unsigned)local.wMinute,(unsigned)local.wSecond,(unsigned)local.wMilliseconds,
            (unsigned long)s->ms,s->name,s->context,s->resource!=0u,
            (unsigned)s->timer[0],(unsigned)s->timer[1],(unsigned)s->timer[2],
            (unsigned)s->gate1,(unsigned)s->gate2,script_ok,
            script_ok?(int)script[8]:-1,script_ok?(int)script[0x10]:-1,
            script_ok?(int)script[0]:-1,(unsigned)step,(unsigned long)ip,
            mode_ok,(unsigned)mode,request_ok,(unsigned)request,space_ok,(unsigned)space);
        fps_timing_log(line);
        /* Snapshot the unfinished object window without resetting it or
         * duplicating regular FPS-OBJECT records. Explicit invalid flag
         * when the current Flip changes context or has a long gap. */
        snprintf(line,sizeof(line),"FPS-MARK-WINDOW: id=%u flip=%ld valid=%d calls=%u frames_before_current=%u dropped=%u class_dropped=%u",
            sequence,s->flip,valid_window && fps_obj_active,
            valid_window && fps_obj_active?fps_obj_calls:0u,
            valid_window && fps_obj_active?fps_obj_frames:0u,
            valid_window && fps_obj_active?fps_obj_dropped:0u,
            valid_window && fps_obj_active?fps_obj_class_dropped:0u);
        fps_timing_log(line);
        if(valid_window && fps_obj_active)
            for(j=0;j<FPS_OBJ_SITES;++j){
                const FPSObjStats *p=&fps_obj_totals[j];
                if(!p->n)continue;
                snprintf(line,sizeof(line),
                    "FPS-MARK-OBJECT: id=%u site=%08lX n=%u init=%u gate=%u race=%u hist=%u,%u,%u,%u,%u,%u,%u,%u,%u stamp_mismatch=%u acc_mismatch=%u",
                    sequence,(unsigned long)fps_obj_site[j],p->n,p->init,p->gate,p->race,
                    p->hist[0],p->hist[1],p->hist[2],p->hist[3],p->hist[4],p->hist[5],p->hist[6],p->hist[7],p->hist[8],
                    p->stamp_mismatch,p->acc_mismatch);
                fps_timing_log(line);
            }
    }
}


#include "savestate_capture.h"
#include "fps_venom_script_trace.h"
#include "fps_player_script_trace.h"
#include "fps_player_heading_trace.h"
#include "fps_venom_signal_trace.h"
#include "fps_logic_loop_trace.h"

static void SpiderFPSTiming_OnFlip(long flip,int menu,int world,int fmv,int pause,int foreground) {
    static SpiderFPSTimingSample prev,last;
    static int valid;
    /* Histogram of the third native counter deltas between adjacent observed
     * Flips in each stable window: 0,1,2,3,>=4. These are not object updates.
     * Nonconsecutive Flip observations are counted separately. */
    static unsigned d3hist[5],d3gap;
    SpiderFPSTimingSample now={0};
    char raw[9],line[512];
    int changed;
    if((!fps_timing_enabled || fps_timing_reports>=FPS_TIMING_LIMIT) && !fps_timing_script_trial && !fps_timing_fixed60)return;
    if(!fps_timing_thread)fps_timing_thread=GetCurrentThreadId();
    if(fps_timing_thread!=GetCurrentThreadId())return;
    if(!fps_timing_read(0x68285cu,raw,sizeof(raw)) ||
       !fps_timing_read(0x6b4668u,&now.resource,sizeof(now.resource)) ||
       !fps_timing_read(0x6b4ca0u,now.timer,sizeof(now.timer)) ||
       !fps_timing_read(0x5fae98u,&now.gate1,sizeof(now.gate1)) ||
       !fps_timing_read(0x60cfb0u,&now.gate2,sizeof(now.gate2))){
        fps_timing_enabled=0;fps_timing_script_trial=0;fps_timing_fixed60=0;fps_logic_eligible=0;fps_script_trial_active=0;
        fps_obj_active=0;fps_venom_active=0;fps_player_active=0;
        fps_timing_log("FPS-TIMING: read failed; diagnostics and guarded timing corrections disabled");
        return;
    }
    fps_timing_name(now.name,raw);
    now.context=(menu?1u:0u)|(world?2u:0u)|(fmv?4u:0u)|(pause?8u:0u)|(foreground?16u:0u);
    /* Functional-only path: preserve eligibility and the authenticated hook,
     * but skip the unrelated probes, keyboard markers and window reports. */
    if(!fps_timing_enabled || fps_timing_reports>=FPS_TIMING_LIMIT){
        fps_script_trial_onflip(flip,now.context==0x12u && now.resource &&
            !now.gate1 && !now.gate2,now.name,now.resource);
        if(fps_script_trial_active && !fps_obj_install())fps_script_trial_active=0;
        if(fps_timing_fixed60)fps_logic_onflip(now.context==0x12u && now.resource && !now.gate1 && !now.gate2);
        return;
    }
    now.ms=GetTickCount();now.flip=flip;
    changed=!valid || strcmp(now.name,prev.name) || now.context!=prev.context ||
            (!!now.resource)!=(!!prev.resource) ||
            (!!now.gate1)!=(!!prev.gate1) || (!!now.gate2)!=(!!prev.gate2);
    if(changed){
        memset(d3hist,0,sizeof(d3hist));
        d3gap=0;
    }else if(flip>last.flip && flip-last.flip==1){
        uint32_t delta=now.timer[2]-last.timer[2];
        ++d3hist[delta<4u?delta:4u];
    }else{
        ++d3gap;
    }
    spider_state_probe(&now,now.context==0x12u && now.resource &&
        !now.gate1 && !now.gate2 && !strcmp(now.name,"l5a1_t"));
    fps_timing_marker(&now,foreground && world && !menu && !pause && now.resource &&
        !strcmp(now.name,"l5a1_t"),valid && !changed && flip-last.flip==1 && now.ms-last.ms<=250u);
    fps_script_trial_onflip(flip,now.context==0x12u && now.resource &&
        !now.gate1 && !now.gate2,now.name,now.resource);
    fps_obj_onflip(flip,now.context==0x12u && now.resource &&
        !now.gate1 && !now.gate2 && !strcmp(now.name,"l5a1_t"),
        changed || (valid && (flip-last.flip!=1 || now.ms-last.ms>250u)),
        !changed && flip-prev.flip>=(long)FPS_TIMING_INTERVAL);
    fps_venom_onflip(flip,now.context==0x12u && now.resource &&
        !now.gate1 && !now.gate2 && !strcmp(now.name,"l5a1_t"));
    fps_player_onflip(flip,now.context==0x12u && now.resource &&
        !now.gate1 && !now.gate2 && !strcmp(now.name,"l5a1_t"));
    fps_heading_onflip(fps_player_active);
    fps_signal_onflip(flip,now.context==0x12u && now.resource &&
        !now.gate1 && !now.gate2 && !strcmp(now.name,"l5a1_t"));
    fps_logic_onflip(now.context==0x12u && now.resource &&
        !now.gate1 && !now.gate2);
    last=now;
    if(!changed && flip-prev.flip<(long)FPS_TIMING_INTERVAL)return;
    snprintf(line,sizeof(line),
      "FPS-TIMING: flip=%ld name=%s resource=%d context=0x%02X gate1=%u gate2=%u "
      "ticks=%u,%u,%u window=%s dflip=%ld ms=%lu dticks=%u,%u,%u "
      "d3hist=%u,%u,%u,%u,%u d3gap=%u",
      flip,now.name,now.resource!=0,now.context,(unsigned)now.gate1,(unsigned)now.gate2,
      (unsigned)now.timer[0],(unsigned)now.timer[1],(unsigned)now.timer[2],
      changed?"transition":"sample",changed?0L:flip-prev.flip,
      (unsigned long)(changed?0u:now.ms-prev.ms),
      changed?0u:(unsigned)(now.timer[0]-prev.timer[0]),
      changed?0u:(unsigned)(now.timer[1]-prev.timer[1]),
      changed?0u:(unsigned)(now.timer[2]-prev.timer[2]),
      d3hist[0],d3hist[1],d3hist[2],d3hist[3],d3hist[4],d3gap);
    fps_timing_log(line);prev=now;valid=1;
    memset(d3hist,0,sizeof(d3hist));d3gap=0;
    if(++fps_timing_reports==FPS_TIMING_LIMIT){
        fps_obj_active=0;fps_venom_active=0;fps_player_active=0;
        fps_script_coverage_boundary(flip,0,now.name,now.resource);
        fps_script_trial_collect=0;
        fps_timing_enabled=0;
        if(!fps_timing_script_trial)fps_script_trial_active=0;
        fps_timing_log("FPS-TIMING: diagnostic report cap reached; guarded functional timing policy unchanged");
    }
}
#endif

