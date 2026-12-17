#ifndef SPIDER_SPARK_DEPTH_FIX_H
#define SPIDER_SPARK_DEPTH_FIX_H
/* Permanent shared CSpark renderer correction (#146).
 * Validated with build 459. No level, emitter, asset, aspect, logging or
 * configuration dependency; no global depth, blending or other draw changes.
 * Preserve the original arguments if the native transform/range checks fail. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

static void (*spark_depth_trace_log)(const char *);
static unsigned spark_depth_draw_count;
static DWORD spark_depth_draw_last;
static unsigned spark_depth_applied_count,spark_depth_refused_count;
static DWORD spark_depth_project_thread;
static int spark_depth_project_valid;
static float spark_depth_world[4],spark_depth_clip[4],spark_depth_view_z,spark_depth_expected_w;
static const float spark_depth_bias=7.071072578430176f;
#define SPARK_TRANSFORM_EPSILON 0.0001f
typedef void (__cdecl *SparkDrawFn)(uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,
    uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t);
static int spark_depth_read(uintptr_t addr,void *dst,SIZE_T length) {
    SIZE_T got=0;
    return addr && ReadProcessMemory(GetCurrentProcess(),(const void*)addr,dst,length,&got) && got==length;
}
/* Authenticate every original CALL before changing any site; rollback on failure. */
static int spark_install_calls(void (*logger)(const char*),const uintptr_t *sites,
    const BYTE (*original)[5],const uintptr_t *hooks,unsigned count) {
    uintptr_t pages[5];DWORD old[5],discard;BYTE patch[5][5],actual[5];
    SYSTEM_INFO si;unsigned i,j,n=0,protected_count=0;int ok=1;
    if(!logger || !count || count>5u || sizeof(void*)!=4 || (uintptr_t)GetModuleHandleA(NULL)!=0x400000u)return 0;
    GetSystemInfo(&si);
    if(!si.dwPageSize || (si.dwPageSize&(si.dwPageSize-1u)))return 0;
    for(i=0;i<count;i++) {
        uintptr_t page=sites[i]&~((uintptr_t)si.dwPageSize-1u);
        uint32_t rel=(uint32_t)(hooks[i]-(sites[i]+5u));
        if(sites[i]+4u-page>=si.dwPageSize ||
           !spark_depth_read(sites[i],actual,5u) || memcmp(actual,original[i],5u)) {
            logger("SPARK-CALLS: REFUSED original CALL signature; renderer unchanged");return 0;
        }
        patch[i][0]=0xe8;memcpy(patch[i]+1,&rel,4u);
        for(j=0;j<n && pages[j]!=page;j++){}
        if(j==n)pages[n++]=page;
    }
    for(i=0;i<n;i++) {
        if(!VirtualProtect((void*)pages[i],si.dwPageSize,PAGE_EXECUTE_READWRITE,&old[i]))break;
        ++protected_count;
    }
    if(protected_count!=n) {
        while(protected_count) {
            --protected_count;
            VirtualProtect((void*)pages[protected_count],si.dwPageSize,old[protected_count],&discard);
        }
        logger("SPARK-CALLS: REFUSED page protection; renderer unchanged");return 0;
    }
    for(i=0;i<count;i++)memcpy((void*)sites[i],patch[i],5u);
    for(i=0;i<count;i++)
        if(memcmp((const void*)sites[i],patch[i],5u) ||
           !FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5u))ok=0;
    if(!ok)for(i=0;i<count;i++) {
        memcpy((void*)sites[i],original[i],5u);
        FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5u);
    }
    for(i=n;i>0;i--)
        if(!VirtualProtect((void*)pages[i-1u],si.dwPageSize,old[i-1u],&discard))
            logger("SPARK-CALLS: WARNING code-page protection restoration failed");
    if(!ok){logger("SPARK-CALLS: REFUSED original calls restored");return 0;}
    return 1;
}
/* Original 0x473701 sets the native depth interval, and 0x473718
 * multiplies view matrix 0x56e778 by projection matrix 0x56e570.
 * Capture the native transform result, and independently reconstruct its W.
 * No global matrix writes or invocation of extra game render functions. */
typedef float* (__cdecl *SparkProjectFn)(float*,const float*);
static float* __cdecl spark_depth_project(float *out,const float *in) {
    float *result=((SparkProjectFn)(uintptr_t)0x402700u)(out,in);
    float view[16],projection[16],camera[4];
    unsigned col,row;
    spark_depth_project_valid=0;
    spark_depth_project_thread=GetCurrentThreadId();
    if(!result || !in)return result;
    /* Native matrices are in fixed authenticated image storage. */
    memcpy(view,(const void*)(uintptr_t)0x56e778u,sizeof(view));
    memcpy(projection,(const void*)(uintptr_t)0x56e570u,sizeof(projection));
    memcpy(spark_depth_world,in,sizeof(spark_depth_world));
    memcpy(spark_depth_clip,result,sizeof(spark_depth_clip));
    for(col=0;col<4u;col++){
        camera[col]=0.0f;
        for(row=0;row<4u;row++)camera[col]+=spark_depth_world[row]*view[row*4u+col];
    }
    spark_depth_view_z=camera[2];
    spark_depth_expected_w=0.0f;
    for(row=0;row<4u;row++)spark_depth_expected_w+=camera[row]*projection[row*4u+3u];
    /* Do not assume a perspective convention unless the matrix and native
     * transform agree. The native camera coordinate must be affine. */
    if(!isfinite(spark_depth_clip[3]) || !isfinite(spark_depth_expected_w) ||
       !isfinite(spark_depth_view_z) || !isfinite(camera[3]) ||
       fabsf(camera[3]-1.0f)>0.001f ||
       fabsf(projection[3])>SPARK_TRANSFORM_EPSILON ||
       fabsf(projection[7])>SPARK_TRANSFORM_EPSILON ||
       !isfinite(projection[11]) || projection[11]<=0.0f ||
       !isfinite(projection[15]) ||
       fabsf(spark_depth_clip[3]-spark_depth_expected_w)>0.01f*fmaxf(1.0f,fabsf(spark_depth_clip[3])))
        return result;
    spark_depth_project_valid=1;
    return result;
}
/* Correct the shared CSpark renderer after independent camera validation.
 * Negative original depth d maps to normalized 1+d/4096 at 0x5074ab.
 * Positive d maps to d/4096. Preserve the original 7.071-unit bias
 * but express it in camera-space distance relative to the near plane.
 * Native positive arguments are in depth-code units, not world units. */
