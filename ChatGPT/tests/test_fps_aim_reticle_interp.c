#include <assert.h>
#include <stdio.h>
#include "fps_aim_reticle_interp.h"
int main(void){
    FPSAimHistory h={0};
    int32_t z[3]={0},p0[3]={0,0,0},p1[3]={20,0,0},pd[3]={10,0,0},out[3];
    int16_t m[9]={4096,0,0,0,4096,0,0,0,4096};
    double inv[9]={1,0,0,0,1,0,0,0,1};
    int32_t a[3]={0,0,100*4096}, b[3]={120*4096,0,200*4096};
    assert(fps_aim_whole(-1)==-1 && fps_aim_whole(-4096)==-1 && fps_aim_whole(-4097)==-2);
    fps_aim_sample(&h,1,10,a);assert(!h.adjacent);
    fps_aim_sample(&h,1,11,b);assert(h.adjacent);
    fps_aim_sample(&h,1,11,b);assert(h.adjacent);
    assert(fps_aim_render_point(&h,0,p0,m,p1,m,pd,inv,out)&&out[0]==0&&out[2]==100);
    assert(fps_aim_render_point(&h,1,p0,m,p1,m,pd,inv,out)&&out[0]==48&&out[2]==150);
    /* Gap and same-tick inconsistency invalidate history. */
    fps_aim_sample(&h,1,13,b);assert(!h.adjacent);
    fps_aim_sample(&h,1,14,a);assert(h.adjacent);
    fps_aim_sample(&h,1,14,b);assert(!h.adjacent);
    fps_aim_sample(&h,2,15,a);assert(!h.adjacent);
    fps_aim_sample(&h,2,16,a);assert(h.adjacent);
    assert(fps_aim_render_point(&h,1,p0,m,p1,m,pd,inv,out)&&out[0]==0&&out[2]==100);
    fps_aim_sample(&h,0,17,NULL);assert(!h.valid && !h.adjacent);
    fps_aim_sample(&h,1,18,z);fps_aim_sample(&h,1,19,b);
    assert(fps_aim_render_point(&h,1,p0,m,p1,m,pd,inv,out)&&out[0]==60&&out[2]==100);
    puts("aim reticle interpolation: PASS");return 0;
}
