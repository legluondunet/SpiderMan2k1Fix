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
static int fps_timing_enabled;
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

static void SpiderFPSTiming_Init(int enabled,void (*logger)(const char *)) {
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
    fps_timing_enabled=0;
    if(!enabled || !logger)return;
    if(sizeof(void*)!=4 || (uintptr_t)GetModuleHandleA(NULL)!=0x400000u ||
       !fps_timing_sig(0x455e62u,level_copy,sizeof(level_copy)) ||
       !fps_timing_sig(0x4de770u,level_id,sizeof(level_id)) ||
       !fps_timing_sig(0x4dec2bu,resource_store,sizeof(resource_store)) ||
       !fps_timing_sig(0x4e5d2bu,timer,sizeof(timer)) ||
       !fps_timing_sig(0x460ed0u,body_time,sizeof(body_time))){
        logger("FPS-TIMING: refused; original native signatures differ");
        return;
    }
    fps_timing_log=logger;fps_timing_enabled=1;
    logger("FPS-TIMING: read-only level/timer sampling armed; no FPS changes; trace_version=3");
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
    if(!fps_timing_enabled || fps_timing_reports>=FPS_TIMING_LIMIT)return;
    if(!fps_timing_thread)fps_timing_thread=GetCurrentThreadId();
    if(fps_timing_thread!=GetCurrentThreadId())return;
    if(!fps_timing_read(0x68285cu,raw,sizeof(raw)) ||
       !fps_timing_read(0x6b4668u,&now.resource,sizeof(now.resource)) ||
       !fps_timing_read(0x6b4ca0u,now.timer,sizeof(now.timer)) ||
       !fps_timing_read(0x5fae98u,&now.gate1,sizeof(now.gate1)) ||
       !fps_timing_read(0x60cfb0u,&now.gate2,sizeof(now.gate2))){
        fps_timing_enabled=0;fps_obj_active=0;
        fps_timing_log("FPS-TIMING: read failed; diagnostic disabled");
        return;
    }
    fps_timing_name(now.name,raw);
    now.context=(menu?1u:0u)|(world?2u:0u)|(fmv?4u:0u)|(pause?8u:0u)|(foreground?16u:0u);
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
    fps_obj_onflip(flip,now.context==0x12u && now.resource &&
        !now.gate1 && !now.gate2 && !strcmp(now.name,"l5a1_t"),
        changed || (valid && (flip-last.flip!=1 || now.ms-last.ms>250u)),
        !changed && flip-prev.flip>=(long)FPS_TIMING_INTERVAL);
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
        fps_obj_active=0;
        fps_timing_log("FPS-TIMING: diagnostic report cap reached; game unchanged");
    }
}
#endif
