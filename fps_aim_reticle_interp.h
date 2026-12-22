#ifndef SPIDER_FPS_AIM_RETICLE_INTERP_H
#define SPIDER_FPS_AIM_RETICLE_INTERP_H
#include <stdint.h>
#include <string.h>
/* Native aim world point is 20.12 fixed point; projection first SARs by 12.
 * Retain only visual snapshots, indexed by native simulation frame. */
typedef struct FPSAimHistory {
    uint32_t owner,frame;
    unsigned valid,adjacent;
    int32_t previous[3],current[3];
} FPSAimHistory;
static int32_t fps_aim_whole(int32_t v){return v/4096-(v<0 && v%4096!=0);}
static void fps_aim_sample(FPSAimHistory *h,uint32_t owner,uint32_t frame,const int32_t point[3]){
    int32_t p[3];unsigned i;
    if(!owner || !point){h->valid=h->adjacent=0;return;}
    for(i=0;i<3u;++i)p[i]=fps_aim_whole(point[i]);
    if(h->valid && h->owner==owner){
        uint32_t delta=frame-h->frame;
        if(!delta && !memcmp(h->current,p,sizeof(p)))return;
        if(delta==1u){memcpy(h->previous,h->current,sizeof(p));h->adjacent=1;}
        else h->adjacent=0;
    }else h->adjacent=0;
    h->owner=owner;h->frame=frame;h->valid=1;memcpy(h->current,p,sizeof(p));
}
/* The two native camera-space points must be evaluated against their own
 * cameras. Interpolate projected directions and depth separately: a ray
 * crossing a near/far surface must not weight the farther point more heavily.
 * The result is a temporary world point for the original projection only. */
static int fps_aim_render_point(const FPSAimHistory *h,unsigned phase,
    const int32_t p0[3],const int16_t b0[9],const int32_t p1[3],const int16_t b1[9],
    const int32_t pd[3],const double inv[9],int32_t out[3]){
    double a[3]={0},b[3]={0},r[3];int32_t tmp[3];unsigned i,k;
    if(!h->valid || !h->adjacent || phase>1u)return 0;
    if(!phase || !memcmp(h->previous,h->current,sizeof(h->current))){
        memcpy(out,h->previous,sizeof(h->previous));return 1;
    }
    for(i=0;i<3u;++i)for(k=0;k<3u;++k){
        a[i]+=(double)b0[k*3u+i]*((double)h->previous[k]-p0[k])/4096.0;
        b[i]+=(double)b1[k*3u+i]*((double)h->current[k]-p1[k])/4096.0;
    }
    if(a[2]>1.0 && b[2]>1.0){
        r[2]=(a[2]+b[2])*0.5;
        r[0]=(a[0]/a[2]+b[0]/b[2])*0.5*r[2];
        r[1]=(a[1]/a[2]+b[1]/b[2])*0.5*r[2];
        for(i=0;i<3u;++i){
            double v=pd[i];for(k=0;k<3u;++k)v+=inv[i*3u+k]*r[k];
            /* Original signed 20.12 range. Never feed an invalid point
             * into the native GTE projection on a discontinuity. */
            if(!(v>=-524288.0 && v<=524287.0))break;
            tmp[i]=(int32_t)(v+(v<0?-0.5:0.5));
        }
        if(i==3u){memcpy(out,tmp,sizeof(tmp));return 1;}
    }
    /* Near-plane or singular perspective: interpolate in world space. */
    for(i=0;i<3u;++i)out[i]=(int32_t)(((int64_t)h->previous[i]+h->current[i])/2);
    return 1;
}
#endif
