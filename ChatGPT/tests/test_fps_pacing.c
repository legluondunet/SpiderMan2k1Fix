#include <assert.h>
#include <stdio.h>
#include "../../fps_pacing_trace.h"
static unsigned reports;
static int mock_ready=1;
static int limiter_ready(void){return mock_ready;}
static char last[1200],stages[1200];
static void logger(const char *s){if(strncmp(s,"FPS-PACING-WINDOW:",18)==0){++reports;snprintf(last,sizeof(last),"%s",s);}else if(strncmp(s,"FPS-PACING-STAGES:",18)==0){snprintf(stages,sizeof(stages),"%s",s);}}
static void frame(LONG flip,LONGLONG entry,int eligible,int success){
    SpiderPacingFrame f;
    mock_now=entry;f=spider_pacing_begin(flip,eligible);
    mock_now=entry+1000;spider_pacing_mark(&f,&f.wait_in);
    mock_now=entry+9000;spider_pacing_mark(&f,&f.wait_out);
    mock_now=entry+9500;spider_pacing_mark(&f,&f.submit);
    mock_now=entry+10000;spider_pacing_mark(&f,&f.complete);
    mock_now=entry+11000;spider_pacing_finish(&f,eligible,success);
}
int main(void){
    unsigned i;
    spider_pacing_init(0,60,logger);assert(!spider_pacing.enabled && spider_pacing.native_wait_enabled);
    memset(&spider_pacing,0,sizeof(spider_pacing));
    spider_pacing_init(1,30,logger);assert(!spider_pacing.enabled && !spider_pacing.native_wait_enabled);
    spider_pacing_init(1,60,logger);assert(spider_pacing.enabled && spider_pacing.quiet);
    for(i=0;i<121;++i)frame((LONG)i+1,100000+(LONGLONG)i*16667,1,1);
    assert(reports==1 && strstr(last,"intervals=120") && strstr(last,"submit_hist=0,0,120,0,0,0"));
    assert(strstr(last,"submit_fps=59.999") && strstr(last,"blt_ms_avg=0.500"));
    assert(spider_pacing.window.n==0 && spider_pacing.previous.flip==121);
    frame(122,100000+121*16667+34000,1,1);
    assert(spider_pacing.window.n==1 && spider_pacing.window.submit_hist[5]==1 && spider_pacing.window.work_over==1);
    mock_thread=2;frame(123,100000+122*16667+34000,1,1);assert(spider_pacing.previous.flip==122);
    mock_thread=1;frame(124,100000+123*16667+34000,1,1);assert(!spider_pacing.window.n && spider_pacing.previous.flip==124);
    frame(125,100000+124*16667+34000,1,0);assert(!spider_pacing.previous.entry);
    frame(126,100000+125*16667+34000,1,1);frame(127,100000+126*16667+34000,0,1);assert(!spider_pacing.previous.entry);
    assert(spider_pacing_bin(12.49)==0&&spider_pacing_bin(12.5)==1&&spider_pacing_bin(15.5)==2&&spider_pacing_bin(17.8)==3&&spider_pacing_bin(25)==4&&spider_pacing_bin(33)==5);
    assert(!spider_pacing_valid(&(SpiderPacingFrame){.entry=10,.wait_in=9}));
    memset(&spider_pacing,0,sizeof(spider_pacing));mock_mode="full";spider_pacing_init(1,60,logger);assert(spider_pacing.enabled&&!spider_pacing.quiet);
    /* Split a render scope across a Flip; do not charge the time spent
     * inside that Flip to the next between-hooks interval. */
    memset(&spider_pacing,0,sizeof(spider_pacing));mock_mode="1";
    spider_pacing_init(1,60,logger);
    frame(1,100000,1,1);
    mock_now=112000;assert(spider_pacing_span_begin(PACING_LOGIC));
    mock_now=114000;spider_pacing_span_end(PACING_LOGIC,1);
    mock_now=115000;assert(spider_pacing_span_begin(PACING_NATIVE_WAIT));
    mock_now=124000;spider_pacing_span_end(PACING_NATIVE_WAIT,1);
    mock_now=126000;assert(spider_pacing_span_begin(PACING_RENDER_BUILD));
    frame(2,130000,1,1);
    assert(spider_pacing.window.stage_n==1);
    assert(spider_pacing.window.stage_sum[PACING_LOGIC]==2.0);
    assert(spider_pacing.window.stage_sum[PACING_NATIVE_WAIT]==9.0);
    assert(spider_pacing.window.stage_sum[PACING_RENDER_BUILD]==4.0);
    assert(spider_pacing.window.slow_n==1 && spider_pacing.window.slow_with_wait==1);
    mock_now=144000;spider_pacing_span_end(PACING_RENDER_BUILD,1);
    frame(3,146667,1,1);
    assert(spider_pacing.window.stage_n==2);
    assert(spider_pacing.window.stage_sum[PACING_RENDER_BUILD]==7.0);
    assert(spider_pacing.window.stage_overlap==0);
    assert(strstr(stages,"native_wait_hook=0"));
    memset(&spider_pacing,0,sizeof(spider_pacing));mock_trial="0";
    spider_pacing_init(1,60,logger);assert(!spider_pacing.native_wait_enabled);
    spider_pacing.limiter_gameplay_ready=limiter_ready;spider_pacing.native_wait_hook=1;
    frame(1,100000,1,1);
    mock_now=112000;assert(spider_pacing_span_begin(PACING_NATIVE_WAIT));
    assert(!spider_pacing_try_bypass_wait(1,1,1));
    spider_pacing_span_end(PACING_NATIVE_WAIT,1);
    memset(&spider_pacing,0,sizeof(spider_pacing));mock_trial="";
    spider_pacing_init(1,60,logger);assert(spider_pacing.native_wait_enabled);
    spider_pacing.limiter_gameplay_ready=limiter_ready;spider_pacing.native_wait_hook=1;
    assert(!spider_pacing_try_bypass_wait(1,1,1)); /* no previous Flip */
    frame(1,100000,1,1);mock_now=112000;
    assert(spider_pacing_span_begin(PACING_NATIVE_WAIT));
    assert(!spider_pacing_try_bypass_wait(2,1,1));
    assert(!spider_pacing_try_bypass_wait(1,0,1));
    assert(!spider_pacing_try_bypass_wait(1,1,0));
    mock_ready=0;assert(!spider_pacing_try_bypass_wait(1,1,1));mock_ready=1;
    mock_now=400000;assert(!spider_pacing_try_bypass_wait(1,1,1));mock_now=112000;
    spider_pacing.native_wait_hook=0;assert(!spider_pacing_try_bypass_wait(1,1,1));spider_pacing.native_wait_hook=1;
    spider_pacing.limiter_gameplay_ready=NULL;assert(!spider_pacing_try_bypass_wait(1,1,1));spider_pacing.limiter_gameplay_ready=limiter_ready;
    assert(!spider_pacing.native_wait_bypassed);
    assert(spider_pacing_try_bypass_wait(1,1,1));
    assert(spider_pacing.native_wait_bypassed==1);
    spider_pacing_span_end(PACING_NATIVE_WAIT,1);
    frame(2,116667,1,1);
    assert(spider_pacing.window.native_wait_bypassed==1 && !spider_pacing.native_wait_bypassed);
    /* No trace, no INI diagnostic: the same runtime guard still applies,
     * but no buckets, intermediate marks or native-wait stats are collected. */
    memset(&spider_pacing,0,sizeof(spider_pacing));mock_trial="0";mock_mode="";
    spider_pacing_init(0,60,logger);
    assert(spider_pacing.native_wait_enabled && !spider_pacing.enabled);
    spider_pacing.limiter_gameplay_ready=limiter_ready;spider_pacing.native_wait_hook=1;
    frame(1,100000,1,1);
    assert(spider_pacing.previous.flip==1 && spider_pacing.previous.end==111000);
    assert(!spider_pacing.previous.submit && !spider_pacing.window.n);
    mock_now=112000;assert(!spider_pacing_span_begin(PACING_NATIVE_WAIT));
    assert(spider_pacing_try_bypass_wait(1,0,1));
    assert(!spider_pacing.native_wait_bypassed);
    mock_thread=2;assert(!spider_pacing_try_bypass_wait(1,0,1));mock_thread=1;
    assert(!spider_pacing_try_bypass_wait(2,0,1));
    assert(!spider_pacing_try_bypass_wait(1,0,0));
    mock_now=400000;assert(!spider_pacing_try_bypass_wait(1,0,1));
    frame(2,116667,1,0);assert(!spider_pacing.previous.end);
    frame(3,133334,1,1);frame(4,150001,0,1);assert(!spider_pacing.previous.end);
    memset(&spider_pacing,0,sizeof(spider_pacing));mock_trial="";mock_mode="";
    spider_pacing_init(1,60,logger);
    assert(!spider_pacing.enabled && spider_pacing.native_wait_enabled);
    puts("PASS guarded native wait, default-on without telemetry");
    puts("PASS pacing trace: 120 good intervals, stall, gap, failed presentation, pause, foreign thread, mode gates");return 0;
}
