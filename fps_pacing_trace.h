#ifndef SPIDER_FPS_PACING_TRACE_H
#define SPIDER_FPS_PACING_TRACE_H
/* Guarded 60 FPS native gameplay wait replacement; independent of logging.
 * Optional presentation profile measures QPC CPU/API boundaries only;
 * neither a successful primary Blt nor its return proves physical scanout. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define PACING_WINDOW 120u
#define PACING_BINS 6u
/* Spans are measured between Flip return and next Flip entry. If a span
 * straddles the Flip hook, only its intersection with that interval counts. */
enum SpiderPacingStage { PACING_LOGIC, PACING_RENDER_BUILD, PACING_NATIVE_WAIT, PACING_STAGES };
typedef struct SpiderPacingSpan { LONGLONG start,ticks; unsigned calls; } SpiderPacingSpan;

typedef struct SpiderPacingFrame {
    LONG flip;
    LONGLONG entry,wait_in,wait_out,submit,complete,end;
    LONGLONG stage[PACING_STAGES];
    unsigned native_wait_calls,native_wait_bypassed;
} SpiderPacingFrame;
enum SpiderPacingPhase {
    PACING_ENTRY, PACING_SUBMIT, PACING_COMPLETE, PACING_BETWEEN,
    PACING_HOOK, PACING_WAIT, PACING_PRE_BLIT, PACING_BLIT, PACING_POST, PACING_PHASES
};
typedef struct SpiderPacingWindow {
    double sum[PACING_PHASES],max[PACING_PHASES],worst[PACING_PHASES];
    unsigned submit_hist[PACING_BINS],complete_hist[PACING_BINS];
    unsigned n,no_wait,work_over;
    LONG first_flip,worst_flip;
    double stage_sum[PACING_STAGES],stage_max[PACING_STAGES],stage_worst[PACING_STAGES];
    double other_sum,other_max,other_worst;
    double slow_stage_sum[PACING_STAGES],slow_other_sum;
    unsigned stage_n,slow_n,stage_overlap,native_wait_calls,native_wait_bypassed,slow_with_wait;
    int worst_stage_valid;
} SpiderPacingWindow;
static struct {
    LONGLONG frequency;
    volatile LONG thread;
    int enabled,quiet;
    SpiderPacingFrame previous;
    SpiderPacingWindow window;
    SpiderPacingSpan spans[PACING_STAGES];
    int native_wait_hook,native_wait_enabled;
    unsigned native_wait_bypassed;
    int (*limiter_gameplay_ready)(void);
    void (*logger)(const char *);
} spider_pacing;

static void spider_pacing_init(int logging,unsigned cap,void (*logger)(const char *)) {
    char mode[8]; DWORD len; LARGE_INTEGER f;
    if(cap!=60u || !logger)return;
    if(!QueryPerformanceFrequency(&f) || f.QuadPart<=0){logger("FPS-PACING: QPC unavailable; original native wait retained");return;}
    spider_pacing.frequency=f.QuadPart;spider_pacing.logger=logger;
    /* The validated policy is default-on at 60 FPS. Keep the previously
     * used variable as a diagnostic-only A/B opt-out (0), not a runtime
     * dependency. No trace/INI setting is needed for normal play. */
    spider_pacing.native_wait_enabled=1;
    if(logging){
        len=GetEnvironmentVariableA("SPIDERMAN2K1FIX_NATIVE_WAIT_TRIAL",mode,sizeof(mode));
        if(len==1u && mode[0]=='0')spider_pacing.native_wait_enabled=0;
        len=GetEnvironmentVariableA("SPIDERMAN2K1FIX_PACING_TRACE",mode,sizeof(mode));
        if((len==1u && mode[0]=='1') || (len==4u && !strcmp(mode,"full"))){
            spider_pacing.quiet=len==1u;spider_pacing.enabled=1;
            logger(spider_pacing.quiet?
                "FPS-PACING: ARMED quiet; suppress only per-draw WORLD-DEPTH: DRAW and FPS-WORLD-POSE log writes; CPU/API timestamps, not scanout":
                "FPS-PACING: ARMED full; existing log writes unchanged; CPU/API timestamps, not scanout");
        }
    }
    logger(spider_pacing.native_wait_enabled?
        "FPS-PACING: built-in 60 FPS native gameplay wait replacement; guarded by active limiter and fixed logic":
        "FPS-PACING: diagnostic opt-out; original native wait retained");
}
static LONGLONG spider_pacing_clock(void) {
    LARGE_INTEGER t;
    return QueryPerformanceCounter(&t) && t.QuadPart>0?t.QuadPart:0;
}
/* A span may be active when the native renderer itself presents. Keep
 * that scope active but restart accumulation at the end of the Flip. */
