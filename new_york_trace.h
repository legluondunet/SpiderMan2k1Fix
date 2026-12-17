#ifndef SPIDER_NEW_YORK_TRACE_H
#define SPIDER_NEW_YORK_TRACE_H
/* Opt-in #146/#191 investigation; only authenticated retail PC.
 * Passive unless the separate spark-depth trial is explicitly enabled.
 * Trial changes only one depth argument in the generic spark draw CALL;
 * no model flags, camera, textures or global render-state changes. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

static void (*ny_trace_log)(const char *);
static unsigned ny_visibility_count,ny_creation_count,ny_draw_count;
static DWORD ny_draw_last;
static int ny_depth_trial;
static unsigned ny_depth_applied_count,ny_depth_refused_count;
static DWORD ny_project_thread;
static int ny_project_valid;
static float ny_world[4],ny_clip[4],ny_view_z,ny_expected_w;
static const float ny_depth_bias=7.071072578430176f;
#define NY_TRANSFORM_EPSILON 0.0001f
typedef void (__cdecl *NYVisibilityFn)(const char*,int,int,int);
typedef void* (__cdecl *NYLookupFn)(uint32_t);
typedef void* (__thiscall *NYSparkFn)(void*,const int32_t*,int,int,int);
typedef void (__cdecl *NYDrawFn)(uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,
    uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t);
typedef struct {
    void *ptr;
    uint32_t checksum;
    uint16_t flags_before;
    int before_ok;
} NYModelObservation;
static NYModelObservation ny_observed[3];
static unsigned ny_observed_count;
static DWORD ny_visibility_thread;
static int ny_read(uintptr_t addr,void *dst,SIZE_T length) {
    SIZE_T got=0;
    return addr && ReadProcessMemory(GetCurrentProcess(),(const void*)addr,dst,length,&got) && got==length;
}
static const char *ny_name(uint32_t checksum) {
    switch(checksum) {
    case 0x649f2c11u: return "NYSign01";
    case 0x31c1c986u: return "Sign_00";
    case 0x46c6f910u: return "Sign_01";
    default: return NULL;
    }
}
static void* __cdecl ny_lookup(uint32_t checksum) {
    void *result=((NYLookupFn)(uintptr_t)0x4c9230u)(checksum);
    if(ny_visibility_thread==GetCurrentThreadId() && ny_name(checksum) && ny_observed_count<3u) {
        NYModelObservation *o=&ny_observed[ny_observed_count++];
        o->ptr=result;o->checksum=checksum;
        o->before_ok=result && ny_read((uintptr_t)result+4u,&o->flags_before,2u);
    }
    return result;
}
static void __cdecl ny_visibility(const char *prefix,int first,int last,int visible) {
    char name[8]={0},line[320];
    unsigned i;
    int watch=ny_trace_log && ny_visibility_count<128u && !ny_visibility_thread &&
        ((ny_read((uintptr_t)prefix,name,7u) && memcmp(name,"NYSign",7u)==0) ||
         (ny_read((uintptr_t)prefix,name,6u) && memcmp(name,"Sign_",6u)==0));
    if(watch) {
        ny_visibility_thread=GetCurrentThreadId();
        ny_observed_count=0;memset(ny_observed,0,sizeof(ny_observed));
    }
    ((NYVisibilityFn)(uintptr_t)0x4e6a40u)(prefix,first,last,visible);
    if(watch) {
        ny_visibility_thread=0;
        snprintf(line,sizeof(line),"NEWYORK: VISIBILITY n=%u ms=%lu prefix=%s first=%d last=%d visible=%d matches=%u",
            ++ny_visibility_count,(unsigned long)GetTickCount(),name,first,last,visible,ny_observed_count);
        ny_trace_log(line);
        for(i=0;i<ny_observed_count;i++) {
            NYModelObservation *o=&ny_observed[i];
            uint16_t after=0;unsigned char region=0;uint16_t model=0;
            int ok=o->ptr && ny_read((uintptr_t)o->ptr+4u,&after,2u);
            int meta=o->ptr && ny_read((uintptr_t)o->ptr+0x1au,&model,2u) &&
                ny_read((uintptr_t)o->ptr+0x1fu,&region,1u);
            snprintf(line,sizeof(line),"NEWYORK: MODEL name=%s hash=%08lX ptr=%p flags-before=%04X flags-after=%04X before-ok=%d after-ok=%d model=%u region=%u meta-ok=%d",
                ny_name(o->checksum),(unsigned long)o->checksum,o->ptr,(unsigned)o->flags_before,
                (unsigned)after,o->before_ok,ok,(unsigned)model,(unsigned)region,meta);
            ny_trace_log(line);
        }
    }
}
/* Native constructor uses ECX=this, four stack DWORDs, RET 16.
 * Fastcall adapter consumes ECX and unused EDX, preserves callee cleanup. */
