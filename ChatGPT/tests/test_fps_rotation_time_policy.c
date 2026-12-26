#include <assert.h>
#include <stdio.h>
#include "fps_rotation_time_policy.h"

/* Exercise the integer step policy without a game binary. */
static int trajectory(int initial,unsigned k,unsigned elapsed,unsigned ticks){
    FPSRotationTimePolicy p={0};
    int remaining=initial;
    unsigned i;
    for(i=0;i<ticks;i+=elapsed){
        unsigned c=fps_rotation_time_coefficient(&p,remaining,k,elapsed);
        int step=fps_rotation_step(remaining,c);
        if(!step){remaining=0;break;}
        remaining-=step;
    }
    return remaining;
}
int main(void){
    static const unsigned coeffs[]={2,3,5,9,12};
    unsigned i,k,t;
    int sign,e;
    FPSRotationTimePolicy p={0};
    /* Keep the native 20Hz path bit-for-bit unchanged, even for zero steps. */
    for(e=-2048;e<=2048;++e)for(k=1;k<=32;++k){
        assert(fps_rotation_time_coefficient(&p,e,k,3)==k);
        for(t=1;t<=2;++t){
            unsigned c=fps_rotation_time_coefficient(&p,e,k,t);
            assert(c>=1 && c<=k);
            if(fps_rotation_step(e,k))assert(fps_rotation_step(e,c)!=0);
        }
    }
    assert(fps_rotation_time_coefficient(&p,900,5,0)==5);
    assert(fps_rotation_time_coefficient(&p,900,5,4)==5);
    assert(fps_rotation_time_coefficient(&p,900,33,2)==33);
    assert(fps_rotation_time_coefficient(&p,2050,5,2)==5);
    assert(fps_rotation_time_coefficient(&p,10,5,2)==5);
    /* 3 seconds of a 20Hz reference vs. corrected 30Hz. Compare while
     * well away from native endpoint snapping. */
    for(i=0;i<sizeof(coeffs)/sizeof(coeffs[0]);++i)for(sign=-1;sign<=1;sign+=2){
        int a=trajectory(sign*1400,coeffs[i],3,180);
        int b=trajectory(sign*1400,coeffs[i],2,180);
        printf("k=%u direction=%d remaining 20Hz=%d corrected 30Hz=%d\n",coeffs[i],sign,a,b);
        assert(fps_rotation_abs(a-b)<=12);
    }
    /* Variable 1/2/3-tick cadence and cumulative step-error compensation. */
    {
        static const unsigned dt[]={1,3,2,2,1,3};
        int r=1400,a=trajectory(1400,5,3,180);
        p=(FPSRotationTimePolicy){0};
        for(i=0;i<90;++i){
            unsigned c=fps_rotation_time_coefficient(&p,r,5,dt[i%6]);
            r-=fps_rotation_step(r,c);
        }
        assert(fps_rotation_abs(a-r)<=12);
    }
    puts("Rotation time policy: PASS");return 0;
}