static void spider_pacing_span_reset(LONGLONG end) {
    unsigned i;
    spider_pacing.native_wait_bypassed=0;
    for(i=0;i<PACING_STAGES;++i){
        SpiderPacingSpan *p=&spider_pacing.spans[i];
        p->ticks=0;p->calls=0;
        if(p->start)p->start=end;
    }
}
static int spider_pacing_span_begin(unsigned stage) {
    SpiderPacingSpan *p;
    if(!spider_pacing.enabled || stage>=PACING_STAGES ||
       spider_pacing.thread!=(LONG)GetCurrentThreadId())return 0;
    p=&spider_pacing.spans[stage];
    if(p->start)return 0; /* nested reentry remains attributed to the outer scope */
    p->start=spider_pacing_clock();
    if(!p->start)return 0;
    ++p->calls;return 1;
}
static void spider_pacing_span_end(unsigned stage,int armed) {
    SpiderPacingSpan *p;LONGLONG end;
    if(!armed || stage>=PACING_STAGES)return;
    p=&spider_pacing.spans[stage];end=spider_pacing_clock();
    if(p->start && end>=p->start)p->ticks+=end-p->start;
    p->start=0;
}
static void spider_pacing_span_snapshot(SpiderPacingFrame *f) {
    unsigned i;
    for(i=0;i<PACING_STAGES;++i){
        SpiderPacingSpan *p=&spider_pacing.spans[i];
        f->stage[i]=p->ticks;
        if(p->start && f->entry>=p->start)f->stage[i]+=f->entry-p->start;
    }
    f->native_wait_calls=spider_pacing.spans[PACING_NATIVE_WAIT].calls;
    f->native_wait_bypassed=spider_pacing.native_wait_bypassed;
}
/* Never replace a native wait without a recent successful foreground
 * presentation, a functioning 60 FPS limiter, one-tick argument and an
 * authenticated stable simulation context supplied by the callsite. */
