#include <assert.h>
#include <stdio.h>
#include "fps_mysterio_metrics.h"
int main(void){
    FPSMystBeamMetrics m={0};
    assert(fps_myst_angle_step(5,4090)==11);
    assert(fps_myst_angle_step(4090,5)==11);
    assert(fps_myst_angle_step(0,2048)==2048);
    fps_myst_measure(&m,100,10,1,4090,0);
    fps_myst_measure(&m,150,13,1,5,1);
    fps_myst_measure(&m,183,15,1,15,0);
    assert(m.samples==3&&m.contacts==1&&m.intervals==2&&m.yaw_travel==21);
    assert(m.active_ms==83&&m.active_ticks==5&&m.min_ticks==2&&m.max_ticks==3);
    assert(m.max_yaw_step==11&&m.min_ms==33&&m.max_ms==50);
    fps_myst_measure(&m,2000,110,1,3000,0);
    assert(m.gaps==1&&m.yaw_travel==21&&m.active_ms==83);
    fps_myst_measure(&m,2033,112,0,10,0);
    fps_myst_measure(&m,2066,114,1,20,0);
    assert(m.angle_samples==5&&m.yaw_travel==21);
    FPSMystBeamMetrics w={0};
    fps_myst_measure(&w,UINT32_MAX-5,UINT32_MAX-1,1,10,0);
    fps_myst_measure(&w,5,0,1,20,0);
    assert(w.active_ms==11&&w.active_ticks==2&&w.yaw_travel==10);
    puts("Mysterio beam measurements: PASS");return 0;
}
