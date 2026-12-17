#ifndef SPIDER_WORLD_PERSPECTIVE_DEPTH_H
#define SPIDER_WORLD_PERSPECTIVE_DEPTH_H
/* Shared hardware depth representation. Native linear depth l=(d-n)/(f-n)
 * remains in the queue and is used by the original clipping/sort/fog.
 * D3D's screen-affine interpolation needs z=f*l/(n+(f-n)*l).
 * This is a monotone remap of every native depth, including explicit
 * billboard/decal depth biases; never reconstruct from texture RHW alone. */
#include <math.h>
static inline int SpiderWorldDepth_Project(float linear,float near_z,float far_z,float *out){
    double z,d,p;
    if(!out || !isfinite(linear) || linear<0.0f || linear>1.0f ||
       !isfinite(near_z) || !isfinite(far_z) || near_z<=0.0f || far_z<=near_z)return 0;
    z=linear;
    d=(double)near_z+((double)far_z-near_z)*z;
    p=(double)far_z*z/d;
    if(!isfinite(p) || p<0.0 || p>1.0)return 0;
    *out=(float)p;
    return 1;
}
#endif
