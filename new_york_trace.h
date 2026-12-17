#ifndef SPIDER_NEW_YORK_TRACE_H
#define SPIDER_NEW_YORK_TRACE_H
/* Optional sign-specific observations; independent of the built-in CSpark fix. */
#include "spark_depth_fix.h"
static void (*ny_trace_log)(const char *);
static unsigned ny_visibility_count,ny_creation_count;
typedef void (__cdecl *NYVisibilityFn)(const char*,int,int,int);
typedef void* (__cdecl *NYLookupFn)(uint32_t);
typedef void* (__thiscall *NYSparkFn)(void*,const int32_t*,int,int,int);
typedef struct {
    void *ptr;
    uint32_t checksum;
    uint16_t flags_before;
    int before_ok;
} NYModelObservation;
static NYModelObservation ny_observed[3];
static unsigned ny_observed_count;
static DWORD ny_visibility_thread;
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
        o->before_ok=result && spark_depth_read((uintptr_t)result+4u,&o->flags_before,2u);
    }
    return result;
}
static void __cdecl ny_visibility(const char *prefix,int first,int last,int visible) {
    char name[8]={0},line[320];
    unsigned i;
    int watch=ny_trace_log && ny_visibility_count<128u && !ny_visibility_thread &&
        ((spark_depth_read((uintptr_t)prefix,name,7u) && memcmp(name,"NYSign",7u)==0) ||
         (spark_depth_read((uintptr_t)prefix,name,6u) && memcmp(name,"Sign_",6u)==0));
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
            int ok=o->ptr && spark_depth_read((uintptr_t)o->ptr+4u,&after,2u);
            int meta=o->ptr && spark_depth_read((uintptr_t)o->ptr+0x1au,&model,2u) &&
                spark_depth_read((uintptr_t)o->ptr+0x1fu,&region,1u);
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
       spark_depth_read((uintptr_t)result,data,sizeof(data))) {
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

static int ny_trace_install(void (*logger)(const char*)) {
    static const uintptr_t sites[]={0x4e10e9u,0x4e6b83u,0x406404u};
    static const BYTE original[3][5]={
        {0xe8,0x52,0x59,0x00,0x00},{0xe8,0xa8,0x26,0xfe,0xff},
        {0xe8,0x77,0x90,0x00,0x00}};
    const uintptr_t hooks[]={(uintptr_t)ny_visibility,(uintptr_t)ny_lookup,(uintptr_t)ny_spark};
    if(!spark_install_calls(logger,sites,original,hooks,3u))return 0;
    ny_trace_log=logger;
    logger("NEWYORK: TRACE ARMED passive native visibility, lookup and spark creation");
    return 1;
}
#endif