static int spider_pacing_try_bypass_wait(unsigned ticks,int profile,int stable) {
    LONGLONG now;
    if(!spider_pacing.native_wait_enabled || !spider_pacing.native_wait_hook ||
       (spider_pacing.enabled && !profile) || !stable || ticks!=1u ||
       spider_pacing.thread!=(LONG)GetCurrentThreadId() || !spider_pacing.previous.end ||
       !spider_pacing.limiter_gameplay_ready || !spider_pacing.limiter_gameplay_ready())return 0;
    now=spider_pacing_clock();
    if(now<spider_pacing.previous.end || now-spider_pacing.previous.end>spider_pacing.frequency/4)return 0;
    if(spider_pacing.enabled)++spider_pacing.native_wait_bypassed;
    return 1;
}
static void spider_pacing_reset(void) {
    memset(&spider_pacing.previous,0,sizeof(spider_pacing.previous));
    memset(&spider_pacing.window,0,sizeof(spider_pacing.window));
    spider_pacing_span_reset(spider_pacing_clock());
}
static SpiderPacingFrame spider_pacing_begin(LONG flip,int eligible) {
    SpiderPacingFrame f={0}; LONG tid,owner;
    if(!spider_pacing.enabled && !spider_pacing.native_wait_enabled)return f;
    tid=(LONG)GetCurrentThreadId();
    owner=InterlockedCompareExchange(&spider_pacing.thread,0,0);
    if(!owner && eligible)owner=InterlockedCompareExchange(&spider_pacing.thread,tid,0);
    if(owner && owner!=tid)return f;
    if(!eligible){if(owner==tid)spider_pacing_reset();return f;}
    f.flip=flip;f.entry=spider_pacing_clock();
    if(f.entry && spider_pacing.enabled)spider_pacing_span_snapshot(&f);
    return f;
}
static void spider_pacing_mark(const SpiderPacingFrame *f,LONGLONG *mark) {
    if(f->entry && spider_pacing.enabled)*mark=spider_pacing_clock();
}
static unsigned spider_pacing_bin(double ms) {
    return ms<12.5?0u:ms<15.5?1u:ms<17.8?2u:ms<25.0?3u:ms<33.0?4u:5u;
}
static int spider_pacing_valid(const SpiderPacingFrame *f) {
    return f->entry>0 && f->wait_in>=f->entry && f->wait_out>=f->wait_in &&
        f->submit>=f->wait_out && f->complete>=f->submit && f->end>=f->complete;
}
static void spider_pacing_report(LONG flip) {
    const SpiderPacingWindow *w=&spider_pacing.window; char line[1152];
    snprintf(line,sizeof(line),"FPS-PACING-WINDOW: mode=%s flip=%ld..%ld intervals=%u "
        "submit_fps=%.3f entry_ms_avg=%.3f submit_ms_avg=%.3f complete_ms_avg=%.3f "
        "entry_ms_max=%.3f submit_ms_max=%.3f complete_ms_max=%.3f "
        "submit_hist=%u,%u,%u,%u,%u,%u complete_hist=%u,%u,%u,%u,%u,%u "
        "between_ms_avg=%.3f hook_ms_avg=%.3f wait_ms_avg=%.3f pre_blt_ms_avg=%.3f blt_ms_avg=%.3f post_ms_avg=%.3f "
        "between_ms_max=%.3f hook_ms_max=%.3f wait_ms_max=%.3f pre_blt_ms_max=%.3f blt_ms_max=%.3f post_ms_max=%.3f "
        "no_wait=%u work_over=%u worst_flip=%ld worst_submit_ms=%.3f worst_between_ms=%.3f worst_hook_ms=%.3f worst_wait_ms=%.3f worst_pre_blt_ms=%.3f worst_blt_ms=%.3f worst_post_ms=%.3f",
        spider_pacing.quiet?"quiet":"full",(long)w->first_flip,(long)flip,w->n,
        w->sum[PACING_SUBMIT]>0?1000.0*w->n/w->sum[PACING_SUBMIT]:0.,
        w->sum[PACING_ENTRY]/w->n,w->sum[PACING_SUBMIT]/w->n,w->sum[PACING_COMPLETE]/w->n,
        w->max[PACING_ENTRY],w->max[PACING_SUBMIT],w->max[PACING_COMPLETE],
        w->submit_hist[0],w->submit_hist[1],w->submit_hist[2],w->submit_hist[3],w->submit_hist[4],w->submit_hist[5],
        w->complete_hist[0],w->complete_hist[1],w->complete_hist[2],w->complete_hist[3],w->complete_hist[4],w->complete_hist[5],
        w->sum[PACING_BETWEEN]/w->n,w->sum[PACING_HOOK]/w->n,w->sum[PACING_WAIT]/w->n,w->sum[PACING_PRE_BLIT]/w->n,w->sum[PACING_BLIT]/w->n,w->sum[PACING_POST]/w->n,
        w->max[PACING_BETWEEN],w->max[PACING_HOOK],w->max[PACING_WAIT],w->max[PACING_PRE_BLIT],w->max[PACING_BLIT],w->max[PACING_POST],
        w->no_wait,w->work_over,(long)w->worst_flip,w->worst[PACING_SUBMIT],w->worst[PACING_BETWEEN],w->worst[PACING_HOOK],w->worst[PACING_WAIT],w->worst[PACING_PRE_BLIT],w->worst[PACING_BLIT],w->worst[PACING_POST]);
    spider_pacing.logger(line);
    if(w->stage_n){
        snprintf(line,sizeof(line),"FPS-PACING-STAGES: flip=%ld..%ld intervals=%u valid=%u overlap=%u native_wait_hook=%d native_wait_calls=%u native_wait_enabled=%d native_wait_bypassed=%u slow_intervals=%u slow_with_wait=%u "
            "logic_avg_ms=%.3f render_build_avg_ms=%.3f native_wait_avg_ms=%.3f other_avg_ms=%.3f "
            "logic_max_ms=%.3f render_build_max_ms=%.3f native_wait_max_ms=%.3f other_max_ms=%.3f "
            "slow_logic_avg_ms=%.3f slow_render_build_avg_ms=%.3f slow_native_wait_avg_ms=%.3f slow_other_avg_ms=%.3f "
            "worst_flip=%ld worst_stage_valid=%d worst_logic_ms=%.3f worst_render_build_ms=%.3f worst_native_wait_ms=%.3f worst_other_ms=%.3f",
            (long)w->first_flip,(long)flip,w->n,w->stage_n,w->stage_overlap,spider_pacing.native_wait_hook,w->native_wait_calls,spider_pacing.native_wait_enabled,w->native_wait_bypassed,w->slow_n,w->slow_with_wait,
            w->stage_sum[0]/w->stage_n,w->stage_sum[1]/w->stage_n,w->stage_sum[2]/w->stage_n,w->other_sum/w->stage_n,
            w->stage_max[0],w->stage_max[1],w->stage_max[2],w->other_max,
            w->slow_n?w->slow_stage_sum[0]/w->slow_n:0.,w->slow_n?w->slow_stage_sum[1]/w->slow_n:0.,w->slow_n?w->slow_stage_sum[2]/w->slow_n:0.,w->slow_n?w->slow_other_sum/w->slow_n:0.,
            (long)w->worst_flip,w->worst_stage_valid,w->stage_worst[0],w->stage_worst[1],w->stage_worst[2],w->other_worst);
        spider_pacing.logger(line);
    }
}
/* Collect only consecutive, foreground, successful primary presentations.
 * Drop partial windows on a context change, missing sample or clock failure.
 * A long frame in a valid sequence is retained (including >33 ms stalls).
 * "between" is wall time between Flip hooks: native update/render plus
 * other work, not GPU render time. Blt includes any fallback retry. */