static void* __fastcall ny_spark(void *self,void *unused,const int32_t *position,int a,int b,int c) {
    void *result=((NYSparkFn)(uintptr_t)0x40f480u)(self,position,a,b,c);
    unsigned char data[0x4c];uint32_t vt=0,size=0;int32_t xyz[3];uint16_t lifetime=0;
    char line[256];
    (void)unused;
    if(ny_trace_log && ny_creation_count<256u && result &&
       ny_read((uintptr_t)result,data,sizeof(data))) {
        memcpy(&vt,data,4u);memcpy(xyz,data+0x10,12u);memcpy(&size,data+0x44,4u);
        memcpy(&lifetime,data+0x0e,2u);
        if(vt==0x53b3bcu) {
            snprintf(line,sizeof(line),"NEWYORK: SPARK-CREATE n=%u ms=%lu ptr=%p world=(%ld,%ld,%ld) code=%02X size=%08lX rgb=%u,%u,%u life=%u args=%d,%d,%d",
                ++ny_creation_count,(unsigned long)GetTickCount(),result,(long)xyz[0],(long)xyz[1],(long)xyz[2],
                (unsigned)data[0x43],(unsigned long)size,(unsigned)data[0x40],(unsigned)data[0x41],(unsigned)data[0x42],
                (unsigned)lifetime,a,b,c);
            ny_trace_log(line);
        }
    }
    return result;
}
/* Original 0x473701 sets the native depth interval, and 0x473718
 * multiplies view matrix 0x56e778 by projection matrix 0x56e570.
 * Capture the native transform result, and independently reconstruct its W.
 * No global matrix writes or invocation of extra game render functions. */
typedef float* (__cdecl *NYProjectFn)(float*,const float*);
static float* __cdecl ny_project(float *out,const float *in) {
    float *result=((NYProjectFn)(uintptr_t)0x402700u)(out,in);
    float view[16],projection[16],camera[4];
    unsigned col,row;
    ny_project_valid=0;
    ny_project_thread=GetCurrentThreadId();
    if(!ny_trace_log || !result || !in ||
       (!ny_depth_trial && ny_draw_count>=1024u))return result;
    /* Native matrices are in fixed authenticated image storage. */
    memcpy(view,(const void*)(uintptr_t)0x56e778u,sizeof(view));
    memcpy(projection,(const void*)(uintptr_t)0x56e570u,sizeof(projection));
    memcpy(ny_world,in,sizeof(ny_world));
    memcpy(ny_clip,result,sizeof(ny_clip));
    for(col=0;col<4u;col++){
        camera[col]=0.0f;
        for(row=0;row<4u;row++)camera[col]+=ny_world[row]*view[row*4u+col];
    }
    ny_view_z=camera[2];
    ny_expected_w=0.0f;
    for(row=0;row<4u;row++)ny_expected_w+=camera[row]*projection[row*4u+3u];
    /* Do not assume a perspective convention unless the matrix and native
     * transform agree. The native camera coordinate must be affine. */
    if(!isfinite(ny_clip[3]) || !isfinite(ny_expected_w) ||
       !isfinite(ny_view_z) || !isfinite(camera[3]) ||
       fabsf(camera[3]-1.0f)>0.001f ||
       fabsf(projection[3])>NY_TRANSFORM_EPSILON ||
       fabsf(projection[7])>NY_TRANSFORM_EPSILON ||
       !isfinite(projection[11]) || projection[11]<=0.0f ||
       !isfinite(projection[15]) ||
       fabsf(ny_clip[3]-ny_expected_w)>0.01f*fmaxf(1.0f,fabsf(ny_clip[3])))
        return result;
    ny_project_valid=1;
    return result;
}
/* One optional depth substitution, after independent camera validation.
 * Negative original depth d maps to normalized 1+d/4096 at 0x5074ab.
 * Positive d maps to d/4096. Preserve the original 7.071-unit bias
 * but express it in camera-space distance relative to the near plane.
 * Native positive arguments are in depth-code units, not world units. */
