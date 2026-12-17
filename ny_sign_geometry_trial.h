#ifndef SPIDER_NY_SIGN_GEOMETRY_TRIAL_H
#define SPIDER_NY_SIGN_GEOMETRY_TRIAL_H
/* Diagnostic only: separate the original decal from its nearly coplanar
 * facade. L1A1_G model 51, verified raw PSX before native preprocessing.
 * No global depth state, disk asset, letter, spark, or collision changes. */
#include "spark_depth_fix.h"

static void (*ny_lift_log)(const char *);
static uint32_t ny_lift_hash(const unsigned char *data,unsigned length){
    uint32_t h=2166136261u;
    unsigned i;
    for(i=0;i<length;i++)h=(h^data[i])*16777619u;
    return h;
}
static int ny_lift_writable(uintptr_t start,SIZE_T length){
    MEMORY_BASIC_INFORMATION m;
    DWORD p;
    if(VirtualQuery((const void*)start,&m,sizeof(m))!=sizeof(m) ||
       m.State!=MEM_COMMIT || (m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return 0;
    p=m.Protect&0xffu;
    if(p!=PAGE_READWRITE && p!=PAGE_WRITECOPY &&
       p!=PAGE_EXECUTE_READWRITE && p!=PAGE_EXECUTE_WRITECOPY)return 0;
    return start>=(uintptr_t)m.BaseAddress &&
        start-(uintptr_t)m.BaseAddress<=m.RegionSize &&
        length<=m.RegionSize-(start-(uintptr_t)m.BaseAddress);
}
static void ny_lift_before_process(int region){
    static const BYTE header[12]={0x06,0x00,0x02,0x00,0x50,0xa8,0x02,0x00,0x89,0x00,0x00,0x00};
    static const BYTE object51[36]={0x00,0x00,0x00,0x00,0x00,0xa0,0x1d,0xfb,0x00,0x30,0x18,0x01,0x00,0xc0,0xba,0xf7,0x00,0x00,0x00,0x00,0x00,0x00,0x33,0x00,0x00,0x00,0xf1,0x00,0x00,0x00,0x00,0x00,0x58,0xa8,0x02,0x00};
    static const unsigned shadow_vertices[]={4,5,6,7,12,13,14,15,20,21,22,23,28,29,30,31,32,33,34,35,40,41,42,43,48,49,50,51};
    char name[9]={0},msg[160];
    uintptr_t slot,model;
    uint32_t raw=0,offsets[2]={0};
    BYTE h[12],o[36],block[1016],vertices[416];
    unsigned i;
    int16_t z;
    if(!ny_lift_log || region<0 || region>=40)return;
    slot=0x6b2440u+(uintptr_t)region*0x44u;
    if(!spark_depth_read(slot,name,sizeof(name)) ||
       name[6]!=0 || _strnicmp(name,"L1A1_G",6)!=0)return;
    /* Original region pPSX at +0x18 populated and synchronized just before
     * the authenticated 0x4caddd ProcessNewPSX call. */
    if(!spark_depth_read(slot+0x18u,&raw,4u) || !raw ||
       raw>0xffffffffu-0xd9d4u ||
       !spark_depth_read(raw,h,sizeof(h)) || memcmp(h,header,sizeof(h)) ||
       !spark_depth_read(raw+12u+51u*36u,o,sizeof(o)) || memcmp(o,object51,sizeof(o)) ||
       !spark_depth_read(raw+0x1354u+51u*4u,offsets,sizeof(offsets)) ||
       offsets[0]!=0xd5dcu || offsets[1]!=0xd9d4u){
        ny_lift_log("NY-SIGN-LIFT: REFUSED raw PSX layout mismatch");return;
    }
    model=(uintptr_t)raw+offsets[0];
    if(!spark_depth_read(model,block,sizeof(block)) ||
       ny_lift_hash(block,sizeof(block))!=0x42221fe9u ||
       !ny_lift_writable(model+28u,sizeof(vertices))){
        ny_lift_log("NY-SIGN-LIFT: REFUSED model signature or memory protection");return;
    }
    memcpy(vertices,block+28u,sizeof(vertices));
    for(i=0;i<sizeof(shadow_vertices)/sizeof(shadow_vertices[0]);i++){
        unsigned off=shadow_vertices[i]*8u+4u;
        memcpy(&z,vertices+off,2u);
        if(z!=-88){ny_lift_log("NY-SIGN-LIFT: REFUSED unexpected shadow vertex");return;}
        z=-96; /* 8 units outward: 9 from wall, 31 behind the letters. */
        memcpy(vertices+off,&z,2u);
    }
    /* Full vertex array prevalidated; unchanged coordinates copied verbatim.
     * Raw load buffer is game-owned and writable before preprocessing. */
    memcpy((void*)(model+28u),vertices,sizeof(vertices));
    snprintf(msg,sizeof(msg),"NY-SIGN-LIFT: APPLIED region=%d model=51 vertices=28 localZ=-88->-96 wall-gap=1->9 letter-gap=39->31",region);
    ny_lift_log(msg);
}
typedef void (__cdecl *NYProcessPSXFn)(int);
static void __cdecl ny_lift_process(int region){
    ny_lift_before_process(region);
    ((NYProcessPSXFn)(uintptr_t)0x4c9a60u)(region);
}
static int ny_lift_install(void (*logger)(const char*)){
    const uintptr_t sites[]={0x4cadddu};
    const BYTE original[1][5]={{0xe8,0x7e,0xec,0xff,0xff}};
    const uintptr_t hooks[]={(uintptr_t)ny_lift_process};
    if(!spark_install_calls(logger,sites,original,hooks,1u)){
        if(logger)logger("NY-SIGN-LIFT: REFUSED native loader call");
        return 0;
    }
    ny_lift_log=logger;
    logger("NY-SIGN-LIFT: ARMED opt-in raw model51 shadow separation trial");
    return 1;
}
#endif
