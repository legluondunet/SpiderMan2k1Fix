#include <assert.h>
#include <stdio.h>
#include "fps_mysterio_runtime_policy.h"
int main(void){
    unsigned cap,log,trace,disabled,mode;
    for(cap=0;cap<=240;++cap)
        for(log=0;log<=1;++log)
            for(trace=0;trace<=1;++trace)
                for(disabled=0;disabled<=1;++disabled){
                    unsigned expected=0,mask=0;
                    if(log && trace){expected|=FPS_MYST_TRACE;mask|=7u;}
                    if(cap==60u && !disabled){expected|=FPS_MYST_ROTATION;mask|=25u;}
                    mode=fps_myst_select_mode(log,trace,cap,disabled);
                    assert(mode==expected && fps_myst_hook_mask(mode)==mask);
                    assert(fps_myst_trace_live(mode,0)==!!(expected&FPS_MYST_TRACE));
                    assert(fps_myst_track_live(mode,599)==!!expected);
                    assert(!fps_myst_trace_live(mode,600));
                    assert(fps_myst_track_live(mode,600)==!!(expected&FPS_MYST_ROTATION));
                    assert(fps_myst_track_live(mode,10000)==!!(expected&FPS_MYST_ROTATION));
                }
    puts("Mysterio independent runtime policy: PASS");return 0;
}