static void __cdecl ny_draw(uint32_t a,uint32_t b,uint32_t c,uint32_t d,uint32_t e,
    uint32_t f,uint32_t g,uint32_t h,uint32_t i,uint32_t j,uint32_t k) {
    DWORD now=GetTickCount();
    float raw=0.0f,forward=0.0f,near_z=0.0f,far_z=0.0f,candidate=0.0f;
    float normalized=0.0f;
    uint32_t original_j=j;
    int projection_ok=ny_project_valid && ny_project_thread==GetCurrentThreadId();
    int candidate_ok=0,applied=0;
    ny_project_valid=0; /* consume only the immediately preceding transform */
    memcpy(&raw,&j,4u);
    forward=raw;
    if(projection_ok && ny_clip[3]>0.0f && isfinite(raw) &&
       fabsf(raw-(1.0f/ny_clip[3]-ny_depth_bias))<=0.001f &&
       ny_read(0x56817cu,&near_z,4u) && ny_read(0x568180u,&far_z,4u) &&
       isfinite(near_z) && isfinite(far_z) && near_z>=0.0f && far_z>near_z &&
       isfinite(ny_view_z) && ny_view_z>=near_z && ny_view_z<=far_z) {
        float biased_z=ny_view_z-ny_depth_bias;
        if(biased_z>=near_z && biased_z<=far_z){
            /* 0x5074b7 multiplies the argument by (far-near)/4096;
             * the positive branch adds near before normalizing. */
            candidate=4096.0f*(biased_z-near_z)/(far_z-near_z);
            candidate_ok=isfinite(candidate) && candidate>0.0f && candidate<4096.0f;
        }
    }
    if(ny_depth_trial && candidate_ok && raw<0.0f) {
        forward=candidate;memcpy(&j,&forward,4u);applied=1;
        if(ny_depth_applied_count<0xffffffffu)++ny_depth_applied_count;
    } else if(ny_depth_trial && ny_depth_refused_count<0xffffffffu)++ny_depth_refused_count;
    normalized=(forward<0.0f?1.0f:0.0f)+forward/4096.0f;
    if(ny_trace_log && ny_draw_count<1024u &&
       (!ny_draw_count || (DWORD)(now-ny_draw_last)>=50u)) {
        char line[576];
        ny_draw_last=now;
        snprintf(line,sizeof(line),"NEWYORK: SPARK-SUBMIT n=%u ms=%lu args=%08lX,%08lX,%08lX,%08lX,%08lX,%08lX,%08lX,%08lX,%08lX,%08lX,%08lX world=(%.3f,%.3f,%.3f) viewZ=%.5f clipW=%.5f expectedW=%.5f near=%.3f far=%.3f proj_ok=%d candidate_ok=%d depth_raw=%.6f depth_candidate=%.6f depth_forward=%.6f normalized=%.6f applied=%d totals=%u/%u",
            ++ny_draw_count,(unsigned long)now,(unsigned long)a,(unsigned long)b,(unsigned long)c,
            (unsigned long)d,(unsigned long)e,(unsigned long)f,(unsigned long)g,(unsigned long)h,
            (unsigned long)i,(unsigned long)original_j,(unsigned long)k,
            ny_world[0],ny_world[1],ny_world[2],ny_view_z,ny_clip[3],ny_expected_w,near_z,far_z,
            projection_ok,candidate_ok,raw,candidate,forward,normalized,applied,ny_depth_applied_count,ny_depth_refused_count);
        ny_trace_log(line);
    }
    ((NYDrawFn)(uintptr_t)0x507470u)(a,b,c,d,e,f,g,h,i,j,k);
}
static int ny_trace_install(void (*logger)(const char*),int depth_trial) {
    static const uintptr_t sites[]={0x4e10e9u,0x4e6b83u,0x406404u,0x40f36eu,0x40f1dbu};
    static const BYTE original[5][5]={
        {0xe8,0x52,0x59,0x00,0x00},{0xe8,0xa8,0x26,0xfe,0xff},
        {0xe8,0x77,0x90,0x00,0x00},{0xe8,0xfd,0x80,0x0f,0x00},
        {0xe8,0x20,0x35,0xff,0xff}};
    const uintptr_t hooks[]={(uintptr_t)ny_visibility,(uintptr_t)ny_lookup,(uintptr_t)ny_spark,(uintptr_t)ny_draw,(uintptr_t)ny_project};
    uintptr_t pages[5];DWORD old[5],discard;BYTE patch[5][5],actual[5];
    SYSTEM_INFO si;unsigned i,j,n=0,protected_count=0;int ok=1;
    if(!logger || sizeof(void*)!=4 || (uintptr_t)GetModuleHandleA(NULL)!=0x400000u)return 0;
    GetSystemInfo(&si);
    if(!si.dwPageSize || (si.dwPageSize&(si.dwPageSize-1u)))return 0;
    for(i=0;i<5u;i++) {
        uintptr_t page=sites[i]&~((uintptr_t)si.dwPageSize-1u);
        uint32_t rel=(uint32_t)(hooks[i]-(sites[i]+5u));
        if(sites[i]+4u-page>=si.dwPageSize ||
           !ny_read(sites[i],actual,5u) || memcmp(actual,original[i],5u)) {
            logger("NEWYORK: TRACE REFUSED original CALL signature; renderer unchanged");return 0;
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
        logger("NEWYORK: TRACE REFUSED page protection; renderer unchanged");return 0;
    }
    for(i=0;i<5u;i++)memcpy((void*)sites[i],patch[i],5u);
    for(i=0;i<5u;i++)
        if(memcmp((const void*)sites[i],patch[i],5u) ||
           !FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5u))ok=0;
    if(!ok)for(i=0;i<5u;i++) {
        memcpy((void*)sites[i],original[i],5u);
        FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5u);
    }
    for(i=n;i>0;i--)
        if(!VirtualProtect((void*)pages[i-1u],si.dwPageSize,old[i-1u],&discard))
            logger("NEWYORK: TRACE WARNING code-page protection restoration failed");
    if(!ok){logger("NEWYORK: TRACE REFUSED original calls restored");return 0;}
    ny_depth_trial=!!depth_trial;
    ny_trace_log=logger;
    logger(ny_depth_trial?"NEWYORK: TRACE ARMED opt-in SPARK-DEPTH trial; guarded camera-space depth substitution only":
        "NEWYORK: TRACE ARMED passive native visibility, lookup, spark creation, projection and submission; no renderer modifications");
    return 1;
}
#endif
