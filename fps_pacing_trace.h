#ifndef SPIDER_FPS_PACING_TRACE_H
#define SPIDER_FPS_PACING_TRACE_H
/* Passive, opt-in 60 FPS presentation profile. QPC CPU/API boundaries only;
 * neither a successful primary Blt nor its return proves physical scanout.
 * No waiting, render-state changes, timing writes or per-frame file writes. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define PACING_WINDOW 120u
#define PACING_BINS 6u

typedef struct SpiderPacingFrame {
    LONG flip;
    LONGLONG entry,wait_in,wait_out,submit,complete,end;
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
} SpiderPacingWindow;
static struct {
    LONGLONG frequency;
    volatile LONG thread;
    int enabled,quiet;
    SpiderPacingFrame previous;
    SpiderPacingWindow window;
    void (*logger)(const char *);
} spider_pacing;

static void spider_pacing_init(int logging,unsigned cap,void (*logger)(const char *)) {
    char mode[8]; DWORD len; LARGE_INTEGER f;
    if(!logging || cap!=60u || !logger)return;
    len=GetEnvironmentVariableA("SPIDERMAN2K1FIX_PACING_TRACE",mode,sizeof(mode));
    if(!(len==1u && mode[0]=='1') && !(len==4u && !strcmp(mode,"full")))return;
    if(!QueryPerformanceFrequency(&f) || f.QuadPart<=0){logger("FPS-PACING: QPC unavailable");return;}
    spider_pacing.frequency=f.QuadPart;spider_pacing.logger=logger;
    spider_pacing.quiet=len==1u;spider_pacing.enabled=1;
    logger(spider_pacing.quiet?
        "FPS-PACING: ARMED quiet; suppress only per-draw WORLD-DEPTH: DRAW and FPS-WORLD-POSE log writes; CPU/API timestamps, not scanout":
        "FPS-PACING: ARMED full; existing log writes unchanged; CPU/API timestamps, not scanout");
}
static LONGLONG spider_pacing_clock(void) {
    LARGE_INTEGER t;
    return QueryPerformanceCounter(&t) && t.QuadPart>0?t.QuadPart:0;
}
static void spider_pacing_reset(void) {
    memset(&spider_pacing.previous,0,sizeof(spider_pacing.previous));
    memset(&spider_pacing.window,0,sizeof(spider_pacing.window));
}
static SpiderPacingFrame spider_pacing_begin(LONG flip,int eligible) {
    SpiderPacingFrame f={0}; LONG tid,owner;
    if(!spider_pacing.enabled)return f;
    tid=(LONG)GetCurrentThreadId();
    owner=InterlockedCompareExchange(&spider_pacing.thread,0,0);
    if(!owner && eligible)owner=InterlockedCompareExchange(&spider_pacing.thread,tid,0);
    if(owner && owner!=tid)return f;
    if(!eligible){if(owner==tid)spider_pacing_reset();return f;}
    f.flip=flip;f.entry=spider_pacing_clock();return f;
}
static void spider_pacing_mark(const SpiderPacingFrame *f,LONGLONG *mark) {
    if(f->entry)*mark=spider_pacing_clock();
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
}
/* Collect only consecutive, foreground, successful primary presentations.
 * Drop partial windows on a context change, missing sample or clock failure.
 * A long frame in a valid sequence is retained (including >33 ms stalls).
 * "between" is wall time between Flip hooks: native update/render plus
 * other work, not GPU render time. Blt includes any fallback retry. */
static void spider_pacing_collect(const SpiderPacingFrame *f,int valid) {
    SpiderPacingFrame *p=&spider_pacing.previous;
    SpiderPacingWindow *w=&spider_pacing.window;
    double d[PACING_PHASES],scale=1000.0/(double)spider_pacing.frequency;
    unsigned i;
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
    if(!w->n || d[PACING_SUBMIT]>w->worst[PACING_SUBMIT]){
        w->worst_flip=f->flip;memcpy(w->worst,d,sizeof(d));
    }
    for(i=0;i<PACING_PHASES;++i){w->sum[i]+=d[i];if(d[i]>w->max[i])w->max[i]=d[i];}
    ++w->submit_hist[spider_pacing_bin(d[PACING_SUBMIT])];
    ++w->complete_hist[spider_pacing_bin(d[PACING_COMPLETE])];
    w->no_wait+=d[PACING_WAIT]<0.1;
    w->work_over+=(f->wait_in-p->wait_out)*scale>=1000.0/60.0;
    *p=*f;
    if(++w->n==PACING_WINDOW){spider_pacing_report(f->flip);memset(w,0,sizeof(*w));}
}
static void spider_pacing_finish(SpiderPacingFrame *f,int eligible,int success) {
    if(!f->entry){
        if(spider_pacing.enabled && spider_pacing.thread==(LONG)GetCurrentThreadId())spider_pacing_reset();
        return;
    }
    f->end=spider_pacing_clock();spider_pacing_collect(f,eligible && success);
}
#endif