static void __cdecl spark_depth_draw(uint32_t a,uint32_t b,uint32_t c,uint32_t d,uint32_t e,
    uint32_t f,uint32_t g,uint32_t h,uint32_t i,uint32_t j,uint32_t k) {
    DWORD now=spark_depth_trace_log?GetTickCount():0;
    float raw=0.0f,forward=0.0f,near_z=0.0f,far_z=0.0f,candidate=0.0f;
    float normalized=0.0f;
    uint32_t original_j=j;
    int projection_ok=spark_depth_project_valid && spark_depth_project_thread==GetCurrentThreadId();
    int candidate_ok=0,applied=0;
    spark_depth_project_valid=0; /* consume only the immediately preceding transform */
    memcpy(&raw,&j,4u);
    forward=raw;
    if(projection_ok && spark_depth_clip[3]>0.0f && isfinite(raw) &&
       fabsf(raw-(1.0f/spark_depth_clip[3]-spark_depth_bias))<=0.001f &&
       spark_depth_read(0x56817cu,&near_z,4u) && spark_depth_read(0x568180u,&far_z,4u) &&
       isfinite(near_z) && isfinite(far_z) && near_z>=0.0f && far_z>near_z &&
       isfinite(spark_depth_view_z) && spark_depth_view_z>=near_z && spark_depth_view_z<=far_z) {
        float biased_z=spark_depth_view_z-spark_depth_bias;
        if(biased_z>=near_z && biased_z<=far_z){
            /* 0x5074b7 multiplies the argument by (far-near)/4096;
             * the positive branch adds near before normalizing. */
            candidate=4096.0f*(biased_z-near_z)/(far_z-near_z);
            candidate_ok=isfinite(candidate) && candidate>0.0f && candidate<4096.0f;
        }
    }
    if(candidate_ok && raw<0.0f) {
        forward=candidate;memcpy(&j,&forward,4u);applied=1;
        if(spark_depth_applied_count<0xffffffffu)++spark_depth_applied_count;
    } else if(spark_depth_refused_count<0xffffffffu)++spark_depth_refused_count;
    if(spark_depth_trace_log && spark_depth_draw_count<1024u &&
       (!spark_depth_draw_count || (DWORD)(now-spark_depth_draw_last)>=50u)) {
        char line[576];
        normalized=(forward<0.0f?1.0f:0.0f)+forward/4096.0f;
        spark_depth_draw_last=now;
        snprintf(line,sizeof(line),"SPARK-DEPTH: SUBMIT n=%u ms=%lu args=%08lX,%08lX,%08lX,%08lX,%08lX,%08lX,%08lX,%08lX,%08lX,%08lX,%08lX world=(%.3f,%.3f,%.3f) viewZ=%.5f clipW=%.5f expectedW=%.5f near=%.3f far=%.3f proj_ok=%d candidate_ok=%d depth_raw=%.6f depth_candidate=%.6f depth_forward=%.6f normalized=%.6f applied=%d totals=%u/%u",
            ++spark_depth_draw_count,(unsigned long)now,(unsigned long)a,(unsigned long)b,(unsigned long)c,
            (unsigned long)d,(unsigned long)e,(unsigned long)f,(unsigned long)g,(unsigned long)h,
            (unsigned long)i,(unsigned long)original_j,(unsigned long)k,
            spark_depth_world[0],spark_depth_world[1],spark_depth_world[2],spark_depth_view_z,spark_depth_clip[3],spark_depth_expected_w,near_z,far_z,
            projection_ok,candidate_ok,raw,candidate,forward,normalized,applied,spark_depth_applied_count,spark_depth_refused_count);
        spark_depth_trace_log(line);
    }
    ((SparkDrawFn)(uintptr_t)0x507470u)(a,b,c,d,e,f,g,h,i,j,k);
}

static int spark_depth_fix_install(void (*logger)(const char*),int diagnostic) {
    static const uintptr_t sites[]={0x40f36eu,0x40f1dbu};
    static const BYTE original[2][5]={
        {0xe8,0xfd,0x80,0x0f,0x00},{0xe8,0x20,0x35,0xff,0xff}};
    const uintptr_t hooks[]={(uintptr_t)spark_depth_draw,(uintptr_t)spark_depth_project};
    if(!spark_install_calls(logger,sites,original,hooks,2u)) {
        if(logger)logger("SPARK-DEPTH: REFUSED; original renderer retained");
        return 0;
    }
    spark_depth_trace_log=diagnostic?logger:NULL;
    logger("SPARK-DEPTH: ACTIVE built-in shared CSpark camera-space depth correction; all levels");
    return 1;
}
#endif