static void spider_pacing_collect(const SpiderPacingFrame *f,int valid) {
    SpiderPacingFrame *p=&spider_pacing.previous;
    SpiderPacingWindow *w=&spider_pacing.window;
    double d[PACING_PHASES],stage[PACING_STAGES],other,scale=1000.0/(double)spider_pacing.frequency;
    unsigned i;int worst,stage_valid;
    if(!valid || !spider_pacing_valid(f)){spider_pacing_reset();return;}
    if(!p->entry || f->flip<=p->flip || f->flip-p->flip!=1 || f->entry<p->end){
        spider_pacing_reset();*p=*f;return;
    }
    d[PACING_ENTRY]=(f->entry-p->entry)*scale;
    d[PACING_SUBMIT]=(f->submit-p->submit)*scale;
    d[PACING_COMPLETE]=(f->complete-p->complete)*scale;
    d[PACING_BETWEEN]=(f->entry-p->end)*scale;
    d[PACING_HOOK]=(f->wait_in-f->entry)*scale;
    d[PACING_WAIT]=(f->wait_out-f->wait_in)*scale;
    d[PACING_PRE_BLIT]=(f->submit-f->wait_out)*scale;
    d[PACING_BLIT]=(f->complete-f->submit)*scale;
    d[PACING_POST]=(f->end-f->complete)*scale;
    if(!w->n)w->first_flip=p->flip;
    worst=!w->n || d[PACING_SUBMIT]>w->worst[PACING_SUBMIT];
    if(worst){w->worst_flip=f->flip;memcpy(w->worst,d,sizeof(d));}
    other=d[PACING_BETWEEN];
    for(i=0;i<PACING_STAGES;++i){stage[i]=f->stage[i]*scale;other-=stage[i];}
    /* Disjoint native call scopes are expected. Negative residual means
     * overlap or an incomplete boundary; never attribute that sample. */
    stage_valid=other>=-0.01;
    if(other<0.0)other=0.0;
    if(worst){
        w->worst_stage_valid=stage_valid;
        memcpy(w->stage_worst,stage,sizeof(stage));w->other_worst=other;
    }
    if(stage_valid){
        ++w->stage_n;w->native_wait_calls+=f->native_wait_calls;
        w->native_wait_bypassed+=f->native_wait_bypassed;
        w->other_sum+=other;if(other>w->other_max)w->other_max=other;
        for(i=0;i<PACING_STAGES;++i){w->stage_sum[i]+=stage[i];if(stage[i]>w->stage_max[i])w->stage_max[i]=stage[i];}
        if(d[PACING_SUBMIT]>=25.0){
            ++w->slow_n;w->slow_with_wait+=stage[PACING_NATIVE_WAIT]>0.05;
            w->slow_other_sum+=other;
            for(i=0;i<PACING_STAGES;++i)w->slow_stage_sum[i]+=stage[i];
        }
    }else ++w->stage_overlap;
    for(i=0;i<PACING_PHASES;++i){w->sum[i]+=d[i];if(d[i]>w->max[i])w->max[i]=d[i];}
    ++w->submit_hist[spider_pacing_bin(d[PACING_SUBMIT])];
    ++w->complete_hist[spider_pacing_bin(d[PACING_COMPLETE])];
    w->no_wait+=d[PACING_WAIT]<0.1;
    w->work_over+=(f->wait_in-p->wait_out)*scale>=1000.0/60.0;
    *p=*f;
    if(++w->n==PACING_WINDOW){spider_pacing_report(f->flip);memset(w,0,sizeof(*w));}
}
static void spider_pacing_finish(SpiderPacingFrame *f,int eligible,int success) {
    if(spider_pacing.thread!=(LONG)GetCurrentThreadId())return;
    if(!f->entry){spider_pacing_reset();return;}
    f->end=spider_pacing_clock();
    if(!spider_pacing.enabled){
        /* Only the last successful Flip is needed in normal play; do not
         * collect histograms, stages or intermediate timestamps. */
        if(eligible && success && f->end>=f->entry)spider_pacing.previous=*f;
        else memset(&spider_pacing.previous,0,sizeof(spider_pacing.previous));
        return;
    }
    spider_pacing_collect(f,eligible && success);
    spider_pacing_span_reset(f->end);
}
#endif
