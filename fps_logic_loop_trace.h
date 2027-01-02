#ifndef SPIDER_FPS_LOGIC_LOOP_TRACE_H
#define SPIDER_FPS_LOGIC_LOOP_TRACE_H
#include <math.h>
#include "fps_aim_reticle_interp.h"
#include "fps_anim_transition_policy.h"
#include "fps_anim_step_policy.h"
/* Diagnostic boundaries plus a branch-only 60 FPS simulation trial.
 * The trial requires existing opt-in FPSTimingTrace and a 60 FPS cap.
 * Native timing counters are never overwritten; temporary render transforms are restored.
 * Render interpolation is isolated in a branch-only guarded pilot.
 * A queue snapshot never follows any command pointers. */
#define FPS_LOGIC_WINDOW 120u
#define FPS_LOGIC_MAX_WINDOWS 128u
#define FPS_ANIM_SITES 5u
#define FPS_ANIM_SAMPLE_LIMIT 100000u
typedef void (__cdecl *FPSLogicCall)(void);
static FPSLogicCall const fps_logic_update_original=(FPSLogicCall)(uintptr_t)0x455400u;
static FPSLogicCall const fps_logic_queue_original=(FPSLogicCall)(uintptr_t)0x4de7f0u;
static FPSLogicCall const fps_logic_render_original=(FPSLogicCall)(uintptr_t)0x4555a0u;
typedef struct FPSLogicSample {
    uint32_t resource,tick,frame,gate1,gate2,mode;
} FPSLogicSample;
/* The native RunAnim/CycleAnim advance routine consumes the live
 * CBody delta and substitutes 2 for 0. Sample its actual input/output
 * in both the gameplay and camera/render phases. No actor is retained. */
typedef struct FPSAnimStats {
    unsigned calls,delta_hist[8],fallback2,delta_changed;
    unsigned active,integer_changed,fraction_changed,finished,player;
} FPSAnimStats;
typedef struct FPSLogicWindow {
    unsigned updates,queue_calls,render_calls,queue_missing,queue_multiple;
    unsigned queue_read_fail,queue_holes,queue_before,queue_after;
    unsigned update_frame_bad,delta_hist[7],ticks;
    FPSAnimStats anim[2][FPS_ANIM_SITES+1u]; /* final bucket: player only */
    unsigned anim_samples,anim_dropped;
    unsigned opportunities,skipped,cam_run,cam_skip,cam_refused,missed_steps;
    unsigned present_regular,present_adjusted,present_hist[7];
    unsigned anim_step_candidates,anim_step_calls,anim_step_player,anim_step_from1,anim_step_from3;
    unsigned anim_step_player_from1,anim_step_player_from3,anim_step_unexpected;
    unsigned anim_step_applied,anim_step_player_applied;
} FPSLogicWindow;
static FPSLogicWindow fps_logic_stats;
static FPSLogicSample fps_logic_prev;
static unsigned fps_logic_epoch,fps_logic_windows,fps_logic_valid;
static unsigned fps_logic_in_update,fps_logic_pending_render,fps_logic_in_render;
static unsigned fps_logic_eligible,fps_logic_attempted,fps_logic_installed;
static unsigned fps_anim_attempted,fps_anim_installed;
/* Bounded integer phase scheduler. Given elapsed native 60Hz ticks, run
 * at most one simulation step per render opportunity. Keep the fractional
 * phase and discard missed whole steps rather than issuing catch-up bursts. */
typedef struct FPSFixedClock {
    unsigned credit;
} FPSFixedClock;
static int fps_fixed_step(FPSFixedClock *c,unsigned elapsed,unsigned *missed){
    unsigned total=c->credit+elapsed;
    unsigned steps=total/2u;
    c->credit=total%2u;
    if(steps>1u)*missed+=steps-1u;
    return steps!=0u;
}
/* Trial: quantized native tick sampling may alternate 0/2 even when
 * consecutive successful presentations are one 60Hz interval apart.
 * Prefer one tick in that case, but keep the exact cumulative native
 * tick budget within +/- one tick. Never smooth a slow/nonconsecutive
 * presentation; never write native counters. */
typedef struct FPSPresentClock {
    int debt;
    uint32_t flip;
    int64_t end;
    unsigned valid;
} FPSPresentClock;
static FPSPresentClock fps_present_clock;
static unsigned fps_present_trial;
/* Test K: audit the common animation clock independently of the renderer.
 * 1 = measure, 2 = normalize only authenticated regular pairs. */
static unsigned fps_anim_step_trial,fps_anim_step_ticks;
static FPSAnimStepClock fps_anim_step_clock;
static unsigned fps_present_ticks(FPSPresentClock *c,unsigned native,int regular){
    int balance,wanted=1;
    if(!regular || native>2u)return native;
    balance=c->debt+(int)native;
    if(balance-wanted>1)wanted=balance-1;
    if(balance-wanted<-1)wanted=balance+1;
    c->debt=balance-wanted;
    return (unsigned)wanted;
}
/* Use the preceding successful foreground Flip timestamp, independent
 * of logging. Require consecutive distinct Flip serials and an active
 * authenticated 60 FPS limiter. Baseline/failed samples cannot smooth. */
static int fps_present_regular(FPSPresentClock *c){
#ifdef SPIDER_FPS_PACING_TRACE_H
    uint32_t flip=(uint32_t)spider_pacing.previous.flip;
    int64_t end=spider_pacing.previous.end,freq=spider_pacing.frequency,elapsed;
    int regular=0;
    if(freq<=0 || end<=0 || !spider_pacing.limiter_gameplay_ready ||
       !spider_pacing.limiter_gameplay_ready() ||
       spider_pacing.thread!=(LONG)GetCurrentThreadId()){
        c->valid=0;return 0;
    }
    if(c->valid && flip-c->flip==1u && end>c->end){
        elapsed=end-c->end;
        regular=elapsed>=freq/75 && elapsed<=freq/50;
    }
    c->flip=flip;c->end=end;c->valid=1;
    return regular;
#else
    (void)c;return 0;
#endif
}
typedef struct FPSFixedSample {
    FPSLogicSample logic;
    uint32_t player,camera;
} FPSFixedSample;
static FPSFixedSample fps_fixed_prev;
static FPSFixedClock fps_fixed_clock;
static unsigned fps_fixed_valid,fps_fixed_camera_attempted,fps_fixed_camera_installed;
static unsigned fps_fixed_skip_camera,fps_fixed_rendering,fps_fixed_announced,fps_fixed_refusal_logs;
typedef void (__cdecl *FPSFixedCameraCall)(void *,int);
static FPSFixedCameraCall const fps_fixed_camera_original=(FPSFixedCameraCall)(uintptr_t)0x460fc0u;
static const uintptr_t fps_anim_sites[FPS_ANIM_SITES]={
    0x460fa0u,0x461118u,0x48db73u,0x491c78u,0x49397fu};
typedef void (__attribute__((fastcall)) *FPSAnimCall)(void *,void *);
static FPSAnimCall const fps_anim_original=(FPSAnimCall)(uintptr_t)0x460da0u;

static int fps_logic_sample(FPSLogicSample *s){
    return fps_timing_read(0x6b4668u,&s->resource,4) && s->resource &&
        fps_timing_read(0x6b4ca8u,&s->tick,4) &&
        fps_timing_read(0x60cfa8u,&s->frame,4) &&
        fps_timing_read(0x5fae98u,&s->gate1,4) && !s->gate1 &&
        fps_timing_read(0x60cfb0u,&s->gate2,4) && !s->gate2 &&
        fps_timing_read(0x60cfa4u,&s->mode,4) && !s->mode;
}
static void fps_logic_reset(void){
    memset(&fps_logic_stats,0,sizeof(fps_logic_stats));
    fps_logic_valid=0;fps_logic_pending_render=0;
}
/* Pacing comparisons also need the bounded fixed-logic/pose census.
 * Unlike FPSTimingTrace, this does not arm unrelated level, script,
 * save-state or keyboard probes, nor change interpolation mode. */
static int fps_logic_pacing_watch(void){
#ifdef SPIDER_FPS_PACING_TRACE_H
    return fps_timing_fixed60 && spider_pacing.enabled;
#else
    return 0;
#endif
}
static int fps_logic_watch(void){
    return fps_logic_eligible && (fps_timing_enabled || fps_logic_pacing_watch()) &&
        GetCurrentThreadId()==fps_timing_thread &&
        fps_logic_windows<FPS_LOGIC_MAX_WINDOWS;
}
static void fps_anim_count(FPSAnimStats *a,uint32_t dt,uint32_t after,
    unsigned dir,unsigned frame_changed,unsigned fraction_changed,
    unsigned finished,unsigned player){
    ++a->calls;++a->delta_hist[dt<=6u?dt:7u];
    if(!dt && after==2u)++a->fallback2;
    else if(dt!=after)++a->delta_changed;
    if(dir==1u || dir==255u)++a->active;
    a->integer_changed+=frame_changed;a->fraction_changed+=fraction_changed;
    a->finished+=finished;a->player+=player;
}
static void fps_anim_observe(unsigned site,void *obj,void *edx){
    FPSAnimStats *a;
    volatile BYTE *p=(volatile BYTE *)obj;
    uint32_t dt,after;
    unsigned dir,frame,fraction,done,player,phase,frame_changed,fraction_changed,finished;
    int watch,eligible,override;
    if(!obj || (!fps_logic_in_update && !fps_logic_in_render) ||
       GetCurrentThreadId()!=fps_timing_thread){
        fps_anim_original(obj,edx);return;
    }
    watch=fps_logic_watch();
    if(watch && fps_logic_stats.anim_samples>=FPS_ANIM_SAMPLE_LIMIT){
        if(fps_logic_stats.anim_dropped<UINT32_MAX)++fps_logic_stats.anim_dropped;
        watch=0;
    }
    if(!watch && !(fps_anim_step_trial==2u && fps_logic_in_update && fps_anim_step_ticks)){
        fps_anim_original(obj,edx);return;
    }
    phase=fps_logic_in_update?0u:1u;
    /* The authenticated native animation routine accesses these fields,
     * makes no further calls, and cannot free/replace the object. */
    dt=*(const volatile uint32_t *)(p+0x80);
    frame=*(const volatile uint16_t *)(p+0x128);
    fraction=*(const volatile uint16_t *)(p+0x146);
    dir=p[0x141];done=p[0x142];
    player=*(const volatile uint32_t *)p==0x53c464u;
    eligible=fps_anim_step_trial && !phase &&
        fps_anim_step_override(fps_anim_step_ticks,dt,dir);
    override=eligible && fps_anim_step_trial==2u;
    if(eligible && watch){
        ++fps_logic_stats.anim_step_calls;
        if(override){
            ++fps_logic_stats.anim_step_applied;
            if(player)++fps_logic_stats.anim_step_player_applied;
        }
        if(dt==1u)++fps_logic_stats.anim_step_from1;
        else ++fps_logic_stats.anim_step_from3;
        if(player){
            ++fps_logic_stats.anim_step_player;
            if(dt==1u)++fps_logic_stats.anim_step_player_from1;
            else ++fps_logic_stats.anim_step_player_from3;
        }
    }
    /* Restore the exact input delta BEFORE the caller can use it for
     * physics, AI or scripts. In mode 1 nothing is written. */
    if(override)*(volatile uint32_t *)(p+0x80)=2u;
    fps_anim_original(obj,edx);
    after=*(const volatile uint32_t *)(p+0x80);
    if(override){
        *(volatile uint32_t *)(p+0x80)=dt;
        if(after!=2u){
            if(watch)++fps_logic_stats.anim_step_unexpected;
            fps_anim_step_trial=1u;
            fps_timing_log("FPS-ANIM-STEP: unexpected native delta output; normalization disabled, audit only");
        }
        after=dt; /* report original delta in pre-existing census */
    }
    if(!watch)return;
    ++fps_logic_stats.anim_samples;
    a=&fps_logic_stats.anim[phase][site];
    frame_changed=frame!=*(const volatile uint16_t *)(p+0x128);
    fraction_changed=fraction!=*(const volatile uint16_t *)(p+0x146);
    finished=!done && p[0x142]!=0;
    fps_anim_count(a,dt,after,dir,frame_changed,fraction_changed,finished,player);
    if(player)fps_anim_count(&fps_logic_stats.anim[phase][FPS_ANIM_SITES],
        dt,after,dir,frame_changed,fraction_changed,finished,player);
}
#define FPS_ANIM_WRAPPER(n) static void __attribute__((fastcall)) fps_anim_wrap##n(void *p,void *d){fps_anim_observe(n,p,d);}
FPS_ANIM_WRAPPER(0)
FPS_ANIM_WRAPPER(1)
FPS_ANIM_WRAPPER(2)
FPS_ANIM_WRAPPER(3)
FPS_ANIM_WRAPPER(4)
#undef FPS_ANIM_WRAPPER
static FPSAnimCall const fps_anim_wrappers[FPS_ANIM_SITES]={
    fps_anim_wrap0,fps_anim_wrap1,fps_anim_wrap2,fps_anim_wrap3,fps_anim_wrap4};
static void fps_anim_report(void){
    unsigned phase,i;
    char line[512];
    snprintf(line,sizeof(line),"FPS-ANIM-WINDOW: epoch=%u updates=%u ticks=%u samples=%u dropped=%u",
        fps_logic_epoch,fps_logic_stats.updates,fps_logic_stats.ticks,
        fps_logic_stats.anim_samples,fps_logic_stats.anim_dropped);
    fps_timing_log(line);
    for(phase=0;phase<2u;++phase)for(i=0;i<=FPS_ANIM_SITES;++i){
        const FPSAnimStats *a=&fps_logic_stats.anim[phase][i];
        if(!a->calls)continue;
        snprintf(line,sizeof(line),"FPS-ANIM: epoch=%u phase=%s scope=%s site=%08lX calls=%u dt_hist=%u,%u,%u,%u,%u,%u,%u,%u fallback2=%u delta_changed=%u active=%u integer_changed=%u fraction_changed=%u finished=%u player=%u",
            fps_logic_epoch,phase?"render":"logic",i==FPS_ANIM_SITES?"player":"all",
            i==FPS_ANIM_SITES?0ul:(unsigned long)fps_anim_sites[i],
            a->calls,a->delta_hist[0],a->delta_hist[1],a->delta_hist[2],a->delta_hist[3],
            a->delta_hist[4],a->delta_hist[5],a->delta_hist[6],a->delta_hist[7],
            a->fallback2,a->delta_changed,a->active,a->integer_changed,
            a->fraction_changed,a->finished,a->player);
        fps_timing_log(line);
    }
}
static void fps_logic_report(void){
    const FPSLogicWindow *w=&fps_logic_stats;
    char line[512];
    snprintf(line,sizeof(line),"FPS-LOGIC-WINDOW: epoch=%u updates=%u ticks=%u shadow30=%u remainder30=%u shadow20=%u remainder20=%u queue_calls=%u render_calls=%u queue_missing=%u queue_multiple=%u queue_before=%u queue_after=%u queue_holes=%u queue_read_fail=%u frame_bad=%u d_hist=%u,%u,%u,%u,%u,%u,%u; common native boundaries, no cadence changes",
        fps_logic_epoch,w->updates,w->ticks,w->ticks/2u,w->ticks%2u,
        w->ticks/3u,w->ticks%3u,w->queue_calls,w->render_calls,
        w->queue_missing,w->queue_multiple,w->queue_before,w->queue_after,
        w->queue_holes,w->queue_read_fail,w->update_frame_bad,
        w->delta_hist[0],w->delta_hist[1],w->delta_hist[2],w->delta_hist[3],
        w->delta_hist[4],w->delta_hist[5],w->delta_hist[6]);
    fps_timing_log(line);if(fps_anim_installed)fps_anim_report();++fps_logic_windows;
}
static int fps_fixed_sample(FPSFixedSample *s){
    uint32_t flags;
    /* Native special input/debug branches (AH: 0x01,0x02,0x04)
     * cannot be throttled; keep all their original handling. */
    return fps_logic_sample(&s->logic) &&
        fps_timing_read(0x2e0988cu,&flags,4) && !(flags&0x700u) &&
        fps_timing_read(0x6a9038u,&s->player,4) && s->player &&
        fps_timing_read(0x56f3b8u,&s->camera,4) && s->camera;
}
static int fps_fixed_same(const FPSFixedSample *a,const FPSFixedSample *b){
    return a->logic.resource==b->logic.resource &&
        a->player==b->player && a->camera==b->camera;
}
/* Render interpolation preparation: observe actual camera setup and animated
 * model submissions, retain two adjacent native simulation snapshots and
 * compute shadow midpoints for the guarded render-only pilot. Never write animation state.
 * Camera +0x34 is the unscaled basis; +0x54/+0x74 are derived by setup. */
#define FPS_INTERP_SLOTS 128u
#define FPS_INTERP_SCALE 4096.0
#define FPS_INTERP_JUMP 512u /* diagnostic only, in whole world units */
typedef struct FPSInterpPose {
    int32_t pos[3];
    int16_t basis[9];
    uint16_t anim_frame,anim_frac,anim_clip,render_flags;
    uint32_t vtable,model;
} FPSInterpPose;
typedef struct FPSInterpHistory {
    uint32_t key,frame;
    unsigned valid,adjacent;
    FPSInterpPose previous,current;
} FPSInterpHistory;
typedef struct FPSInterpCounts {
    unsigned samples,seed,pairs,repeat,drift,gap,identity;
    unsigned pos_move,rot_move,anim_move,large_jump,invalid_basis;
    unsigned phase0,phase1,mid_pos,mid_rot,render_pos_write,render_rot_write,render_anim_write;
    uint32_t max_world_delta;
} FPSInterpCounts;
typedef struct FPSInterpWindow {
    unsigned frames,body_calls,player_calls,read_fail,overflow,context_refused;
    unsigned live_camera,live_camera_restored,live_body,live_body_restored,live_player,live_refused,live_body_refused,live_mismatch;
    unsigned relative_applied,relative_player,relative_changed,relative_player_changed,relative_refused,relative_hold;
    unsigned world_verified,world_prepare_refused,world_restored,world_end_refused;
    FPSInterpCounts camera,player,actors;
} FPSInterpWindow;
static FPSInterpHistory fps_interp_camera,fps_interp_actors[FPS_INTERP_SLOTS];
static FPSInterpWindow fps_interp_stats;
static FPSInterpPose fps_interp_camera_before;
static unsigned fps_interp_attempted,fps_interp_installed,fps_interp_active,fps_interp_history;
static uint32_t fps_interp_frame;
static unsigned fps_interp_phase;
static volatile int32_t fps_interp_shadow_pos[3];
static volatile int16_t fps_interp_shadow_basis[9];
/* Camera-only opt-in. The rigid actor/bone validator remains unchanged. */
static unsigned fps_interp_camera_guard;
/* Opt-in coherent native root/pose at animation selector boundaries. */
static unsigned fps_anim_transition_guard,fps_anim_transition_lines;
static unsigned fps_interp_camera_guard_applied,fps_interp_camera_guard_relative,fps_interp_camera_guard_relative_refused;

typedef void (__cdecl *FPSInterpCameraCall)(void *,void *,void *);
typedef void (__cdecl *FPSInterpBodyCall)(void *,int);
static FPSInterpCameraCall const fps_interp_camera_original=(FPSInterpCameraCall)(uintptr_t)0x472dc0u;
static FPSInterpBodyCall const fps_interp_body_original=(FPSInterpBodyCall)(uintptr_t)0x474c10u;

/* Verify the 12-bit fixed-point basis before converting it. Mirrored,
 * scaled and degenerate matrices are deliberately excluded. */
static int fps_interp_basis_valid(const int16_t b[9]){
    const int64_t unit=4096LL*4096LL,tol=unit/16;
    unsigned i,j,k;
    int64_t det;
    for(i=0;i<3u;++i)for(j=i;j<3u;++j){
        int64_t dot=0,expected=(i==j?unit:0);
        for(k=0;k<3u;++k)dot+=(int64_t)b[i*3u+k]*b[j*3u+k];
        if(dot<expected-tol || dot>expected+tol)return 0;
    }
    det=(int64_t)b[0]*((int64_t)b[4]*b[8]-(int64_t)b[5]*b[7])
        -(int64_t)b[1]*((int64_t)b[3]*b[8]-(int64_t)b[5]*b[6])
        +(int64_t)b[2]*((int64_t)b[3]*b[7]-(int64_t)b[4]*b[6]);
    return det>0;
}
/* Observed native camera bases can retain scale/shear (Gram diagonal
 * error up to 0.112, determinant down to 0.888 in recorded trajectories).
 * Admit a small, positive, invertible affine envelope for the CAMERA
 * ONLY. Reject mirrors, singular matrices, strong shear and scale.
 * The midpoint must independently pass the same guard, in both phases. */
static int fps_interp_camera_affine_valid(const int16_t b[9]){
    const int64_t unit=4096LL*4096LL,volume=4096LL*4096LL*4096LL;
    int64_t det;
    unsigned i,j,k;
    for(i=0;i<3u;++i)for(j=i;j<3u;++j){
        int64_t dot=0,expected=(i==j?unit:0),tol=(i==j?unit/8:unit/16);
        for(k=0;k<3u;++k)dot+=(int64_t)b[i*3u+k]*b[j*3u+k];
        if(dot<expected-tol || dot>expected+tol)return 0;
    }
    det=(int64_t)b[0]*((int64_t)b[4]*b[8]-(int64_t)b[5]*b[7])
        -(int64_t)b[1]*((int64_t)b[3]*b[8]-(int64_t)b[5]*b[6])
        +(int64_t)b[2]*((int64_t)b[3]*b[7]-(int64_t)b[4]*b[6]);
    return det>volume*4/5 && det<volume*6/5;
}
static void fps_interp_affine_average(const int16_t a[9],const int16_t b[9],int16_t out[9]){
    unsigned i;
    for(i=0;i<9u;++i){
        int32_t sum=(int32_t)a[i]+b[i];
        out[i]=(int16_t)((sum+(sum<0?-1:1))/2);
    }
}
static int fps_interp_camera_affine_pair(const int16_t a[9],const int16_t b[9],int16_t mid[9]){
    if(!fps_interp_camera_affine_valid(a)||!fps_interp_camera_affine_valid(b))return 0;
    fps_interp_affine_average(a,b,mid);
    return fps_interp_camera_affine_valid(mid);
}
static int fps_interp_camera_guard_needed(const int16_t a[9],const int16_t b[9]){
    return fps_interp_camera_guard && (!fps_interp_basis_valid(a)||!fps_interp_basis_valid(b));
}
static int fps_interp_normalize(double q[4]){
    double n=sqrt(q[0]*q[0]+q[1]*q[1]+q[2]*q[2]+q[3]*q[3]);
    unsigned i;
    if(!(n>1e-8 && n<10.0))return 0;
    for(i=0;i<4u;++i)q[i]/=n;
    return 1;
}
/* Row-major proper rotation matrix -> quaternion (w,x,y,z). The same
 * convention is used in the inverse; no angle-wrap discontinuity. */
static int fps_interp_quat(const int16_t b[9],double q[4]){
    double m[9],s,t;
    unsigned i;
    if(!fps_interp_basis_valid(b))return 0;
    for(i=0;i<9u;++i)m[i]=b[i]/FPS_INTERP_SCALE;
    t=m[0]+m[4]+m[8];
    if(t>0.0){s=2.0*sqrt(t+1.0);q[0]=s/4.0;q[1]=(m[7]-m[5])/s;q[2]=(m[2]-m[6])/s;q[3]=(m[3]-m[1])/s;}
    else if(m[0]>m[4] && m[0]>m[8]){s=2.0*sqrt(1.0+m[0]-m[4]-m[8]);q[0]=(m[7]-m[5])/s;q[1]=s/4.0;q[2]=(m[1]+m[3])/s;q[3]=(m[2]+m[6])/s;}
    else if(m[4]>m[8]){s=2.0*sqrt(1.0+m[4]-m[0]-m[8]);q[0]=(m[2]-m[6])/s;q[1]=(m[1]+m[3])/s;q[2]=s/4.0;q[3]=(m[5]+m[7])/s;}
    else{s=2.0*sqrt(1.0+m[8]-m[0]-m[4]);q[0]=(m[3]-m[1])/s;q[1]=(m[2]+m[6])/s;q[2]=(m[5]+m[7])/s;q[3]=s/4.0;}
    return fps_interp_normalize(q);
}
static int fps_interp_mid_basis(const int16_t a[9],const int16_t b[9],int16_t out[9]){
    double p[4],q[4],m[9],dot,w,x,y,z;
    unsigned i;
    if(!fps_interp_quat(a,p)||!fps_interp_quat(b,q))return 0;
    dot=p[0]*q[0]+p[1]*q[1]+p[2]*q[2]+p[3]*q[3];
    /* Near-antipodal rotations (180-degree relative rotation) have an
     * ambiguous shortest path. Treat them as a potential discontinuity. */
    if(dot>-0.015 && dot<0.015)return 0;
    for(i=0;i<4u;++i)p[i]+=dot<0.0?-q[i]:q[i];
    if(!fps_interp_normalize(p))return 0;
    w=p[0];x=p[1];y=p[2];z=p[3];
    m[0]=1.0-2.0*(y*y+z*z);m[1]=2.0*(x*y-z*w);m[2]=2.0*(x*z+y*w);
    m[3]=2.0*(x*y+z*w);m[4]=1.0-2.0*(x*x+z*z);m[5]=2.0*(y*z-x*w);
    m[6]=2.0*(x*z-y*w);m[7]=2.0*(y*z+x*w);m[8]=1.0-2.0*(x*x+y*y);
    for(i=0;i<9u;++i){double v=m[i]*FPS_INTERP_SCALE;out[i]=(int16_t)(v+(v<0.0?-0.5:0.5));}
    return fps_interp_basis_valid(out);
}
static int fps_interp_same_transform(const FPSInterpPose *a,const FPSInterpPose *b){
    return !memcmp(a->pos,b->pos,sizeof(a->pos)) && !memcmp(a->basis,b->basis,sizeof(a->basis));
}
static int fps_interp_same_anim(const FPSInterpPose *a,const FPSInterpPose *b){
    return a->anim_frame==b->anim_frame && a->anim_frac==b->anim_frac &&
        (!fps_anim_transition_guard || a->anim_clip==b->anim_clip);
}
static void fps_interp_seed(FPSInterpHistory *h,uint32_t key,uint32_t frame,const FPSInterpPose *p){
    h->valid=1;h->adjacent=0;h->key=key;h->frame=frame;h->current=*p;
}
/* One snapshot per simulation frame, never advance history on repeated
 * presentations. Any identity or cadence discontinuity reseeds it. */
static void fps_interp_sample(FPSInterpHistory *h,FPSInterpCounts *s,
    uint32_t key,uint32_t frame,unsigned phase,unsigned units,const FPSInterpPose *p){
    unsigned i,delta,move=0,rot=0;
    uint32_t max_delta=0;
    int32_t middle[3];
    int16_t basis[9];
    ++s->samples;
    if(!h->valid){++s->seed;fps_interp_seed(h,key,frame,p);return;}
    if(h->key!=key || h->current.vtable!=p->vtable || h->current.model!=p->model){
        ++s->identity;fps_interp_seed(h,key,frame,p);return;
    }
    delta=frame-h->frame;
    if(!delta){
        ++s->repeat;
        if(!fps_interp_same_transform(&h->current,p) || !fps_interp_same_anim(&h->current,p)){
            ++s->drift;fps_interp_seed(h,key,frame,p);return;
        }
    }else if(delta==1u){
        ++s->pairs;h->previous=h->current;h->current=*p;h->frame=frame;h->adjacent=1;
        s->pos_move+=memcmp(h->previous.pos,p->pos,sizeof(p->pos))!=0;
        s->rot_move+=memcmp(h->previous.basis,p->basis,sizeof(p->basis))!=0;
        s->anim_move+=!fps_interp_same_anim(&h->previous,p);
    }else{++s->gap;fps_interp_seed(h,key,frame,p);return;}
    if(!h->adjacent)return;
    for(i=0;i<3u;++i){
        int64_t d=(int64_t)h->current.pos[i]-h->previous.pos[i];
        uint32_t abs_d=(uint32_t)(d<0?-d:d);
        if(abs_d>max_delta)max_delta=abs_d;
        middle[i]=(int32_t)((int64_t)h->previous.pos[i]+(phase?d/2:0));
        move|=middle[i]!=h->current.pos[i];
    }
    if(max_delta/units>s->max_world_delta)s->max_world_delta=max_delta/units;
    if((uint64_t)max_delta>(uint64_t)FPS_INTERP_JUMP*units){++s->large_jump;return;}
    if(units==1u && fps_interp_camera_guard_needed(h->previous.basis,h->current.basis)){
        if(!fps_interp_camera_affine_pair(h->previous.basis,h->current.basis,basis)){++s->invalid_basis;return;}
        if(!phase)memcpy(basis,h->previous.basis,sizeof(basis));
    }else if(!phase){
        if(!fps_interp_basis_valid(h->previous.basis)||!fps_interp_basis_valid(h->current.basis)){++s->invalid_basis;return;}
        memcpy(basis,h->previous.basis,sizeof(basis));
    }else if(!memcmp(h->previous.basis,h->current.basis,sizeof(basis)))memcpy(basis,h->current.basis,sizeof(basis));
    else if(!fps_interp_mid_basis(h->previous.basis,h->current.basis,basis)){++s->invalid_basis;return;}
    rot=memcmp(basis,h->current.basis,sizeof(basis))!=0;
    if(phase){++s->phase1;s->mid_pos+=move;s->mid_rot+=rot;}else ++s->phase0;
    /* Publish only into private scratch storage; neither native actor nor
     * renderer reads these values. Volatile keeps the trial from becoming
     * a dead computation under optimization. */
    for(i=0;i<3u;++i)fps_interp_shadow_pos[i]=middle[i];
    for(i=0;i<9u;++i)fps_interp_shadow_basis[i]=basis[i];
}
static int fps_interp_read_camera(FPSInterpPose *p){
    BYTE data[0x46];
    memset(p,0,sizeof(*p));
    if(!fps_timing_read(0x56f1b0u,data,sizeof(data)))return 0;
    memcpy(p->pos,data+4,sizeof(p->pos));memcpy(p->basis,data+0x34,sizeof(p->basis));
    return 1;
}
static int fps_interp_read_body(uintptr_t actor,FPSInterpPose *p){
    BYTE data[0x176];uint16_t type,model;
    memset(p,0,sizeof(*p));
    if(!actor || !fps_timing_read(actor,data,sizeof(data)))return 0;
    memcpy(&p->vtable,data,4);if(!p->vtable)return 0;
    memcpy(&type,data+0x38,2);memcpy(&model,data+0x1a,2);
    p->model=((uint32_t)type<<16)|model;
    memcpy(p->pos,data+8,sizeof(p->pos));memcpy(p->basis,data+0x164,sizeof(p->basis));
    memcpy(&p->anim_frame,data+0x128,2);memcpy(&p->anim_frac,data+0x146,2);
    memcpy(&p->anim_clip,data+0x12a,2); /* same native selector as FPSBoneIdentity.clip */
    memcpy(&p->render_flags,data+0x12c,2);
    return 1;
}
/* Test O: read-only per-presentation census. Same pre-render sample at
 * native 30 and fixed 60; only fixed 60 already has body/bone hooks.
 * No new native hooks, decoder calls, or change to interpolation policy.
 * Batch the bounded lines to avoid opening the log once per presentation. */
#define FPS_POSE_AUDIT_LIMIT 7200u
#define FPS_POSE_AUDIT_BATCH 16u
static struct {
    unsigned checked,enabled,active,lines,pending,used;
    uint32_t player,frame,tick,resource,dt;
    unsigned dir,done,body,phase,root_applied,camera_applied,bones,count;
    uint32_t native_hash,draw_hash;
    FPSInterpPose pre,draw;
    char buffer[FPS_POSE_AUDIT_BATCH*768u];
} fps_pose_audit;

/* R4: opt-in, read-only joint census. Each accepted midpoint records the
 * actual endpoint and submitted part matrices, before native renderer swaps.
 * This intentionally makes no assumptions about a precomputed pose's
 * hierarchy, and does not change any interpolation or draw decision.
 * Binary words are logged as bytewise little-endian hex, batched after render. */
#define FPS_JOINT_AUDIT_LIMIT 2400u
#define FPS_JOINT_AUDIT_BATCH 8u
#define FPS_JOINT_AUDIT_LINE 10240u
static struct {
    unsigned enabled,parent_supported,lines,pending,used;
    char buffer[FPS_JOINT_AUDIT_BATCH*FPS_JOINT_AUDIT_LINE];
} fps_joint_audit;
static void fps_joint_audit_flush(void){
    if(!fps_joint_audit.pending)return;
    fps_timing_log(fps_joint_audit.buffer);
    fps_joint_audit.pending=fps_joint_audit.used=0;
}
static void fps_joint_audit_enable(void){
    char mode[4];
    /* The hierarchy decoder reads the exact parent-index table here.
     * Its interpretation is authenticated only for format 0x2c. */
    static const BYTE parent_read[]={0x8b,0x4c,0x24,0x18,0x8b,0xb7,0x34,0x01,0x00,0x00,
        0x25,0xff,0xff,0x00,0x00,0x8b,0x51,0x20,0x33,0xc9,0x66,0x8b,0x0c,0x42};
    fps_joint_audit.enabled=fps_pose_audit.enabled &&
        GetEnvironmentVariableA("SPIDERMAN2K1FIX_JOINT_AUDIT",mode,sizeof(mode))==1u && mode[0]=='1';
    if(!fps_joint_audit.enabled)return;
    fps_joint_audit.parent_supported=fps_timing_sig(0x434149u,parent_read,sizeof(parent_read));
    fps_timing_log("FPS-JOINT-AUDIT: ACTIVE read-only phase1 old/current/submitted matrices; little-endian i16[9+3]; parent table only authenticated hierarchy; batch=8 limit=2400");
}

static void fps_pose_audit_begin(void){
    FPSLogicSample logic;
    unsigned char anim[2];
    char mode[4];
    fps_pose_audit.active=0;
    if(!fps_pose_audit.checked){
        fps_pose_audit.checked=1;
        fps_pose_audit.enabled=fps_timing_enabled &&
            GetEnvironmentVariableA("SPIDERMAN2K1FIX_POSE_AUDIT",mode,sizeof(mode))==1u && mode[0]=='1';
        if(fps_pose_audit.enabled)
            fps_timing_log("FPS-POSE-AUDIT: read-only pre-render snapshots at 30/60; fixed-60 body/bone observation; batch=16 limit=7200");
        fps_joint_audit_enable();
    }
    if(!fps_pose_audit.enabled || !fps_logic_eligible || !fps_timing_enabled ||
       fps_pose_audit.lines>=FPS_POSE_AUDIT_LIMIT || !fps_logic_sample(&logic) ||
       !fps_timing_read(0x6a9038u,&fps_pose_audit.player,4) ||
       !fps_interp_read_body(fps_pose_audit.player,&fps_pose_audit.pre) ||
       fps_pose_audit.pre.vtable!=0x53c464u ||
       !fps_timing_read((uintptr_t)fps_pose_audit.player+0x80u,&fps_pose_audit.dt,4) ||
       !fps_timing_read((uintptr_t)fps_pose_audit.player+0x141u,anim,sizeof(anim)))return;
    fps_pose_audit.frame=logic.frame;fps_pose_audit.tick=logic.tick;
    fps_pose_audit.resource=logic.resource;fps_pose_audit.dir=anim[0];fps_pose_audit.done=anim[1];
    fps_pose_audit.body=fps_pose_audit.phase=fps_pose_audit.root_applied=fps_pose_audit.camera_applied=0;
    fps_pose_audit.bones=fps_pose_audit.count=0;
    fps_pose_audit.native_hash=fps_pose_audit.draw_hash=0;
    memset(&fps_pose_audit.draw,0,sizeof(fps_pose_audit.draw));
    fps_pose_audit.active=1;
}
static uint32_t fps_pose_audit_hash(const void *p,size_t bytes){
    const unsigned char *a=(const unsigned char*)p;uint32_t h=2166136261u;
    for(size_t i=0;i<bytes;++i)h=(h^a[i])*16777619u;
    return h;
}
static void fps_pose_audit_end(void){
    char line[768];
    unsigned n;
    const FPSInterpPose *a=&fps_pose_audit.pre,*b=&fps_pose_audit.draw;
    if(!fps_pose_audit.active){fps_joint_audit_flush();return;}
    if(fps_joint_audit.pending>=FPS_JOINT_AUDIT_BATCH ||
       fps_joint_audit.lines==FPS_JOINT_AUDIT_LIMIT)fps_joint_audit_flush();
    fps_pose_audit.active=0;
    int len=snprintf(line,sizeof(line),
        "FPS-POSE-SAMPLE: cap=%u epoch=%u seq=%u resource=%08lx sim=%lu tick=%lu clip=%u frame=%u frac=%u dt=%lu dir=%u done=%u root=%ld,%ld,%ld basis=%d,%d,%d,%d,%d,%d,%d,%d,%d body=%u phase=%u root_applied=%u camera=%u draw_clip=%u draw_frame=%u draw_frac=%u draw_root=%ld,%ld,%ld draw_basis=%d,%d,%d,%d,%d,%d,%d,%d,%d bones=%u count=%u native_hash=%08lx draw_hash=%08lx",
        fps_timing_script_cap,fps_logic_epoch,fps_pose_audit.lines,
        (unsigned long)fps_pose_audit.resource,(unsigned long)fps_pose_audit.frame,(unsigned long)fps_pose_audit.tick,
        a->anim_clip,a->anim_frame,a->anim_frac,(unsigned long)fps_pose_audit.dt,fps_pose_audit.dir,fps_pose_audit.done,
        (long)a->pos[0],(long)a->pos[1],(long)a->pos[2],
        a->basis[0],a->basis[1],a->basis[2],a->basis[3],a->basis[4],a->basis[5],a->basis[6],a->basis[7],a->basis[8],
        fps_pose_audit.body,fps_pose_audit.phase,fps_pose_audit.root_applied,fps_pose_audit.camera_applied,
        b->anim_clip,b->anim_frame,b->anim_frac,(long)b->pos[0],(long)b->pos[1],(long)b->pos[2],
        b->basis[0],b->basis[1],b->basis[2],b->basis[3],b->basis[4],b->basis[5],b->basis[6],b->basis[7],b->basis[8],
        fps_pose_audit.bones,fps_pose_audit.count,(unsigned long)fps_pose_audit.native_hash,(unsigned long)fps_pose_audit.draw_hash);
    if(len<=0 || (unsigned)len>=sizeof(line))return;
    n=(unsigned)len;
    if(fps_pose_audit.used+n+2u>sizeof(fps_pose_audit.buffer))return;
    if(fps_pose_audit.used)fps_pose_audit.buffer[fps_pose_audit.used++]='\n';
    memcpy(fps_pose_audit.buffer+fps_pose_audit.used,line,n+1u);
    fps_pose_audit.used+=n;++fps_pose_audit.pending;++fps_pose_audit.lines;
    if(fps_pose_audit.pending==FPS_POSE_AUDIT_BATCH || fps_pose_audit.lines==FPS_POSE_AUDIT_LIMIT){
        fps_timing_log(fps_pose_audit.buffer);
        fps_pose_audit.pending=fps_pose_audit.used=0;
    }
}
static FPSInterpHistory *fps_interp_slot(uint32_t key,uint32_t frame){
    FPSInterpHistory *candidate=NULL;
    unsigned i;
    for(i=0;i<FPS_INTERP_SLOTS;++i){
        FPSInterpHistory *h=&fps_interp_actors[i];
        if(h->valid && h->key==key)return h;
        if(!candidate && (!h->valid || frame-h->frame>2u))candidate=h;
    }
    if(candidate)candidate->valid=0;
    return candidate;
}
static void fps_interp_compare(FPSInterpCounts *s,const FPSInterpPose *before,const FPSInterpPose *after){
    s->render_pos_write+=memcmp(before->pos,after->pos,sizeof(before->pos))!=0;
    s->render_rot_write+=memcmp(before->basis,after->basis,sizeof(before->basis))!=0;
    s->render_anim_write+=!fps_interp_same_anim(before,after);
}
/* Visible pilot: render-scoped source transforms only. A complete camera
 * and player pair is mandatory for each frame. Discontinuities fall back
 * together, while a newly visible/unsupported NPC falls back independently.
 * Do not change animation counters, collision coordinates/caches or AI.
 * The common renderer rereads source positions and bases in several paths;
 * temporarily substituting the audited fields keeps these reads coherent.
 * Native values are restored before the render hook returns. */
static unsigned fps_interp_visible_armed,fps_interp_visible_disabled,fps_interp_camera_applied;
enum { FPS_INTERP_TEST_BOTH=0, FPS_INTERP_TEST_CAMERA=1, FPS_INTERP_TEST_BODY=2, FPS_INTERP_TEST_BONES=3, FPS_INTERP_TEST_RELATIVE=4 };
static unsigned fps_interp_test_mode=FPS_INTERP_TEST_BOTH,fps_interp_pair_ready;
static unsigned fps_interp_pair_held;
static uint32_t fps_interp_pair_held_frame;
/* Opt-in one-binary render benchmark: fixed 30 Hz simulation always stays
 * active. Alternate balanced 120-opportunity blocks: no transform observer,
 * shadow observer, visible interpolation, visible, shadow, no observer.
 * Only change modes between complete render scopes; a gap discards partial
 * statistics. Do not remove any live restoration/identity guards. */
enum { FPS_INTERP_BENCH_OFF=0, FPS_INTERP_BENCH_SHADOW=1, FPS_INTERP_BENCH_LIVE=2 };
typedef struct FPSInterpPerf {
    uint64_t render,camera,body,restore;
    unsigned frames,fail;
} FPSInterpPerf;
static FPSInterpPerf fps_interp_perf;
static uint64_t fps_interp_bench_frequency;
static unsigned fps_interp_bench_enabled,fps_interp_bench_block,fps_interp_bench_in_render;
static unsigned fps_interp_bench_mode=FPS_INTERP_BENCH_LIVE;
static const unsigned fps_interp_bench_order[]={0u,1u,2u,2u,1u,0u};
static const char *fps_interp_bench_name(void){
    return fps_interp_bench_mode==FPS_INTERP_BENCH_OFF?"off":
        fps_interp_bench_mode==FPS_INTERP_BENCH_SHADOW?"shadow":"live";
}
static uint64_t fps_interp_perf_now(void){
    LARGE_INTEGER t;
    if(!QueryPerformanceCounter(&t)){++fps_interp_perf.fail;return 0;}
    return (uint64_t)t.QuadPart;
}
static void fps_interp_perf_add(uint64_t *sum,uint64_t start){
    uint64_t end=fps_interp_perf_now();
    if(start && end>=start)*sum+=end-start;else ++fps_interp_perf.fail;
}
static double fps_interp_perf_us(uint64_t ticks){
    return fps_interp_perf.frames && fps_interp_bench_frequency?
        (double)ticks*1000000.0/((double)fps_interp_bench_frequency*fps_interp_perf.frames):0.0;
}
static void fps_interp_bench_init(void){
    char mode[8];LARGE_INTEGER freq;
    /* Read once: ordinary gameplay keeps the previous visible pilot. */
    if(GetEnvironmentVariableA("SPIDERMAN2K1FIX_INTERP_BENCH",mode,sizeof(mode))!=1u || mode[0]!='1')return;
    if(!fps_interp_visible_armed || !QueryPerformanceFrequency(&freq) || freq.QuadPart<=0){
        fps_timing_log("FPS-INTERP-BENCH: unavailable (live preflight or QPC failed)");return;
    }
    fps_interp_bench_frequency=(uint64_t)freq.QuadPart;
    fps_interp_bench_enabled=1;fps_interp_bench_mode=fps_interp_bench_order[0];
    fps_timing_log("FPS-INTERP-BENCH: ACTIVE, 120-frame blocks off/shadow/live/live/shadow/off, fixed 30Hz logic; keep camera and player still");
}
static void fps_interp_bench_report(void){
    char line[512];
    const FPSLogicWindow *w=&fps_logic_stats;
    unsigned valid=fps_interp_perf.frames==w->render_calls &&
        w->render_calls==w->opportunities && !fps_interp_perf.fail &&
        !fps_interp_visible_disabled && !fps_interp_camera_applied &&
        !fps_interp_stats.read_fail && !fps_interp_stats.overflow &&
        (fps_interp_bench_mode==FPS_INTERP_BENCH_OFF || fps_interp_stats.frames==w->render_calls) &&
        (fps_interp_bench_mode!=FPS_INTERP_BENCH_LIVE || fps_interp_stats.live_camera>0);
    if(!fps_interp_bench_enabled)return;
    snprintf(line,sizeof(line),"FPS-INTERP-BENCH-WINDOW: epoch=%u block=%u mode=%s valid=%u frames=%u ticks=%u fps=%.3f render_us_per_frame=%.3f camera_hook_us=%.3f body_hook_us=%.3f camera_restore_us=%.3f body_calls=%u applied_camera=%u applied_bodies=%u qpc_fail=%u",
        fps_logic_epoch,fps_interp_bench_block,fps_interp_bench_name(),valid,
        fps_interp_perf.frames,w->ticks,w->ticks?60.0*w->render_calls/w->ticks:0.0,
        fps_interp_perf_us(fps_interp_perf.render),fps_interp_perf_us(fps_interp_perf.camera),
        fps_interp_perf_us(fps_interp_perf.body),fps_interp_perf_us(fps_interp_perf.restore),
        fps_interp_stats.body_calls,fps_interp_stats.live_camera,fps_interp_stats.live_body,fps_interp_perf.fail);
    fps_timing_log(line);
    memset(&fps_interp_perf,0,sizeof(fps_interp_perf));
}
static void fps_interp_bench_next(void){
    unsigned next;
    if(!fps_interp_bench_enabled || fps_interp_camera_applied || fps_interp_active)return;
    ++fps_interp_bench_block;
    next=fps_interp_bench_order[fps_interp_bench_block%(sizeof(fps_interp_bench_order)/sizeof(fps_interp_bench_order[0]))];
    /* Do not reuse stale samples across OFF blocks. Shadow<->live
     * histories already contain native, restored transforms. */
    if(next!=fps_interp_bench_mode && (next==FPS_INTERP_BENCH_OFF || fps_interp_bench_mode==FPS_INTERP_BENCH_OFF)){
        fps_interp_history=0;
        memset(&fps_interp_camera,0,sizeof(fps_interp_camera));
        memset(fps_interp_actors,0,sizeof(fps_interp_actors));
    }
    fps_interp_bench_mode=next;
}
static FPSInterpPose fps_interp_camera_candidate;
static uint32_t fps_interp_translation_delta[3];
static int32_t fps_interp_projection_scale[2];
static int16_t fps_interp_native_transposed[9],fps_interp_native_scaled_basis[9];
static unsigned fps_interp_live_announced;
static unsigned fps_interp_world_mode,fps_interp_world_ready,fps_interp_world_trace_count;
static unsigned fps_interp_affine_camera,fps_bone_continuous_mode,fps_bone_pose_mode,fps_bone_npc_mode;
static unsigned fps_interp_affine_ok,fps_interp_affine_fallback,fps_interp_affine_body_fallback;
static float fps_interp_world_draw[3][16],fps_interp_world_native[3][16],fps_interp_world_projection[16];
static void fps_interp_disable(const char *reason){
    if(!fps_interp_visible_disabled){fps_interp_visible_disabled=1;fps_timing_log(reason);}
}
/* Native camera matrices are not exactly orthonormal. Normalizing only
 * the in-between image drops their scale/shear and creates a 30 Hz
 * alternating distortion in the entire world. Keep the native affine
 * components at the midpoint, with the original rigid guard/fallback
 * for large turns. This is camera-only, opt-in. */
static int fps_interp_affine_mid(const int16_t a[9],const int16_t b[9],int16_t out[9]){
    fps_interp_affine_average(a,b,out);
    return fps_interp_basis_valid(out);
}
static int fps_interp_build_candidate(const FPSInterpPose *a,const FPSInterpPose *b,unsigned phase,unsigned units,FPSInterpPose *out){
    int16_t mid[9];unsigned i;
    int relaxed=units==1u && fps_interp_camera_guard_needed(a->basis,b->basis);
    if(relaxed){
        if(!fps_interp_camera_affine_pair(a->basis,b->basis,mid))return 0;
    }else if(!fps_interp_basis_valid(a->basis)||!fps_interp_basis_valid(b->basis))return 0;
    *out=*b;
    for(i=0;i<3u;++i){
        int64_t d=(int64_t)b->pos[i]-a->pos[i];
        if(d> (int64_t)FPS_INTERP_JUMP*units || d< -(int64_t)FPS_INTERP_JUMP*units)return 0;
        out->pos[i]=(int32_t)((int64_t)a->pos[i]+(phase?d/2:0));
    }
    if(relaxed){
        memcpy(out->basis,phase?mid:a->basis,sizeof(out->basis));
        return 1;
    }
    /* Preserve an unchanged quantized native matrix bit-for-bit. Validate
     * the shortest route in both halves, including potential camera cuts. */
    if(!memcmp(a->basis,b->basis,sizeof(a->basis)))return 1;
    if(!fps_interp_mid_basis(a->basis,b->basis,mid))return 0;
    if(phase && units==1u && fps_interp_affine_camera){
        int16_t affine[9];
        if(fps_interp_affine_mid(a->basis,b->basis,affine)){
            memcpy(mid,affine,sizeof(mid));++fps_interp_affine_ok;
        }else ++fps_interp_affine_fallback;
    }
    memcpy(out->basis,phase?mid:a->basis,sizeof(out->basis));
    return 1;
}
static int fps_interp_peek(const FPSInterpHistory *h,uint32_t key,uint32_t frame,unsigned phase,unsigned units,
    const FPSInterpPose *p,FPSInterpPose *out){
    uint32_t delta;
    if(!h || !h->valid || h->key!=key || h->current.vtable!=p->vtable || h->current.model!=p->model)return 0;
    delta=frame-h->frame;
    if(delta==1u)return fps_interp_build_candidate(&h->current,p,phase,units,out);
    if(delta==0u && h->adjacent && fps_interp_same_transform(&h->current,p) && fps_interp_same_anim(&h->current,p))
        return fps_interp_build_candidate(&h->previous,p,phase,units,out);
    return 0;
}
/* Reconstruct the interpolated actor from the two native camera-relative
 * poses. The native camera source is camera-to-world (setup transposes it);
 * the renderer subtracts the source position before applying that view.
 * Keep the previous endpoint exact. At the midpoint, interpolate C^T*B and
 * C^T*(P-Cpos), then reconstruct with the very same drawn camera. */
static int fps_interp_relative_basis_raw(const int16_t c[9],const int16_t b[9],int16_t out[9],int inverse){
    unsigned i,j,k;
    for(i=0;i<3u;++i)for(j=0;j<3u;++j){
        int64_t v=0;
        for(k=0;k<3u;++k)v+=(int64_t)c[inverse?k*3u+i:i*3u+k]*b[k*3u+j];
        v=(v+(v<0?-2048:2048))/4096;
        if(v<-32768 || v>32767)return 0;
        out[i*3u+j]=(int16_t)v;
    }
    return 1;
}
static int fps_interp_relative_basis(const int16_t c[9],const int16_t b[9],int16_t out[9],int inverse){
    return fps_interp_relative_basis_raw(c,b,out,inverse) && fps_interp_basis_valid(out);
}
/* The animated-body path uses C^T for the camera-relative transform.
 * C is no longer assumed orthogonal in affine mode. Reconstruct with
 * (C^T)^-1 (cofactor matrix / determinant), not C itself. */
static int fps_interp_camera_inv_transpose(const int16_t c[9],double out[9]){
    double m[9],det;
    unsigned i,j;
    if(!fps_interp_basis_valid(c) && !(fps_interp_camera_guard && fps_interp_camera_affine_valid(c)))return 0;
    for(i=0;i<9u;++i)m[i]=c[i]/4096.0;
    for(i=0;i<3u;++i)for(j=0;j<3u;++j){
        unsigned i1=(i+1u)%3u,i2=(i+2u)%3u,j1=(j+1u)%3u,j2=(j+2u)%3u;
        out[i*3u+j]=m[i1*3u+j1]*m[i2*3u+j2]-m[i1*3u+j2]*m[i2*3u+j1];
    }
    det=m[0]*out[0]+m[1]*out[1]+m[2]*out[2];
    if(!(det>0.8 && det<1.2))return 0;
    for(i=0;i<9u;++i)out[i]/=det;
    return 1;
}
static int fps_interp_reconstruct_affine_basis(const double inv[9],const int16_t rel[9],int16_t out[9]){
    int16_t temp[9];unsigned i,j,k;
    for(i=0;i<3u;++i)for(j=0;j<3u;++j){
        double v=0;
        for(k=0;k<3u;++k)v+=inv[i*3u+k]*rel[k*3u+j];
        if(!(v>-32767.0 && v<32767.0))return 0;
        temp[i*3u+j]=(int16_t)(v+(v<0?-0.5:0.5));
    }
    if(!fps_interp_basis_valid(temp))return 0;
    memcpy(out,temp,sizeof(temp));return 1;
}
static const FPSInterpPose *fps_interp_previous_pose(const FPSInterpHistory *h,uint32_t frame){
    if(!h || !h->valid)return NULL;
    if(frame-h->frame==1u)return &h->current;
    if(frame==h->frame && h->adjacent)return &h->previous;
    return NULL;
}
static int fps_interp_relative_candidate(const FPSInterpHistory *h,const FPSInterpPose *body,
    const FPSInterpPose *cam_draw,FPSInterpPose *draw){
    const FPSInterpPose *old=fps_interp_previous_pose(h,fps_interp_frame);
    const FPSInterpPose *c0=&fps_interp_camera.previous,*c1=&fps_interp_camera_before;
    FPSInterpPose result=*draw;int16_t a[9],b[9],m[9];
    double r[3]={0,0,0},inv[9];unsigned i,k;
    int affine=fps_interp_affine_camera;
    if(!fps_interp_phase)return 1; /* exact previous world pose */
    if(!old || !fps_interp_camera.adjacent || fps_interp_camera.frame!=fps_interp_frame)return 0;
    if(affine && !fps_interp_camera_inv_transpose(cam_draw->basis,inv))return 0;
    for(i=0;i<3u;++i){
        for(k=0;k<3u;++k){
            double d0=(double)old->pos[k]-(double)c0->pos[k]*4096.0;
            double d1=(double)body->pos[k]-(double)c1->pos[k]*4096.0;
            r[i]+=((double)c0->basis[k*3u+i]*d0+(double)c1->basis[k*3u+i]*d1)/8192.0;
        }
    }
    for(i=0;i<3u;++i){
        double v=(double)cam_draw->pos[i]*4096.0;
        for(k=0;k<3u;++k)v+=(affine?inv[i*3u+k]:(double)cam_draw->basis[i*3u+k]/4096.0)*r[k];
        /* Bound differences from authenticated ordinary world midpoint.
         * Distant geometry, nonrigid matrices and cuts retain that midpoint. */
        if(!(v>=-2147483647.0 && v<=2147483646.0) ||
           v-(double)draw->pos[i]>524288.0 || v-(double)draw->pos[i]<-524288.0)return 0;
        result.pos[i]=(int32_t)(v+(v<0?-0.5:0.5));
    }
    if(memcmp(c0->basis,c1->basis,sizeof(c0->basis))){
        if(affine && fps_interp_camera_guard_needed(c0->basis,c1->basis)){
            /* These intermediates contain camera scale by construction.
             * The final world actor basis must still pass the original
             * strict rigid guard; otherwise keep its world midpoint. */
            if(!fps_interp_relative_basis_raw(c0->basis,old->basis,a,1) ||
               !fps_interp_relative_basis_raw(c1->basis,body->basis,b,1)){
                ++fps_interp_camera_guard_relative_refused;return 0;
            }
            fps_interp_affine_average(a,b,m);
            if(!fps_interp_reconstruct_affine_basis(inv,m,result.basis)){
                ++fps_interp_camera_guard_relative_refused;return 0;
            }
            ++fps_interp_camera_guard_relative;
            *draw=result;return 1;
        }
        if(!fps_interp_relative_basis(c0->basis,old->basis,a,1) ||
           !fps_interp_relative_basis(c1->basis,body->basis,b,1))return 0;
        if(!memcmp(a,b,sizeof(a)))memcpy(m,a,sizeof(m));
        else if(!fps_interp_mid_basis(a,b,m))return 0;
        if(affine){
            int16_t native_mid[9];
            /* Do not discard the remaining affine components in camera
             * space either. Guard reconstruction independently; a rejected
             * basis leaves the existing rigid relative path available. */
            if(!fps_interp_affine_mid(a,b,native_mid) ||
               !fps_interp_reconstruct_affine_basis(inv,native_mid,result.basis)){
                ++fps_interp_affine_body_fallback;
                if(!fps_interp_relative_basis(cam_draw->basis,m,result.basis,0))return 0;
            }
        }else if(!fps_interp_relative_basis(cam_draw->basis,m,result.basis,0))return 0;
    }
    *draw=result;return 1;
}

/* Native aiming point is in 20.12 world units at player+0xDC0. The aim
 * renderer shifts it by 12 at its single projection call, subtracts camera
 * position and uses the scaled camera basis. Interpolate ONLY that private
 * stack vector, never the player's actual targeting state. */
static FPSAimHistory fps_aim_history;
static unsigned fps_aim_installed,fps_aim_logged[2];
typedef int32_t *(__cdecl *FPSAimShiftCall)(int32_t *,const int32_t *,const int32_t *);
static FPSAimShiftCall const fps_aim_shift_original=(FPSAimShiftCall)(uintptr_t)0x4e7840u;
static void fps_aim_snapshot(uint32_t player,uint32_t frame){
    int32_t point[3];BYTE active;
    if(!fps_aim_installed)return;
    if(!player || !fps_timing_read((uintptr_t)player+0xde4u,&active,1) || !active ||
       !fps_timing_read((uintptr_t)player+0xdc0u,point,sizeof(point))){
        fps_aim_sample(&fps_aim_history,0,frame,NULL);return;
    }
    fps_aim_sample(&fps_aim_history,player,frame,point);
}
static int32_t *__cdecl fps_aim_shift_hook(int32_t *out,const int32_t *point,const int32_t *shift){
    int32_t *result=fps_aim_shift_original(out,point,shift);
    int32_t draw[3];double inv[9];char line[256];
    const FPSInterpPose *a=&fps_interp_camera.previous,*b=&fps_interp_camera_before,*c=&fps_interp_camera_candidate;
    if(GetCurrentThreadId()!=fps_timing_thread || !fps_interp_active || !fps_interp_camera_applied ||
       fps_interp_visible_disabled || !fps_interp_pair_ready || fps_interp_phase>1u ||
       !fps_aim_history.valid || !fps_aim_history.adjacent ||
       fps_aim_history.owner!=fps_fixed_prev.player || fps_aim_history.frame!=fps_interp_frame ||
       !fps_interp_camera.adjacent || fps_interp_camera.frame!=fps_interp_frame ||
       (uintptr_t)point!=(uintptr_t)fps_fixed_prev.player+0xdc0u || !out || !shift || *shift!=12 ||
       result!=out || memcmp(out,fps_aim_history.current,sizeof(draw)) ||
       !fps_interp_camera_inv_transpose(c->basis,inv) ||
       !fps_aim_render_point(&fps_aim_history,fps_interp_phase,a->pos,a->basis,b->pos,b->basis,c->pos,inv,draw))
        return result;
    if(fps_aim_logged[fps_interp_phase]<8u){
        ++fps_aim_logged[fps_interp_phase];
        snprintf(line,sizeof(line),"FPS-AIM: synchronized frame=%lu phase=%u native=%ld,%ld,%ld draw=%ld,%ld,%ld (visual only)",
            (unsigned long)fps_interp_frame,fps_interp_phase,(long)out[0],(long)out[1],(long)out[2],
            (long)draw[0],(long)draw[1],(long)draw[2]);fps_timing_log(line);
    }
    memcpy(out,draw,sizeof(draw));return result;
}
static void fps_aim_install(void){
    static const BYTE ctx[]={0x8d,0x96,0xc0,0x0d,0x00,0x00,0x51,0x8d,0x44,0x24,0x30,0x52,0x50,0xc7,0x44,0x24,0x14,0x0c,0x00,0x00,0x00,0xe8,0xac,0x2e,0x02,0x00,0x83,0xc4,0x0c,0x8d,0x4c,0x24};
    static const BYTE entry[]={0x8b,0x44,0x24,0x0c,0x56,0x57,0x8b,0x08,0x8b,0x44,0x24,0x10,0x8b,0x10,0x8b,0x70,0x04,0x8b,0x78,0x08,0x8b,0x44,0x24,0x0c,0xd3,0xfa,0xd3,0xfe,0xd3,0xff,0x8b,0xc8};
    static const BYTE draw_entry[]={0x83,0xec,0x3c,0x56,0x8b,0xf1,0x8a,0x86,0xe4,0x0d,0x00,0x00,0x84,0xc0,0x0f,0x84,0xc1,0x00,0x00,0x00,0xa1,0xb4,0xf1,0x56,0x00,0x8b,0x0d,0xb8,0xf1,0x56,0x00,0x8b};
    const uintptr_t site=0x4c498fu;
    SYSTEM_INFO si;DWORD old,ignored;uintptr_t page;BYTE patch[5];uint32_t rel;char mode[8];
    if(GetEnvironmentVariableA("SPIDERMAN2K1FIX_AIM_INTERP",mode,sizeof(mode))==3u&&!strcmp(mode,"off")){
        fps_timing_log("FPS-AIM: opt-out; native aim projection retained");return;
    }
    GetSystemInfo(&si);
    if(si.dwPageSize<5u || !fps_timing_sig(0x4c497au,ctx,sizeof(ctx)) ||
       !fps_timing_sig(0x4e7840u,entry,sizeof(entry)) || !fps_timing_sig(0x4c4940u,draw_entry,sizeof(draw_entry)))goto done;
    page=site-site%si.dwPageSize;if(site-page>si.dwPageSize-5u)goto done;
    rel=(uint32_t)((uintptr_t)fps_aim_shift_hook-(site+5u));patch[0]=0xe8;memcpy(patch+1,&rel,4);
    if(!VirtualProtect((void*)page,si.dwPageSize,PAGE_EXECUTE_READWRITE,&old))goto done;
    memcpy((void*)site,patch,5);
    fps_aim_installed=FlushInstructionCache(GetCurrentProcess(),(void*)site,5)!=0;
    if(!fps_aim_installed){memcpy((void*)site,ctx+21,5);FlushInstructionCache(GetCurrentProcess(),(void*)site,5);}
    if(!VirtualProtect((void*)page,si.dwPageSize,old,&ignored))fps_timing_log("FPS-AIM: page protection restore warning");
done:
    fps_timing_log(fps_aim_installed?"FPS-AIM: ACTIVE native reticle projection uses synchronized visual target history":"FPS-AIM: preflight/install refused; native aim projection retained");
}

static const FPSInterpHistory *fps_interp_lookup(uint32_t key){
    unsigned i;for(i=0;i<FPS_INTERP_SLOTS;++i)if(fps_interp_actors[i].valid && fps_interp_actors[i].key==key)return &fps_interp_actors[i];
    return NULL;
}
/* The camera builder stores translation in its base MATRIX and the
 * renderer adds the native shake/offset. Translate that base by the same
 * modular delta so the native offset can be retained during restoration. */
static int fps_interp_apply_camera(const FPSInterpPose *native,const FPSInterpPose *draw){
    BYTE *const p=(BYTE*)(uintptr_t)0x56f1b0u;
    uint32_t base[3];unsigned i;
    if(!fps_timing_read(0x56f1f8u,base,sizeof(base)) ||
       !fps_timing_read(0x654f5cu,&fps_interp_projection_scale[0],4) ||
       !fps_timing_read(0x654f58u,&fps_interp_projection_scale[1],4))return 0;
    for(i=0;i<3u;++i){fps_interp_translation_delta[i]=(uint32_t)draw->pos[i]-(uint32_t)native->pos[i];base[i]+=fps_interp_translation_delta[i];}
    fps_interp_camera_candidate=*draw;fps_interp_camera_applied=1;
    memcpy(p+4,draw->pos,sizeof(draw->pos));memcpy(p+0x34,draw->basis,sizeof(draw->basis));memcpy(p+0x48,base,sizeof(base));
    return 1;
}
static int16_t fps_interp_native_scaled(int16_t v,int32_t scale){
    /* Native IMUL is truncated to 32 bits, SAR 12, then a 16-bit store. */
    uint32_t bits=(uint32_t)((int64_t)v*scale);
    return (int16_t)(bits>>12);
}
static void fps_interp_native_camera_matrices(const int16_t source[9],const int32_t scale[2],int16_t transpose[9],int16_t scaled[9]){
    unsigned i,j;
    for(i=0;i<3u;++i)for(j=0;j<3u;++j){
        int16_t v=source[j*3u+i];transpose[i*3u+j]=v;
        scaled[i*3u+j]=i<2u?fps_interp_native_scaled(v,scale[i]):v;
    }
}
/* The world renderer additionally publishes three float matrices. The
 * preceding trial restored the fixed-point camera but left these matrices
 * at the displayed (delayed) pose until the next render setup. Reconstruct
 * them with the original pure math routines, using private buffers, and
 * verify the displayed reconstruction byte-for-byte before any writes. */
typedef void (__cdecl *FPSWorldConvert)(const void *,float *);
typedef void (__attribute__((thiscall)) *FPSWorldInvert)(float *);
typedef void (__cdecl *FPSWorldMultiply)(float *,const float *,const float *);
static const uintptr_t fps_interp_world_addresses[3]={0x56e738u,0x56e778u,0x56e6f8u};
static int fps_interp_world_preflight(void){
    static const BYTE c[]={0x83,0xec,0x08,0x8b,0x44,0x24,0x10,0x53,0x55,0x56,0x57,0x8b,0x7c,0x24,0x1c,0x8d,0x50,0x2c,0x83,0xc0,0x38,0x8d,0x5f,0x1c,0x89,0x44,0x24,0x10,0x83,0xc7,0x10,0xc7};
    static const BYTE inv[]={0x83,0xec,0x64,0x53,0x56,0x8b,0xf1,0x57,0x8b,0x46,0x08,0x8b,0x4e,0x04,0x8b,0x16,0x50,0x51,0x52,0x8d,0x4c,0x24,0x4c,0xe8,0x74,0x03,0x00,0x00,0x50,0x8d,0x4c,0x24};
    static const BYTE mul[]={0x81,0xec,0x80,0x00,0x00,0x00,0x8b,0x84,0x24,0x88,0x00,0x00,0x00,0x8b,0x8c,0x24,0x8c,0x00,0x00,0x00,0x53,0x56,0xd9,0x40,0x38,0xd8,0x49,0x2c,0xd9,0x40,0x34,0xd8};
    static const BYTE site0[]={0x68,0x38,0xe7,0x56,0x00,0x03,0xc8,0x55,0x89,0x4f,0x4c,0x8b,0x0d,0x38,0x07,0x66,0x00,0x03,0xd1,0x89,0x57,0x50,0xe8,0x75,0xf0,0xf8,0xff};
    static const BYTE site1[]={0xb9,0x78,0xe7,0x56,0x00,0xe8,0xf1,0xed,0xf8,0xff};
    static const BYTE site2[]={0x68,0x70,0xe5,0x56,0x00,0x8d,0x84,0x24,0xa8,0x00,0x00,0x00,0x68,0x78,0xe7,0x56,0x00,0x50,0xe8,0xe3,0x32,0x00,0x00,0x83};
    return fps_timing_sig(0x402400u,c,sizeof(c)) && fps_timing_sig(0x4021d0u,inv,sizeof(inv)) &&
        fps_timing_sig(0x476a00u,mul,sizeof(mul)) && fps_timing_sig(0x473370u,site0,sizeof(site0)) &&
        fps_timing_sig(0x4733d5u,site1,sizeof(site1)) && fps_timing_sig(0x473706u,site2,sizeof(site2));
}
static void fps_interp_world_build(const void *source,float out[3][16]){
    FPSWorldConvert convert=(FPSWorldConvert)(uintptr_t)0x402400u;
    FPSWorldInvert invert=(FPSWorldInvert)(uintptr_t)0x4021d0u;
    FPSWorldMultiply multiply=(FPSWorldMultiply)(uintptr_t)0x476a00u;
    convert(source,out[0]);memcpy(out[1],out[0],sizeof(out[1]));
    invert(out[1]);multiply(out[2],out[1],fps_interp_world_projection);
}
static void fps_interp_world_prepare(void){
    uint32_t source[8],native[8];float observed[16];unsigned i;
    fps_interp_world_ready=0;
    if(!fps_interp_world_mode)return;
    if(!fps_timing_read(0x56f1e4u,source,sizeof(source)) ||
       !fps_timing_read(0x56e570u,fps_interp_world_projection,sizeof(fps_interp_world_projection)))goto refused;
    fps_interp_world_build(source,fps_interp_world_draw);
    for(i=0;i<3u;++i){
        if(!fps_timing_read(fps_interp_world_addresses[i],observed,sizeof(observed)) ||
           memcmp(observed,fps_interp_world_draw[i],sizeof(observed)))goto refused;
    }
    memcpy(native,source,sizeof(native));memcpy(native,fps_interp_camera_before.basis,sizeof(fps_interp_camera_before.basis));
    for(i=0;i<3u;++i)native[5u+i]-=fps_interp_translation_delta[i];
    fps_interp_world_build(native,fps_interp_world_native);
    fps_interp_world_ready=1;++fps_interp_stats.world_verified;
    return;
refused:
    ++fps_interp_stats.world_prepare_refused;
}
static void fps_interp_world_restore(void){
    float observed[16];unsigned i;
    if(!fps_interp_world_ready)return;
    fps_interp_world_ready=0;
    /* Do not roll back a later native write or a changed projection. */
    if(!fps_timing_read(0x56e570u,observed,sizeof(observed)) ||
       memcmp(observed,fps_interp_world_projection,sizeof(observed)))goto refused;
    for(i=0;i<3u;++i){
        if(!fps_timing_read(fps_interp_world_addresses[i],observed,sizeof(observed)) ||
           memcmp(observed,fps_interp_world_draw[i],sizeof(observed)))goto refused;
    }
    for(i=0;i<3u;++i)memcpy((void*)fps_interp_world_addresses[i],fps_interp_world_native[i],sizeof(observed));
    ++fps_interp_stats.world_restored;return;
refused:
    ++fps_interp_stats.world_end_refused;
}
/* Bounded trajectory audit: the native and visible source matrices and
 * actual world-view matrix, plus its translation, on each drawn frame.
 * No intervention in simulation timing. */
static void fps_interp_world_trace(void){
    int32_t base[3],camera_actor_pos[3]={0,0,0};float view[16];char line[768];
    const FPSInterpPose *a=&fps_interp_camera_before,*b=fps_interp_camera_applied?&fps_interp_camera_candidate:a;
    if(!fps_timing_enabled || !fps_interp_world_mode || !fps_interp_active || fps_interp_world_trace_count>=3600u)return;
    if(!fps_timing_read(0x56f1f8u,base,sizeof(base)) ||
       !fps_timing_read(0x56e778u,view,sizeof(view)))return;
    if(fps_fixed_prev.camera)fps_timing_read((uintptr_t)fps_fixed_prev.camera+8u,camera_actor_pos,sizeof(camera_actor_pos));
    ++fps_interp_world_trace_count;
    snprintf(line,sizeof(line),"FPS-WORLD-POSE: epoch=%u frame=%lu phase=%u applied=%u verified=%u tick=%lu actor=%ld,%ld,%ld native=%ld,%ld,%ld draw=%ld,%ld,%ld base=%ld,%ld,%ld nrot=%d,%d,%d,%d,%d,%d,%d,%d,%d drot=%d,%d,%d,%d,%d,%d,%d,%d,%d view=%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g",
        fps_logic_epoch,(unsigned long)fps_interp_frame,fps_interp_phase,fps_interp_camera_applied,fps_interp_world_ready,(unsigned long)fps_fixed_prev.logic.tick,
        (long)camera_actor_pos[0],(long)camera_actor_pos[1],(long)camera_actor_pos[2],
        (long)a->pos[0],(long)a->pos[1],(long)a->pos[2],(long)b->pos[0],(long)b->pos[1],(long)b->pos[2],
        (long)base[0],(long)base[1],(long)base[2],
        a->basis[0],a->basis[1],a->basis[2],a->basis[3],a->basis[4],a->basis[5],a->basis[6],a->basis[7],a->basis[8],
        b->basis[0],b->basis[1],b->basis[2],b->basis[3],b->basis[4],b->basis[5],b->basis[6],b->basis[7],b->basis[8],
        view[0],view[1],view[2],view[4],view[5],view[6],view[8],view[9],view[10],view[12],view[13],view[14]);
    fps_timing_log(line);
}
static void fps_interp_after_setup(void){
    const BYTE *p=(const BYTE*)(uintptr_t)0x56f1b0u;
    int16_t transposed[9],scaled[9];
    if(!fps_interp_camera_applied)return;
    if(!fps_timing_read(0x654f5cu,&fps_interp_projection_scale[0],4)||!fps_timing_read(0x654f58u,&fps_interp_projection_scale[1],4)){
        ++fps_interp_stats.live_mismatch;fps_interp_disable("FPS-INTERP-LIVE: projection scale read failed; disabling trial");
    }
    fps_interp_native_camera_matrices(fps_interp_camera_candidate.basis,fps_interp_projection_scale,transposed,scaled);
    fps_interp_native_camera_matrices(fps_interp_camera_before.basis,fps_interp_projection_scale,fps_interp_native_transposed,fps_interp_native_scaled_basis);
    if(memcmp(p+0x54,transposed,sizeof(transposed))||memcmp(p+0x74,scaled,sizeof(scaled))){
        ++fps_interp_stats.live_mismatch;fps_interp_disable("FPS-INTERP-LIVE: native derived matrix differed from authenticated formula; disabling trial");
    }else if(!fps_interp_visible_disabled)fps_interp_world_prepare();
}
static void fps_interp_restore_camera(void){
    BYTE *const p=(BYTE*)(uintptr_t)0x56f1b0u;
    FPSInterpPose actual;
    uint32_t translation[3];unsigned i;
    if(!fps_interp_camera_applied)return;
    fps_interp_camera_applied=0;
    /* The observed native camera fields did not change anywhere inside
     * the render in build 490. A violation disables subsequent scopes. */
    if(!fps_interp_read_camera(&actual) || !fps_interp_same_transform(&actual,&fps_interp_camera_candidate)){
        ++fps_interp_stats.live_mismatch;
        fps_interp_disable("FPS-INTERP-LIVE: camera source changed during render; restoring native snapshot and disabling trial");
    }
    memcpy(translation,p+0x48,sizeof(translation));
    for(i=0;i<3u;++i)translation[i]-=fps_interp_translation_delta[i];
    /* Preserve calculated native (not delayed) view matrices after the
     * animated-body and other immediate renderer consumers have completed. */
    memcpy(p+4,fps_interp_camera_before.pos,sizeof(actual.pos));memcpy(p+0x34,fps_interp_camera_before.basis,sizeof(actual.basis));
    memcpy(p+0x48,translation,sizeof(translation));memcpy(p+0x54,fps_interp_native_transposed,sizeof(fps_interp_native_transposed));memcpy(p+0x74,fps_interp_native_scaled_basis,sizeof(fps_interp_native_scaled_basis));
    if(!fps_interp_read_camera(&actual)||!fps_interp_same_transform(&actual,&fps_interp_camera_before)){
        ++fps_interp_stats.live_mismatch;fps_interp_disable("FPS-INTERP-LIVE: camera restore verification failed; disabling trial");
    }else{
        ++fps_interp_stats.live_camera_restored;
        if(!fps_interp_visible_disabled)fps_interp_world_restore();
    }
    fps_interp_world_ready=0;
}
static void fps_interp_apply_body(void *actor,const FPSInterpPose *p){
    BYTE *b=(BYTE*)actor;memcpy(b+8,p->pos,sizeof(p->pos));memcpy(b+0x164,p->basis,sizeof(p->basis));
}
static void fps_interp_restore_body(void *actor,const FPSInterpPose *native,const FPSInterpPose *draw,FPSInterpCounts *s){
    FPSInterpPose actual;
    if(!fps_interp_read_body((uintptr_t)actor,&actual)||actual.vtable!=native->vtable||actual.model!=native->model){
        /* Do not dereference an actor that might have been destroyed or
         * replaced while the native call was executing. */
        ++fps_interp_stats.live_mismatch;fps_interp_disable("FPS-INTERP-LIVE: body identity lost during render; disabling trial");return;
    }
    fps_interp_compare(s,draw,&actual);
    if(!fps_interp_same_transform(&actual,draw)||!fps_interp_same_anim(&actual,native)){
        ++fps_interp_stats.live_mismatch;fps_interp_disable("FPS-INTERP-LIVE: body source/animation changed during render; restoring transform and disabling trial");
    }
    fps_interp_apply_body(actor,native);
    if(!fps_interp_read_body((uintptr_t)actor,&actual)||!fps_interp_same_transform(&actual,native)){
        ++fps_interp_stats.live_mismatch;fps_interp_disable("FPS-INTERP-LIVE: body restore verification failed; disabling trial");
    }else ++fps_interp_stats.live_body_restored;
}

/* Private render-pose history, not a game animation/timer patch.
 * Both authenticated native pose paths return consecutive 24-byte matrices
 * (nine Q12 rotation words followed by three translation words).
 * The renderer temporarily swaps two pairs for the player, then restores
 * them. Supply a writable private copy only for the duration of this call. */
#define FPS_BONE_MAX 64u
typedef struct FPSBoneMatrix { int16_t basis[9],pos[3]; } FPSBoneMatrix;
typedef char FPSBoneMatrixSizeCheck[sizeof(FPSBoneMatrix)==24?1:-1];
typedef struct FPSBoneIdentity {
    uint32_t actor,vtable,model,resource,asset,mesh,count,format,clip,cached,cache_ptr,render_count,mesh_count,decode_count;
} FPSBoneIdentity;
typedef struct FPSBoneHistory {
    FPSBoneIdentity id;
    uint32_t frame;
    unsigned valid,adjacent,blend_valid;
    FPSBoneMatrix old[FPS_BONE_MAX],current[FPS_BONE_MAX],mid[FPS_BONE_MAX],draw[FPS_BONE_MAX];
} FPSBoneHistory;
typedef struct FPSBoneStats {
    unsigned calls,unsupported,seed,pairs,repeat,gap,drift,invalid,applied,phase0,phase1,player,changed,root_refused;
    unsigned decoded,cached,player_calls,player_unsupported,ref_identity,ref_remap,ref_table,ref_count,ref_format,ref_read,player_changed;
    unsigned player_seed,player_clip_bridge,player_gap,player_invalid,player_root_refused;
    unsigned player_joint_hold,player_joint_nonrigid,player_joint_ambiguous,player_translation_refused,player_clip_reset,player_cache_reset;
    unsigned player_translation_pairs,player_translation_large,player_translation_hold,player_translation_max;
    unsigned npc_direct,npc_tween,npc_hierarchy,npc_path_refused,npc_count_refused;
    unsigned transition_body,transition_player,transition_phase0,transition_phase1;
    unsigned transition_bones,transition_player_bones;
} FPSBoneStats;
typedef struct FPSBoneScope {
    void *actor;
    FPSInterpHistory *slot;
    unsigned applied,transition;
    const FPSInterpPose *draw_root;
} FPSBoneScope;
static FPSBoneHistory fps_bone_histories[FPS_INTERP_SLOTS];
static FPSBoneStats fps_bone_stats;
static FPSBoneScope fps_bone_scope;
static unsigned fps_bone_installed;
static unsigned fps_pose_rebase,fps_pose_rebase_lines;
typedef void *(__cdecl *FPSBoneCall)(void *);
static FPSBoneCall const fps_bone_original=(FPSBoneCall)(uintptr_t)0x433d60u;
static unsigned fps_bone_npc_probe_lines;
static BYTE fps_bone_npc_probe_seen[256];
/* Authenticate the three original return/storage paths, not just the
 * common call site. The original renderer advances 24 bytes exactly
 * render_count times. LOD entries in the mesh table are not extra poses. */
static int fps_bone_npc_preflight(void){
    static const BYTE raw[]={0xf7,0x44,0xde,0x08,0x00,0x00,0xff,0xff,0x74,0x16,0x57,0xe8,0x89,0xff,0x01,0x00,0x83,0xc4,0x04,0xb8,0x50,0xc2,0x5f,0x00};
    static const BYTE direct[]={0x0f,0xbf,0x87,0x28,0x01,0x00,0x00,0x0f,0xaf,0x44,0x24,0x30,0x5f,0x8d,0x14,0x40,0x8b,0x44,0xde,0x04,0x8d,0x04,0xd0,0x03,0xc6};
    static const BYTE tween[]={0x66,0x8b,0xb0,0x78,0x24,0x6b,0x00,0x68,0x94,0xd2,0x54,0x00,0x83,0xfe,0x1e};
    static const BYTE hierarchy[]={0x8b,0x87,0x34,0x01,0x00,0x00,0x5f,0x5e,0x5d,0x5b,0x83,0xc4,0x1c,0xc3};
    static const BYTE advance[]={0x8b,0x4c,0x24,0x18,0x8b,0x44,0x24,0x24,0x43,0x83,0xc1,0x18,0x3b,0xd8,0x89,0x4c,0x24,0x18,0x0f,0x82,0x92,0xf3,0xff,0xff};
    return fps_timing_sig(0x434267u,raw,sizeof(raw)) && fps_timing_sig(0x434287u,direct,sizeof(direct)) &&
        fps_timing_sig(0x454235u,tween,sizeof(tween)) && fps_timing_sig(0x434259u,hierarchy,sizeof(hierarchy)) &&
        fps_timing_sig(0x475d9du,advance,sizeof(advance));
}
/* The source decoder uses either a frame stride from its header, a
 * verified static TweenBuffer (30 parts), or the actor-owned hierarchy
 * buffer allocated by mesh_count. Read only the render_count prefix,
 * with native return-address verification and clip/frame bounds.
 * Never infer readable storage from the mesh count alone. */
static int fps_bone_npc_storage(void *actor,const FPSBoneIdentity *id,void *native,int16_t frame){
    uint32_t clips,meta[2],owned;
    uint64_t entry,expected;
    if(frame<0 || !fps_timing_read(id->asset,&clips,4) || id->clip>=clips)goto refused;
    entry=(uint64_t)id->asset+4u+8u*id->clip;
    if(entry>0xffffffffu-7u || !fps_timing_read((uintptr_t)entry,meta,sizeof(meta)))goto refused;
    if(id->format==0x2au){
        if((uint32_t)frame>=(meta[1]&0xffffu))goto refused;
        if(meta[1]>>16){
            if(id->render_count>30u || (uintptr_t)native!=0x5fc250u)goto refused;
            ++fps_bone_stats.npc_tween;return 1;
        }
        if(id->decode_count<id->render_count)goto refused;
        expected=(uint64_t)id->asset+meta[0]+(uint64_t)(unsigned)frame*id->decode_count*24u;
        if(expected>0xffffffffu || expected!=(uintptr_t)native ||
           expected+24u*id->render_count>0x100000000ULL)goto refused;
        ++fps_bone_stats.npc_direct;return 1;
    }
    if(id->format==0x2cu && id->decode_count==id->mesh_count &&
       id->mesh_count>=id->render_count && (uint32_t)frame<meta[1] &&
       fps_timing_read((uintptr_t)actor+0x134u,&owned,4) && owned && (uintptr_t)native==owned){
        ++fps_bone_stats.npc_hierarchy;return 1;
    }
refused:
    ++fps_bone_stats.npc_path_refused;return 0;
}

/* Match the renderer's actual resource offset (ESI at the selection site).
 * The native cached allocator at 0x453c7f uses render_count * 24.
 * The decoder at 0x433db5 reads its own count from resource[+0x18]->+8;
 * that is not necessarily the renderer's loop count (+0x38). Never size a
 * decoder copy from the loop count. Reject remaps rather than guess capacity. */
static int fps_bone_read_identity(void *actor,const FPSInterpHistory *slot,
    unsigned cached,uint32_t render_offset,void *native,FPSBoneIdentity *id){
    BYTE data[0x12cu],resource[0x3au];uint16_t clip,render_count;int16_t frame;uint32_t mesh_count,header=0,decode_count=0;
    int npc=fps_bone_npc_mode && (uintptr_t)actor!=fps_fixed_prev.player;
    uintptr_t table;
    memset(id,0,sizeof(*id));
    if(!fps_timing_read((uintptr_t)actor,data,sizeof(data)))goto bad_identity;
    id->actor=(uint32_t)(uintptr_t)actor;memcpy(&id->vtable,data,4);
    if(id->actor!=slot->key || id->vtable!=slot->current.vtable)goto bad_identity;
    id->model=slot->current.model;id->resource=data[0x1f];id->cached=cached;
    /* ESI is the exact resource-table byte displacement already selected by
     * the original renderer, including its player-specific remapping. */
    if(render_offset!=68u*id->resource){++fps_bone_stats.ref_remap;return 0;}
    memcpy(&clip,data+0x12a,2);id->clip=clip;memcpy(&frame,data+0x128,2);
    table=0x6b2440u+render_offset;
    if(!fps_timing_read(table,resource,sizeof(resource)))goto bad_table;
    memcpy(&id->mesh,resource+0x14,4);memcpy(&header,resource+0x18,4);
    memcpy(&id->asset,resource+0x1c,4);
    memcpy(&render_count,resource+0x38,2);
    if(id->mesh<8u || !fps_timing_read(id->mesh-4u,&mesh_count,4))goto bad_table;
    id->render_count=render_count;id->mesh_count=mesh_count;
    if(!render_count || render_count>FPS_BONE_MAX || mesh_count<render_count)goto bad_count;
    if(cached){
        /* Exact native allocated size, no speculative asset reads. */
        id->count=render_count;id->cache_ptr=(uint32_t)(uintptr_t)native;
    }else{
        if(header<8u || id->asset<8u ||
           !fps_timing_read((uintptr_t)header+8u,&decode_count,4) ||
           !fps_timing_read(id->asset-8u,&id->format,4))goto bad_table;
        id->decode_count=decode_count;
        if(id->format!=0x2au && id->format!=0x2cu){++fps_bone_stats.ref_format;return 0;}
        if(npc){
            if(!fps_bone_npc_storage(actor,id,native,frame))goto bad_count;
            id->count=render_count;
        }else{
            if(!decode_count || decode_count>FPS_BONE_MAX ||
               decode_count<mesh_count || (id->format==0x2cu && decode_count!=mesh_count))goto bad_count;
            id->count=decode_count;
        }
    }
    if((uintptr_t)actor==fps_fixed_prev.player && id->count<12u)goto bad_count;
    return 1;
bad_identity: ++fps_bone_stats.ref_identity;return 0;
bad_table: ++fps_bone_stats.ref_table;return 0;
bad_count:
    ++fps_bone_stats.ref_count;
    if(npc){
        ++fps_bone_stats.npc_count_refused;
        if(fps_bone_npc_probe_lines<40u && !fps_bone_npc_probe_seen[id->resource]){
            char line[256];
            ++fps_bone_npc_probe_lines;fps_bone_npc_probe_seen[id->resource]=1;
            snprintf(line,sizeof(line),"FPS-BONE-NPC-REFUSED: resource=%u format=%x cached=%u render=%u mesh=%u decode=%u clip=%u frame=%d native=%08lx",
                id->resource,id->format,cached,id->render_count,id->mesh_count,id->decode_count,id->clip,(int)frame,(unsigned long)(uintptr_t)native);
            fps_timing_log(line);
        }
    }
    return 0;
}
/* Prepare the midpoint once per adjacent pair, and validate both phases
 * together. Do not mix a partial skeletal pose with interpolated roots.
 * Equal matrices remain bit-exact (including native quantization). */
static int fps_bone_midpoint(const FPSBoneMatrix *a,const FPSBoneMatrix *b,FPSBoneMatrix *m,unsigned n,unsigned player){
    unsigned i,j,large_pair=0;
    for(i=0;i<n;++i){
        m[i]=b[i];
        if(memcmp(a[i].basis,b[i].basis,sizeof(a[i].basis))){
            if(!fps_interp_mid_basis(a[i].basis,b[i].basis,m[i].basis)){
                if(!fps_bone_continuous_mode)return 0;
                /* The native endpoints use the same validated slot/layout.
                 * If one basis cannot be safely rotated, retain its earlier
                 * rotation instead of discarding all the other joints. */
                memcpy(m[i].basis,a[i].basis,sizeof(m[i].basis));
                if(player){
                    ++fps_bone_stats.player_joint_hold;
                    if(!fps_interp_basis_valid(a[i].basis)||!fps_interp_basis_valid(b[i].basis))
                        ++fps_bone_stats.player_joint_nonrigid;
                    else ++fps_bone_stats.player_joint_ambiguous;
                }
            }
        }
        if(fps_bone_pose_mode){
            unsigned hold=0;
            /* The native converter 0x4024a0 reads the last three words
             * as signed translations, not Q12 matrix coefficients. For
             * the same validated skeleton on adjacent frames, a convex
             * midpoint of two signed shorts is always representable.
             * The old 512 limit conflated model units with camera units.
             * A delta spanning more than half the signed range can
             * indicate a wrap: keep this joint's earlier translation
             * together rather than corrupting the entire pose. */
            for(j=0;j<3u;++j){
                int d=(int)b[i].pos[j]-a[i].pos[j];
                unsigned mag=(unsigned)(d<0?-d:d);
                if(mag>512u){
                    large_pair=1;
                    if(player)++fps_bone_stats.player_translation_large;
                }
                if(player && mag>fps_bone_stats.player_translation_max)
                    fps_bone_stats.player_translation_max=mag;
                if(mag>32767u)hold=1;
                m[i].pos[j]=(int16_t)((int)a[i].pos[j]+d/2);
            }
            if(hold){
                memcpy(m[i].pos,a[i].pos,sizeof(m[i].pos));
                if(player)++fps_bone_stats.player_translation_hold;
            }
        }else for(j=0;j<3u;++j){
            int d=(int)b[i].pos[j]-a[i].pos[j];
            if(d>512 || d< -512){if(player)++fps_bone_stats.player_translation_refused;return 0;}
            m[i].pos[j]=(int16_t)((int)a[i].pos[j]+d/2);
        }
    }
    if(player && large_pair)++fps_bone_stats.player_translation_pairs;
    return 1;
}
static void fps_bone_seed(FPSBoneHistory *h,const FPSBoneIdentity *id,uint32_t frame,const FPSBoneMatrix *pose){
    h->id=*id;h->frame=frame;h->valid=1;h->adjacent=0;h->blend_valid=0;
    memcpy(h->current,pose,id->count*sizeof(*pose));
}
/* A clip is an animation selector, not a skeleton identity. Bridge a clip
 * transition only on the next simulation frame and only when *every*
 * remaining native topology, storage, resource and format field matches.
 * The selector may never be ignored on a repeated frame. */
static int fps_bone_same_skeleton(const FPSBoneIdentity *a,const FPSBoneIdentity *b){
    FPSBoneIdentity x=*a,y=*b;
    x.clip=y.clip=0;
    return !memcmp(&x,&y,sizeof(x));
}
static int fps_bone_sample(FPSBoneHistory *h,const FPSBoneIdentity *id,uint32_t frame,const FPSBoneMatrix *pose,unsigned player){
    size_t bytes=id->count*sizeof(*pose);
    uint32_t delta=frame-h->frame;
    if(!h->valid || memcmp(&h->id,id,sizeof(*id))){
        if(fps_bone_continuous_mode && h->valid && delta==1u &&
           fps_bone_same_skeleton(&h->id,id)){
            if(player)++fps_bone_stats.player_clip_bridge;
            h->id=*id;
        }else{
            if(player){
                ++fps_bone_stats.player_seed;
                if(h->valid && h->id.clip!=id->clip)++fps_bone_stats.player_clip_reset;
                if(h->valid && h->id.cache_ptr!=id->cache_ptr)++fps_bone_stats.player_cache_reset;
            }
            ++fps_bone_stats.seed;fps_bone_seed(h,id,frame,pose);return 0;
        }
    }
    if(delta==1u){
        ++fps_bone_stats.pairs;
        memcpy(h->old,h->current,bytes);memcpy(h->current,pose,bytes);h->frame=frame;h->adjacent=1;
        h->blend_valid=fps_bone_midpoint(h->old,h->current,h->mid,id->count,player);
    }else if(delta==0u){
        ++fps_bone_stats.repeat;
        if(memcmp(h->current,pose,bytes)){
            ++fps_bone_stats.drift;fps_bone_seed(h,id,frame,pose);return 0;
        }
    }else{
        ++fps_bone_stats.gap;if(player)++fps_bone_stats.player_gap;
        fps_bone_seed(h,id,frame,pose);return 0;
    }
    if(!h->adjacent)return 0;
    if(!h->blend_valid){++fps_bone_stats.invalid;if(player)++fps_bone_stats.player_invalid;return 0;}
    return 1;
}
/* Test P: the native render path combines root and decoded part matrices,
 * with native part translations scaled by 1/16 (0x4755f1..0x47561d).
 * A clip switch may re-express the same physical pose in a rotated /
 * relocated root. Blending root and parts independently is not invariant
 * to this change of coordinates. Compose both endpoints in world space,
 * interpolate each part there, and encode in the *actual* drawn root.
 * The native simulation and the previous presentation remain untouched. */
static int fps_pose_rebase_candidate(const FPSInterpPose *a,const FPSInterpPose *b){
    int64_t dot=0;unsigned i;
    if(a->anim_clip==b->anim_clip)return 0;
    for(i=0;i<9u;++i)dot+=(int64_t)a->basis[i]*b->basis[i];
    /* trace(Ra^T Rb) < 1+2*cos(45deg); also admit a large origin shift.
     * Gate on the change of representation, not a clip or level ID. */
    if(dot<40503782LL)return 1;
    for(i=0;i<3u;++i){
        int64_t d=(int64_t)b->pos[i]-a->pos[i];
        if(d>262144LL || d< -262144LL)return 1;
    }
    return 0;
}
static int fps_pose_rebase_parts(const FPSInterpPose *a,const FPSInterpPose *b,
    const FPSInterpPose *root,const FPSBoneMatrix *old,const FPSBoneMatrix *now,
    FPSBoneMatrix *out,unsigned count){
    double invt[9];unsigned i,j,k;
    if(!count || count>FPS_BONE_MAX || ((a->render_flags|b->render_flags)&2u) ||
       !fps_interp_basis_valid(a->basis) || !fps_interp_basis_valid(b->basis) ||
       !fps_interp_basis_valid(root->basis) ||
       !fps_interp_camera_inv_transpose(root->basis,invt))return 0;
    for(i=0;i<count;++i){
        int16_t wa[9],wb[9],mid[9],rot[9];
        double d[3];
        if(!fps_interp_relative_basis(a->basis,old[i].basis,wa,0) ||
           !fps_interp_relative_basis(b->basis,now[i].basis,wb,0))return 0;
        if(!memcmp(wa,wb,sizeof(wa)))memcpy(mid,wa,sizeof(mid));
        else if(!fps_interp_mid_basis(wa,wb,mid))return 0;
        /* invt is (R^T)^-1; its transpose is R^-1. */
        for(j=0;j<3u;++j)for(k=0;k<3u;++k){
            double v=0;unsigned l;
            for(l=0;l<3u;++l)v+=invt[l*3u+j]*mid[l*3u+k];
            if(!(v>=-32767.0 && v<=32767.0))return 0;
            rot[j*3u+k]=(int16_t)(v+(v<0?-0.5:0.5));
        }
        if(!fps_interp_basis_valid(rot))return 0;
        memcpy(out[i].basis,rot,sizeof(rot));
        /* Convert 20.12 root positions to native part units (16/world).
         * Subtract the actual rendered origin, not a theoretical midpoint. */
        for(j=0;j<3u;++j){
            d[j]=((double)a->pos[j]+b->pos[j]-2.0*root->pos[j])/512.0;
            for(k=0;k<3u;++k)
                d[j]+=((double)a->basis[j*3u+k]*old[i].pos[k]+
                       (double)b->basis[j*3u+k]*now[i].pos[k])/8192.0;
        }
        for(j=0;j<3u;++j){
            double v=0;
            for(k=0;k<3u;++k)v+=invt[k*3u+j]*d[k];
            if(!(v>=-32767.0 && v<=32767.0))return 0;
            out[i].pos[j]=(int16_t)(v+(v<0?-0.5:0.5));
        }
    }
    return 1;
}
/* Verify one rooted, acyclic, in-range parent table. A self-parent is
 * the native hierarchy root; absence of a verified tree is not an error. */
static int fps_joint_audit_tree(const uint16_t *parent,unsigned n){
    unsigned i,k,p,roots=0;
    if(!n || n>FPS_BONE_MAX)return 0;
    for(i=0;i<n;++i){
        if(parent[i]>=n)return 0;
        if(parent[i]==i)++roots;
    }
    if(roots!=1u)return 0;
    for(i=0;i<n;++i){
        p=i;
        for(k=0;k<n && parent[p]!=p;++k)p=parent[p];
        if(k==n)return 0;
    }
    return 1;
}
/* R5: repair only the submitted phase-1 positions. The HIER chunk is
 * independent of the animation format (including cached matrices). Its
 * loader stores the payload at resource+0x20, and the decoder reads u16
 * parent indices. Require its exact header, length and rooted tree.
 * If absent, learn only unambiguous rigid attachments from native poses.
 * This experiment is player-only; no level/clip/part IDs are hardcoded. */
static unsigned fps_joint_coherence,fps_joint_hier_supported;
typedef struct FPSJointCoherence {
    FPSBoneIdentity id;
    FPSBoneMatrix ref[FPS_BONE_MAX];
    uint64_t candidates[FPS_BONE_MAX];
    uint16_t parent[FPS_BONE_MAX];
    uint32_t last_frame;
    unsigned valid,source,observations,ready,edges,applied,changed,refused,logs;
} FPSJointCoherence;
static FPSJointCoherence fps_joint_coh;
static int fps_joint_native_tree(const FPSBoneIdentity *id,uint32_t render_offset,uint16_t *parent){
    uint32_t ptr,header[2];
    if(!fps_joint_hier_supported || !id->count || id->count>FPS_BONE_MAX ||
       id->count!=id->render_count || id->resource>255u || render_offset!=68u*id->resource)return 0;
    return fps_timing_read(0x6b2460u+render_offset,&ptr,4) && ptr>=8u &&
        fps_timing_read(ptr-8u,header,sizeof(header)) && header[0]==0x52454948u &&
        header[1]==2u*id->count &&
        fps_timing_read(ptr,parent,id->count*sizeof(*parent)) &&
        fps_joint_audit_tree(parent,id->count);
}
static double fps_joint_norm2(const double v[3]){
    return v[0]*v[0]+v[1]*v[1]+v[2]*v[2];
}
static void fps_joint_local(const FPSBoneMatrix *p,const FPSBoneMatrix *c,double out[3]){
    unsigned i,k;
    for(i=0;i<3u;++i){
        out[i]=0;
        for(k=0;k<3u;++k)out[i]+=(double)p->basis[k*3u+i]*((int)c->pos[k]-p->pos[k])/4096.0;
    }
}
static int fps_joint_close(const double a[3],const double b[3],double ratio){
    double v[3],lim=fps_joint_norm2(a)*ratio*ratio;
    unsigned i;
    if(lim<64.0)lim=64.0; /* native fixed-point rounding: 8 part units */
    for(i=0;i<3u;++i)v[i]=a[i]-b[i];
    return fps_joint_norm2(v)<=lim;
}
/* A forest is allowed: uncertain or animated attachments are roots. */
static int fps_joint_forest(const uint16_t *parent,unsigned n){
    unsigned i,k,p;
    if(!n || n>FPS_BONE_MAX)return 0;
    for(i=0;i<n;++i)if(parent[i]>=n)return 0;
    for(i=0;i<n;++i){
        p=i;
        for(k=0;k<n && parent[p]!=p;++k)p=parent[p];
        if(k==n)return 0;
    }
    return 1;
}
static void fps_joint_coh_report_tree(FPSJointCoherence *s){
    char line[512];unsigned i;int used;
    if(s->logs>=12u)return;
    ++s->logs;
    used=snprintf(line,sizeof(line),"FPS-JOINT-COHERENCE: source=%s count=%u observations=%u edges=%u parents=",
        s->source==1u?"HIER":"inferred",s->id.count,s->observations,s->edges);
    if(used<0 || (size_t)used>=sizeof(line))return;
    for(i=0;i<s->id.count;++i){
        int add=snprintf(line+used,sizeof(line)-(size_t)used,"%s%u",i?",":"",(unsigned)s->parent[i]);
        if(add<0 || (size_t)add>=sizeof(line)-(size_t)used)return;
        used+=add;
    }
    fps_timing_log(line);
}
static void fps_joint_coh_seed(FPSJointCoherence *s,const FPSBoneIdentity *id,uint32_t render_offset,
    const FPSBoneMatrix *ref,uint32_t frame){
    uint16_t tree[FPS_BONE_MAX];unsigned c,p;
    memset(s,0,sizeof(*s));s->id=*id;s->valid=1;s->last_frame=frame-1u;
    memcpy(s->ref,ref,id->count*sizeof(*ref));
    s->source=fps_joint_native_tree(id,render_offset,tree)?1u:2u;
    if(s->source==1u){
        /* An authenticated native hierarchy stays valid even for animated
         * local translations. Vet the actual endpoints in the repair,
         * rather than deleting an authoritative link on a moving joint. */
        memcpy(s->parent,tree,id->count*sizeof(*tree));
        s->edges=id->count-1u;s->ready=1;fps_joint_coh_report_tree(s);return;
    }
    for(c=0;c<id->count;++c){
        s->parent[c]=(uint16_t)c;
        for(p=0;p<id->count;++p){
            double v[3];
            if(p==c || !fps_interp_basis_valid(ref[p].basis))continue;
            fps_joint_local(&ref[p],&ref[c],v);
            /* A coincident origin cannot identify a parent reliably. */
            if(fps_joint_norm2(v)>=256.0)s->candidates[c]|=UINT64_C(1)<<p;
        }
    }
}
/* Eliminate candidates contradicted by either native endpoint. Do not
 * learn from the submitted/interpolated pose. After the warm-up retain
 * only unique links, keep vetting them, and permanently drop a link if
 * later native evidence contradicts it. Never guess a cyclic graph. */
static void fps_joint_coh_observe(FPSJointCoherence *s,const FPSBoneIdentity *id,uint32_t render_offset,
    const FPSBoneMatrix *old,const FPSBoneMatrix *now,uint32_t frame){
    unsigned c,p,edges=0,threshold,was_ready,old_edges;
    uint16_t tree[FPS_BONE_MAX];
    if(!s->valid || !fps_bone_same_skeleton(&s->id,id)){
        s->valid=s->ready=0;
        for(p=0;p<id->count;++p)if(!fps_interp_basis_valid(old[p].basis))return;
        fps_joint_coh_seed(s,id,render_offset,old,frame);
    }
    if(s->last_frame==frame)return;
    s->last_frame=frame;
    if(!memcmp(old,now,id->count*sizeof(*old)))return;
    if(s->source==2u){
        for(p=0;p<id->count;++p)if(!fps_interp_basis_valid(old[p].basis) || !fps_interp_basis_valid(now[p].basis))return;
    }
    if(s->observations<UINT32_MAX)++s->observations;
    if(s->source==1u)return;
    threshold=60u;
    for(c=0;c<id->count;++c){
        uint64_t bits=s->candidates[c];
        for(p=0;p<id->count;++p)if(bits&(UINT64_C(1)<<p)){
            double ref[3],a[3],b[3];
            if(!fps_interp_basis_valid(old[p].basis) || !fps_interp_basis_valid(now[p].basis)){
                /* An unsupported basis is not evidence against topology. */
                continue;
            }
            fps_joint_local(&s->ref[p],&s->ref[c],ref);
            fps_joint_local(&old[p],&old[c],a);
            fps_joint_local(&now[p],&now[c],b);
            if(!fps_joint_close(ref,a,0.045) || !fps_joint_close(ref,b,0.045))
                s->candidates[c]&=~(UINT64_C(1)<<p);
        }
        bits=s->candidates[c];
        tree[c]=(uint16_t)c;
        if(bits && !(bits&(bits-1u))){
            for(p=0;p<id->count;++p)if(bits&(UINT64_C(1)<<p)){tree[c]=(uint16_t)p;++edges;break;}
        }
    }
    if(s->observations<threshold)return;
    was_ready=s->ready;old_edges=s->edges;
    s->ready=edges>=id->count/2u && fps_joint_forest(tree,id->count);
    s->edges=edges;
    if(!s->ready)return;
    memcpy(s->parent,tree,id->count*sizeof(*tree));
    if(!was_ready || old_edges!=edges)fps_joint_coh_report_tree(s);
    /* Once established, no further activation of ambiguous links. */
    for(c=0;c<id->count;++c)
        if(tree[c]==c)s->candidates[c]=0;
}
/* Preserve the native attachment in the actual interpolated parent's
 * basis. Compose positions parent-first; orientations, root, simulation,
 * endpoints and native caches remain untouched. Entire result is committed
 * atomically. For an unstable/unusable edge preserve its baseline relative
 * displacement while inheriting any accepted parent translation. */
static int fps_joint_coh_positions(const uint16_t *parent,unsigned n,
    const FPSBoneMatrix *old,const FPSBoneMatrix *now,FPSBoneMatrix *draw){
    FPSBoneMatrix result[FPS_BONE_MAX];unsigned done[FPS_BONE_MAX]={0},pass,c,k,j,changed=0,total=0;
    if(!fps_joint_forest(parent,n))return -1;
    memcpy(result,draw,n*sizeof(*draw));
    for(pass=0;pass<n && total<n;++pass){
        for(c=0;c<n;++c){
            unsigned p=parent[c];double a[3],b[3],v[3],inv[9];int stable;
            if(done[c] || (p!=c && !done[p]))continue;
            done[c]=1;++total;
            if(p==c)continue;
            stable=fps_interp_basis_valid(old[p].basis) && fps_interp_basis_valid(now[p].basis) &&
                fps_interp_basis_valid(draw[p].basis);
            if(stable){
                fps_joint_local(&old[p],&old[c],a);fps_joint_local(&now[p],&now[c],b);
                stable=fps_joint_close(a,b,0.03) && fps_joint_norm2(a)>=256.0 &&
                    fps_interp_camera_inv_transpose(draw[p].basis,inv);
            }
            if(stable)for(j=0;j<3u;++j)v[j]=(a[j]+b[j])*0.5;
            for(j=0;j<3u;++j){
                double pos=result[p].pos[j];
                if(stable){
                    for(k=0;k<3u;++k)pos+=inv[j*3u+k]*v[k];
                }else pos+=(int)draw[c].pos[j]-draw[p].pos[j];
                /* The native part translation is an i16. Reject a result
                 * exceeding the native range or a very large correction. */
                if(!(pos>=-32768.0 && pos<=32767.0) || fabs(pos-draw[c].pos[j])>4096.0)return -1;
                result[c].pos[j]=(int16_t)(int32_t)(pos+(pos<0?-0.5:0.5));
            }
            if(memcmp(result[c].pos,draw[c].pos,sizeof(result[c].pos)))++changed;
        }
    }
    if(total!=n)return -1;
    memcpy(draw,result,n*sizeof(*draw));
    return (int)changed;
}
static void fps_joint_coh_apply(const FPSBoneIdentity *id,uint32_t render_offset,FPSBoneHistory *h){
    FPSJointCoherence *s=&fps_joint_coh;int changed;
    if(!fps_joint_coherence || !fps_interp_phase)return;
    fps_joint_coh_observe(s,id,render_offset,h->old,h->current,fps_interp_frame);
    if(!s->ready)return;
    /* Identical native poses need no adjustment, except when the existing
     * root-rebase midpoint has itself changed the part matrices. */
    if(!memcmp(h->old,h->current,id->count*sizeof(*h->old)) &&
       !memcmp(h->current,h->draw,id->count*sizeof(*h->draw)))return;
    changed=fps_joint_coh_positions(s->parent,id->count,h->old,h->current,h->draw);
    if(changed<0){++s->refused;return;}
    ++s->applied;s->changed+=(unsigned)changed;
}
static void fps_joint_coh_enable(void){
    char mode[4];
    static const BYTE loader[]={0x3d,0x48,0x49,0x45,0x52,0x75,0x6e,0x89,0xb5,0x60,0x24,0x6b,0x00};
    fps_joint_coherence=GetEnvironmentVariableA("SPIDERMAN2K1FIX_JOINT_COHERENCE",mode,sizeof(mode))==1u && mode[0]=='1';
    if(!fps_joint_coherence)return;
    fps_joint_hier_supported=fps_timing_sig(0x4ca43bu,loader,sizeof(loader));
    fps_timing_log("FPS-JOINT-COHERENCE: ACTIVE R5 player phase1 positions only; verified HIER or native-pose inference; no clip/part overrides");
}

static int fps_joint_audit_parents(const FPSBoneIdentity *id,uint32_t render_offset,
    uint16_t parent[FPS_BONE_MAX]){
    uint32_t ptr;
    if(fps_joint_native_tree(id,render_offset,parent))return 1;
    if(!fps_joint_audit.parent_supported || id->cached || id->format!=0x2cu ||
       id->count!=id->mesh_count || id->count!=id->decode_count ||
       !id->count || id->count>FPS_BONE_MAX || id->resource>255u ||
       render_offset!=68u*id->resource)return 0;
    return fps_timing_read(0x6b2460u+render_offset,&ptr,4) && ptr &&
        fps_timing_read(ptr,parent,id->count*sizeof(*parent)) &&
        fps_joint_audit_tree(parent,id->count);
}
static char *fps_joint_audit_hex(char *out,const void *data,size_t bytes){
    static const char digits[]="0123456789abcdef";
    const unsigned char *p=(const unsigned char*)data;
    while(bytes--){
        unsigned v=*p++;
        *out++=digits[v>>4];*out++=digits[v&15u];
    }
    *out=0;
    return out;
}
static void fps_joint_audit_record(const FPSBoneIdentity *id,uint32_t render_offset,
    const FPSBoneHistory *h,const FPSBoneMatrix *submitted,unsigned rebased){
    uint16_t parent[FPS_BONE_MAX];
    unsigned tree;
    size_t bytes,need;
    char *start,*out;
    int len;
    if(!fps_joint_audit.enabled || !fps_pose_audit.active || !fps_interp_phase ||
       fps_joint_audit.lines>=FPS_JOINT_AUDIT_LIMIT ||
       fps_joint_audit.pending>=FPS_JOINT_AUDIT_BATCH ||
       !id->count || id->count>FPS_BONE_MAX)return;
    bytes=id->count*sizeof(*submitted);
    tree=fps_joint_audit_parents(id,render_offset,parent);
    /* Worst-case budget includes three matrices, table, bounded metadata,
     * separators, terminator and previous line separator. */
    need=6u*bytes+4u*id->count+512u;
    if(need>FPS_JOINT_AUDIT_LINE || sizeof(fps_joint_audit.buffer)-fps_joint_audit.used<need)return;
    start=fps_joint_audit.buffer+fps_joint_audit.used;
    out=start;
    if(fps_joint_audit.used)*out++='\n';
    len=snprintf(out,256u,
        "FPS-JOINT-SAMPLE: epoch=%u seq=%u sim=%lu tick=%lu clip=%u frame=%u format=%x cached=%u resource=%u count=%u render_count=%u rebase=%u parents=",
        fps_logic_epoch,fps_pose_audit.lines,(unsigned long)fps_pose_audit.frame,
        (unsigned long)fps_pose_audit.tick,fps_pose_audit.pre.anim_clip,fps_pose_audit.pre.anim_frame,
        (unsigned)id->format,(unsigned)id->cached,(unsigned)id->resource,(unsigned)id->count,
        (unsigned)id->render_count,rebased);
    if(len<=0 || len>=256){*start=0;return;}
    out+=(unsigned)len;
    if(tree)out=fps_joint_audit_hex(out,parent,id->count*sizeof(*parent));
    else {*out++='-';*out=0;}
    memcpy(out," old=",5);out+=5;out=fps_joint_audit_hex(out,h->old,bytes);
    memcpy(out," now=",5);out+=5;out=fps_joint_audit_hex(out,h->current,bytes);
    memcpy(out," draw=",6);out+=6;out=fps_joint_audit_hex(out,submitted,bytes);
    fps_joint_audit.used+=(unsigned)(out-start);
    ++fps_joint_audit.pending;++fps_joint_audit.lines;
}
static void *__cdecl fps_bone_hook(void *actor,unsigned flags,uint32_t render_offset){
    unsigned cached=(flags&4u)!=0,player,audit=0,rebased_pose=0;
    void *native;
    FPSBoneIdentity id={0};FPSBoneHistory *h;FPSBoneMatrix pose[FPS_BONE_MAX];size_t bytes;
    const FPSBoneMatrix *draw;
    /* Reproduce exactly the original two-way selection, even outside the
     * active interpolation scope. No native decoder call on cached path. */
    if(cached)memcpy(&native,(BYTE*)actor+0x184u,sizeof(native));
    else native=fps_bone_original(actor);
    if(!fps_bone_scope.slot || fps_bone_scope.actor!=actor || GetCurrentThreadId()!=fps_timing_thread)return native;
    ++fps_bone_stats.calls;
    if(cached)++fps_bone_stats.cached;else ++fps_bone_stats.decoded;
    player=(uintptr_t)actor==fps_fixed_prev.player;
    if(player)++fps_bone_stats.player_calls;
    h=&fps_bone_histories[fps_bone_scope.slot-fps_interp_actors];
    if(!native){++fps_bone_stats.ref_read;goto refused;}
    if(!fps_bone_read_identity(actor,fps_bone_scope.slot,cached,render_offset,native,&id))goto refused;
    if(!fps_timing_read((uintptr_t)native,pose,id.count*sizeof(*pose))){
        ++fps_bone_stats.ref_read;goto refused;
    }
    audit=fps_pose_audit.active && player && !fps_pose_audit.bones;
    if(audit){
        fps_pose_audit.bones=1;fps_pose_audit.count=id.count;
        fps_pose_audit.native_hash=fps_pose_audit.draw_hash=fps_pose_audit_hash(pose,id.count*sizeof(*pose));
    }
    if(fps_bone_scope.transition){
        /* Root was deliberately left native before the renderer entered.
         * Do not substitute old/mid bones, even if the topology matches.
         * Rebase on the native pose so the next adjacent same-clip frame
         * can immediately resume normal interpolation. */
        fps_bone_seed(h,&id,fps_interp_frame,pose);
        ++fps_bone_stats.transition_bones;
        if(player)++fps_bone_stats.transition_player_bones;
        return native;
    }
    if(!fps_bone_sample(h,&id,fps_interp_frame,pose,player))return native;
    if(!fps_bone_scope.applied){++fps_bone_stats.root_refused;if(player)++fps_bone_stats.player_root_refused;return native;}
    bytes=id.count*sizeof(*pose);
    draw=fps_interp_phase?h->mid:h->old;
    if(fps_pose_rebase && fps_interp_phase && fps_bone_scope.draw_root &&
       fps_bone_scope.slot->adjacent && fps_bone_scope.slot->frame==fps_interp_frame &&
       fps_pose_rebase_candidate(&fps_bone_scope.slot->previous,&fps_bone_scope.slot->current)){
        const FPSInterpPose *a=&fps_bone_scope.slot->previous,*b=&fps_bone_scope.slot->current;
        /* Work on the stack, then commit the complete part array or none.
         * Keep the previously accepted midpoint on an unsupported pose. */
        FPSBoneMatrix rebased[FPS_BONE_MAX];
        int ok=fps_pose_rebase_parts(a,b,fps_bone_scope.draw_root,h->old,h->current,rebased,id.count);
        if(ok){memcpy(h->draw,rebased,bytes);draw=h->draw;rebased_pose=1;}
        if(fps_pose_rebase_lines<80u){
            char line[256];
            ++fps_pose_rebase_lines;
            snprintf(line,sizeof(line),"FPS-POSE-REBASE: sim=%lu player=%u clip=%u->%u count=%u applied=%d flags=%x->%x",
                (unsigned long)fps_interp_frame,player,(unsigned)a->anim_clip,(unsigned)b->anim_clip,
                (unsigned)id.count,ok,(unsigned)a->render_flags,(unsigned)b->render_flags);
            fps_timing_log(line);
        }
    }
    if(draw!=h->draw)memcpy(h->draw,draw,bytes); /* native renderer may temporarily swap entries */
    if(player && fps_joint_coherence && fps_interp_phase){
        fps_joint_coh_apply(&id,render_offset,h);draw=h->draw;
    }
    if(audit){
        fps_pose_audit.bones=2;fps_pose_audit.draw_hash=fps_pose_audit_hash(draw,bytes);
        fps_joint_audit_record(&id,render_offset,h,h->draw,rebased_pose);
    }
    ++fps_bone_stats.applied;
    if(fps_interp_phase)++fps_bone_stats.phase1;else ++fps_bone_stats.phase0;
    if(player)++fps_bone_stats.player;
    if(memcmp(draw,pose,bytes)){++fps_bone_stats.changed;if(player)++fps_bone_stats.player_changed;}
    return h->draw;
refused:
    ++fps_bone_stats.unsupported;
    if(player && ++fps_bone_stats.player_unsupported==1u){
        char line[256];
        snprintf(line,sizeof(line),"FPS-BONE-PLAYER-REFUSED: cached=%u resource=%u renderer_offset=%u format=%u render_count=%u mesh_count=%u decode_count=%u native_present=%u",
            cached,id.resource,render_offset,id.format,id.render_count,id.mesh_count,id.decode_count,native!=NULL);
        fps_timing_log(line);
    }
    h->valid=0;return native;
}
static void fps_bone_reset(void){
    if(!fps_bone_installed)return;
    memset(fps_bone_histories,0,sizeof(fps_bone_histories));
    memset(&fps_joint_coh,0,sizeof(fps_joint_coh));
    memset(&fps_bone_stats,0,sizeof(fps_bone_stats));
}
static void fps_bone_report(void){
    char line[768];const FPSBoneStats *w=&fps_bone_stats;
    if(!fps_bone_installed)return;
    if(fps_joint_coherence){
        snprintf(line,sizeof(line),"FPS-JOINT-COHERENCE-WINDOW: source=%u observations=%u ready=%u edges=%u applied=%u changed_parts=%u refused=%u",
            fps_joint_coh.source,fps_joint_coh.observations,fps_joint_coh.ready,fps_joint_coh.edges,fps_joint_coh.applied,fps_joint_coh.changed,fps_joint_coh.refused);
        fps_timing_log(line);
    }
    snprintf(line,sizeof(line),"FPS-BONE-WINDOW: epoch=%u calls=%u unsupported=%u seed=%u pairs=%u repeat=%u gap=%u drift=%u invalid=%u applied=%u phase0=%u phase1=%u player=%u changed=%u root_refused=%u",
        fps_logic_epoch,w->calls,w->unsupported,w->seed,w->pairs,w->repeat,w->gap,w->drift,w->invalid,w->applied,w->phase0,w->phase1,w->player,w->changed,w->root_refused);
    fps_timing_log(line);
    snprintf(line,sizeof(line),"FPS-BONE-PATHS: decoded=%u cached=%u player_calls=%u player_unsupported=%u player_changed=%u ref_identity=%u ref_remap=%u ref_table=%u ref_count=%u ref_format=%u ref_read=%u",
        w->decoded,w->cached,w->player_calls,w->player_unsupported,w->player_changed,w->ref_identity,w->ref_remap,w->ref_table,w->ref_count,w->ref_format,w->ref_read);
    fps_timing_log(line);
    if(fps_bone_continuous_mode){
        snprintf(line,sizeof(line),"FPS-BONE-CONTINUITY: epoch=%u player_seed=%u clip_bridged=%u clip_reset=%u cache_reset=%u gap=%u invalid=%u root_refused=%u joint_hold=%u nonrigid=%u ambiguous=%u translation_refused=%u",
            fps_logic_epoch,w->player_seed,w->player_clip_bridge,w->player_clip_reset,w->player_cache_reset,
            w->player_gap,w->player_invalid,w->player_root_refused,w->player_joint_hold,
            w->player_joint_nonrigid,w->player_joint_ambiguous,w->player_translation_refused);
        fps_timing_log(line);
    }
    if(fps_bone_pose_mode){
        snprintf(line,sizeof(line),"FPS-BONE-TRANSLATION: epoch=%u large_pairs=%u large_axes=%u held_joints=%u max_native_delta=%u",
            fps_logic_epoch,w->player_translation_pairs,w->player_translation_large,w->player_translation_hold,w->player_translation_max);
        fps_timing_log(line);
    }
    if(fps_anim_transition_guard){
        snprintf(line,sizeof(line),"FPS-ANIM-TRANSITION-WINDOW: epoch=%u bodies=%u player=%u phase0=%u phase1=%u native_bones=%u player_native_bones=%u",
            fps_logic_epoch,w->transition_body,w->transition_player,w->transition_phase0,w->transition_phase1,
            w->transition_bones,w->transition_player_bones);
        fps_timing_log(line);
    }
    if(fps_bone_npc_mode){
        snprintf(line,sizeof(line),"FPS-BONE-NPC-WINDOW: epoch=%u direct=%u tween=%u hierarchy=%u path_refused=%u count_refused=%u",
            fps_logic_epoch,w->npc_direct,w->npc_tween,w->npc_hierarchy,w->npc_path_refused,w->npc_count_refused);
        fps_timing_log(line);
    }
    memset(&fps_bone_stats,0,sizeof(fps_bone_stats));
}
static int fps_bone_install(void){
    static const BYTE ctx[]={0x74,0x0c,0x8b,0x9d,0x84,0x01,0x00,0x00,0x89,0x5c,0x24,0x18,0xeb,0x0f,0x55,0xe8,0xef,0xec,0xfb,0xff,0x83,0xc4,0x04,0x89,0x44,0x24,0x18,0x8b,0xd8};
    static const BYTE entry[]={0x83,0xec,0x1c,0x53,0x55,0x56,0x57,0x8b,0x7c,0x24,0x30,0x68,0x54,0x9e,0x54,0x00,0x85,0xff,0x0f,0x95,0xc0,0x50,0xe8,0x35,0xd8,0xfc,0xff,0x33,0xc0,0x68,0x38,0x9e};
    /* Keep the native render-count store at 0x475059. Replace both branches
     * at their common selection site: push esi (resource offset), ebx
     * (flags), ebp (actor), call cdecl, unwind, store pointer, mov ebx,eax.
     * ESI/EBP/EDI are callee-saved. The following original instructions
     * overwrite EAX/ECX/EDX and do not consume incoming EFLAGS. */
    static const BYTE bytes[]={0x56,0x53,0x55,0xe8,0,0,0,0,0x83,0xc4,0x0c,0x89,0x44,0x24,0x18,0x8b,0xd8};
    const uintptr_t site=0x47505du;
    SYSTEM_INFO si;DWORD protect,ignored;uintptr_t page;BYTE patch[sizeof(ctx)];uint32_t rel;
    int ok;
    if(!fps_timing_sig(site,ctx,sizeof(ctx)) || !fps_timing_sig(0x433d60u,entry,sizeof(entry)))return 0;
    GetSystemInfo(&si);if(si.dwPageSize<sizeof(patch))return 0;
    page=site-site%si.dwPageSize;if(site-page>si.dwPageSize-sizeof(patch))return 0;
    rel=(uint32_t)((uintptr_t)fps_bone_hook-(site+8u));
    memset(patch,0x90,sizeof(patch));memcpy(patch,bytes,sizeof(bytes));memcpy(patch+4,&rel,4);
    if(!VirtualProtect((void*)page,si.dwPageSize,PAGE_EXECUTE_READWRITE,&protect))return 0;
    memcpy((void*)site,patch,sizeof(patch));ok=FlushInstructionCache(GetCurrentProcess(),(void*)site,sizeof(patch))!=0;
    if(!ok){memcpy((void*)site,ctx,sizeof(ctx));FlushInstructionCache(GetCurrentProcess(),(void*)site,sizeof(ctx));}
    if(!VirtualProtect((void*)page,si.dwPageSize,protect,&ignored))fps_timing_log("FPS-BONE: page protection restore warning");
    fps_bone_installed=ok;return ok;
}

static void fps_interp_select_mode(void){
    char mode[16],line[160];DWORD len;
    len=GetEnvironmentVariableA("SPIDERMAN2K1FIX_INTERP_MODE",mode,sizeof(mode));
    if(!len || len>=sizeof(mode)){
        if(fps_timing_enabled)fps_interp_bench_init();
        if(fps_interp_bench_enabled)return;
        strcpy(mode,"relativenpc"); /* validated default at 60 FPS */
    }
    if(!strcmp(mode,"off"))fps_interp_bench_mode=FPS_INTERP_BENCH_OFF;
    else if(!strcmp(mode,"camera"))fps_interp_test_mode=FPS_INTERP_TEST_CAMERA;
    else if(!strcmp(mode,"body"))fps_interp_test_mode=FPS_INTERP_TEST_BODY;
    else if(!strcmp(mode,"bones") || !strcmp(mode,"relative") || !strcmp(mode,"relativeworld") || !strcmp(mode,"relativeaffine") || !strcmp(mode,"relativeanim") || !strcmp(mode,"relativepose") || !strcmp(mode,"relativenpc")){
        if((!strcmp(mode,"relativeworld") || !strcmp(mode,"relativeaffine") || !strcmp(mode,"relativeanim") || !strcmp(mode,"relativepose") || !strcmp(mode,"relativenpc")) && (!fps_interp_visible_armed || !fps_interp_world_preflight())){
            fps_timing_log("FPS-WORLD: preflight refused; native render transforms retained");
            fps_interp_bench_mode=FPS_INTERP_BENCH_OFF;return;
        }
        if(fps_interp_visible_armed && fps_bone_install()){
            fps_interp_test_mode=strcmp(mode,"bones")?FPS_INTERP_TEST_RELATIVE:FPS_INTERP_TEST_BONES;
            fps_bone_pose_mode=!strcmp(mode,"relativepose") || !strcmp(mode,"relativenpc");
            if(!strcmp(mode,"relativenpc")){
                fps_bone_npc_mode=fps_bone_npc_preflight();
                fps_timing_log(fps_bone_npc_mode?"FPS-BONE-NPC: native decoder storage paths authenticated":"FPS-BONE-NPC: decoder preflight refused; relativepose retained");
            }
            fps_bone_continuous_mode=!strcmp(mode,"relativeanim") || fps_bone_pose_mode;
            fps_interp_affine_camera=!strcmp(mode,"relativeaffine") || fps_bone_continuous_mode;
            fps_interp_world_mode=!strcmp(mode,"relativeworld") || fps_interp_affine_camera;
        }
        else {fps_timing_log("FPS-BONE: preflight refused; original live transform trial retained");return;}
    }else if(strcmp(mode,"live")){
        fps_timing_log("FPS-INTERP-MODE: unknown mode; original live transform trial retained");return;
    }
    snprintf(line,sizeof(line),"FPS-INTERP-MODE: fixed=%s; simulation remains 30Hz",mode);
    fps_timing_log(line);
    if(fps_bone_installed &&
       GetEnvironmentVariableA("SPIDERMAN2K1FIX_ANIM_TRANSITION_GUARD",mode,sizeof(mode))==1u && mode[0]=='1'){
        fps_anim_transition_guard=1;
        fps_timing_log("FPS-ANIM-TRANSITION: ACTIVE coherent native body and bones on selector changes; same-clip interpolation unchanged");
    }
    if(fps_bone_pose_mode && fps_bone_installed){
        fps_joint_coh_enable();
        /* Test P validated: enable the guarded world-space midpoint by
         * default on the pose-capable path. Keep =0 as an A/B override. */
        static const BYTE part_scale[]={0x68,0x00,0x00,0x80,0x3d,0x57,0x57,0x57,0x57,
            0x68,0x00,0x00,0x80,0x3d,0x57,0x57,0x57,0x57,0x68,0x00,0x00,0x80,0x3d};
        len=GetEnvironmentVariableA("SPIDERMAN2K1FIX_POSE_REBASE",mode,sizeof(mode));
        if(!len || (len==1u && mode[0]=='1')){
            fps_pose_rebase=!fps_anim_transition_guard && fps_timing_sig(0x475606u,part_scale,sizeof(part_scale));
            fps_timing_log(fps_pose_rebase?
                "FPS-POSE-REBASE: ACTIVE world-space part midpoint across large clip-boundary root changes; render only":
                "FPS-POSE-REBASE: refused (native scale signature or incompatible transition guard)");
        }else fps_timing_log("FPS-POSE-REBASE: disabled by override");
    }
    if(fps_interp_affine_camera &&
       GetEnvironmentVariableA("SPIDERMAN2K1FIX_CAMERA_AFFINE_GUARD",mode,sizeof(mode))==1u && mode[0]=='1'){
        fps_interp_camera_guard=1;
        fps_timing_log("FPS-CAMERA-GUARD: ACTIVE bounded native affine camera pairs; rigid actor/bone validation unchanged");
    }
}
static void fps_interp_reset(void){
    fps_aim_sample(&fps_aim_history,0,0,NULL);
    fps_interp_active=0;fps_interp_pair_ready=0;fps_interp_pair_held=0;fps_interp_world_ready=0;
    fps_interp_affine_ok=fps_interp_affine_fallback=fps_interp_affine_body_fallback=0;
    fps_interp_camera_guard_applied=fps_interp_camera_guard_relative=fps_interp_camera_guard_relative_refused=0;
    if(fps_interp_history)fps_bone_reset();
    if(fps_interp_bench_enabled)memset(&fps_interp_perf,0,sizeof(fps_interp_perf));
    if(fps_interp_camera_applied)fps_interp_disable("FPS-INTERP-LIVE: epoch reset inside render; disabling trial");
    if(!fps_interp_history)return;
    fps_interp_history=0;memset(&fps_interp_camera,0,sizeof(fps_interp_camera));
    memset(fps_interp_actors,0,sizeof(fps_interp_actors));memset(&fps_interp_stats,0,sizeof(fps_interp_stats));
}
static void fps_interp_end(void){
    FPSInterpPose after;
    fps_interp_restore_camera();fps_interp_pair_ready=0;
    if(!fps_interp_active)return;
    fps_interp_active=0;
    if(fps_interp_read_camera(&after))fps_interp_compare(&fps_interp_stats.camera,&fps_interp_camera_before,&after);
    else ++fps_interp_stats.read_fail;
}
static void __cdecl fps_interp_camera_hook(void *camera,void *viewport,void *page){
    FPSFixedSample s={0};
    uint64_t probe=0;
    int profile=fps_interp_bench_in_render && GetCurrentThreadId()==fps_timing_thread;
    if(fps_interp_bench_mode==FPS_INTERP_BENCH_OFF){fps_interp_camera_original(camera,viewport,page);return;}
    if(profile)probe=fps_interp_perf_now();
    if(GetCurrentThreadId()==fps_timing_thread && fps_fixed_rendering && fps_fixed_valid && fps_logic_in_render &&
       fps_timing_fixed60 && fps_logic_eligible){
        if(!fps_interp_active && (uintptr_t)camera==0x56f1b0u && (uintptr_t)viewport==0x54d490u &&
           fps_fixed_sample(&s) && fps_fixed_same(&s,&fps_fixed_prev) && s.logic.frame==fps_fixed_prev.logic.frame){
            if(fps_interp_read_camera(&fps_interp_camera_before)){
                fps_interp_active=1;fps_interp_history=1;fps_interp_frame=s.logic.frame;fps_interp_phase=fps_fixed_clock.credit;
                ++fps_interp_stats.frames;
                fps_interp_sample(&fps_interp_camera,&fps_interp_stats.camera,s.camera,s.logic.frame,fps_interp_phase,1u,&fps_interp_camera_before);
                if(fps_interp_bench_mode==FPS_INTERP_BENCH_LIVE)fps_aim_snapshot(s.player,s.logic.frame);
                else fps_aim_sample(&fps_aim_history,0,0,NULL);
                if(fps_interp_bench_mode==FPS_INTERP_BENCH_LIVE && fps_interp_visible_armed && !fps_interp_visible_disabled){
                    FPSInterpPose camera_draw,player_native,player_draw;
                    if(fps_interp_peek(&fps_interp_camera,s.camera,s.logic.frame,fps_interp_phase,1u,&fps_interp_camera_before,&camera_draw) &&
                       fps_interp_read_body(s.player,&player_native) && player_native.vtable==0x53c464u &&
                       fps_interp_peek(fps_interp_lookup(s.player),s.player,s.logic.frame,fps_interp_phase,4096u,&player_native,&player_draw) &&
                       (fps_interp_test_mode!=FPS_INTERP_TEST_RELATIVE || !fps_interp_pair_held || fps_interp_pair_held_frame!=fps_interp_frame) &&
                        (fps_interp_test_mode==FPS_INTERP_TEST_BODY || fps_interp_apply_camera(&fps_interp_camera_before,&camera_draw))){
                        fps_interp_pair_ready=1;
                        if(fps_interp_camera_applied){
                            ++fps_interp_stats.live_camera;
                            if(fps_interp_camera_guard_needed(fps_interp_camera.previous.basis,fps_interp_camera.current.basis))
                                ++fps_interp_camera_guard_applied;
                        }
                        if(!fps_interp_live_announced){
                            fps_interp_live_announced=1;
                            fps_timing_log(fps_bone_installed?"FPS-INTERP-LIVE: render-only camera/body/bone pose pilot ACTIVE; native animation clocks unchanged":
                                "FPS-INTERP-LIVE: guarded render-transform pilot ACTIVE; bone frames unchanged");
                        }
                    }else{
                        ++fps_interp_stats.live_refused;
                        if(fps_interp_test_mode==FPS_INTERP_TEST_RELATIVE){
                            if(fps_interp_pair_held && fps_interp_pair_held_frame==fps_interp_frame)++fps_interp_stats.relative_hold;
                            fps_interp_pair_held=1;fps_interp_pair_held_frame=fps_interp_frame;
                        }
                    }
                }
            }else ++fps_interp_stats.read_fail;
        }else ++fps_interp_stats.context_refused;
    }
    if(profile)fps_interp_perf_add(&fps_interp_perf.camera,probe);
    fps_interp_camera_original(camera,viewport,page);
    if(profile)probe=fps_interp_perf_now();
    if(fps_interp_camera_applied && GetCurrentThreadId()==fps_timing_thread)fps_interp_after_setup();
    if(GetCurrentThreadId()==fps_timing_thread)fps_interp_world_trace();
    if(profile)fps_interp_perf_add(&fps_interp_perf.camera,probe);
}
static void __cdecl fps_interp_body_hook(void *actor,int flags){
    FPSInterpHistory *h=NULL;
    FPSInterpPose before,after,draw;
    FPSInterpCounts *s=NULL;
    int applied=0,transition=0;
    uint64_t probe=0;
    int profile=fps_interp_bench_in_render && GetCurrentThreadId()==fps_timing_thread;
    if(fps_interp_bench_mode==FPS_INTERP_BENCH_OFF){fps_interp_body_original(actor,flags);return;}
    if(profile)probe=fps_interp_perf_now();
    if(fps_interp_active && GetCurrentThreadId()==fps_timing_thread && actor){
        ++fps_interp_stats.body_calls;
        if((uintptr_t)actor==fps_fixed_prev.player){++fps_interp_stats.player_calls;s=&fps_interp_stats.player;}
        else s=&fps_interp_stats.actors;
        if(!fps_interp_read_body((uintptr_t)actor,&before)){++fps_interp_stats.read_fail;s=NULL;}
        else{
            h=fps_interp_slot((uint32_t)(uintptr_t)actor,fps_interp_frame);
            if(h){
                fps_interp_sample(h,s,(uint32_t)(uintptr_t)actor,fps_interp_frame,fps_interp_phase,4096u,&before);
                transition=fps_anim_transition_native_pair(fps_anim_transition_guard,h->valid,h->adjacent,
                    h->frame,fps_interp_frame,h->previous.anim_clip,h->current.anim_clip);
                if(transition){
                    ++fps_bone_stats.transition_body;
                    if(s==&fps_interp_stats.player){
                        ++fps_bone_stats.transition_player;
                        /* Bounded evidence includes both presentation phases;
                         * no per-joint logging or new decoder calls. */
                        if(fps_anim_transition_lines<96u){
                            char line[256];
                            ++fps_anim_transition_lines;
                            snprintf(line,sizeof(line),"FPS-ANIM-TRANSITION-PLAYER: epoch=%u sim=%lu phase=%u clip=%u->%u frame=%u->%u root_y=%ld->%ld",
                                fps_logic_epoch,(unsigned long)fps_interp_frame,fps_interp_phase,
                                (unsigned)h->previous.anim_clip,(unsigned)h->current.anim_clip,
                                (unsigned)h->previous.anim_frame,(unsigned)h->current.anim_frame,
                                (long)h->previous.pos[1],(long)h->current.pos[1]);
                            fps_timing_log(line);
                        }
                    }
                    if(fps_interp_phase)++fps_bone_stats.transition_phase1;
                    else ++fps_bone_stats.transition_phase0;
                }else if(fps_interp_pair_ready && fps_interp_test_mode!=FPS_INTERP_TEST_CAMERA && !fps_interp_visible_disabled){
                    if(fps_interp_peek(h,(uint32_t)(uintptr_t)actor,fps_interp_frame,fps_interp_phase,4096u,&before,&draw)){
                        if(fps_interp_test_mode==FPS_INTERP_TEST_RELATIVE && fps_interp_camera_applied){
                            FPSInterpPose world=draw;
                            if(fps_interp_relative_candidate(h,&before,&fps_interp_camera_candidate,&draw)){
                                ++fps_interp_stats.relative_applied;
                                if(s==&fps_interp_stats.player)++fps_interp_stats.relative_player;
                                if(!fps_interp_same_transform(&world,&draw)){
                                    ++fps_interp_stats.relative_changed;
                                    if(s==&fps_interp_stats.player)++fps_interp_stats.relative_player_changed;
                                }
                            }else ++fps_interp_stats.relative_refused;
                        }
                        fps_interp_apply_body(actor,&draw);applied=1;++fps_interp_stats.live_body;
                        if(s==&fps_interp_stats.player)++fps_interp_stats.live_player;
                    }else ++fps_interp_stats.live_body_refused;
                }
            }else ++fps_interp_stats.overflow;
        }
    }
    if(profile)fps_interp_perf_add(&fps_interp_perf.body,probe);
    if(fps_pose_audit.active && (uintptr_t)actor==fps_pose_audit.player &&
       GetCurrentThreadId()==fps_timing_thread && !fps_pose_audit.body &&
       fps_interp_read_body((uintptr_t)actor,&fps_pose_audit.draw)){
        fps_pose_audit.body=1;fps_pose_audit.phase=fps_interp_phase;
        fps_pose_audit.root_applied=applied!=0;fps_pose_audit.camera_applied=fps_interp_camera_applied;
    }
    if(fps_bone_installed && h && s && fps_interp_active){
        FPSBoneScope saved=fps_bone_scope;
        fps_bone_scope.actor=actor;fps_bone_scope.slot=h;fps_bone_scope.applied=applied;fps_bone_scope.transition=transition;
        fps_bone_scope.draw_root=applied?&draw:NULL;
        fps_interp_body_original(actor,flags);
        fps_bone_scope=saved;
    }else fps_interp_body_original(actor,flags);
    if(profile)probe=fps_interp_perf_now();
    if(applied)fps_interp_restore_body(actor,&before,&draw,s);
    else if(s){
        if(fps_interp_active && fps_interp_read_body((uintptr_t)actor,&after) && before.vtable==after.vtable && before.model==after.model)
            fps_interp_compare(s,&before,&after);
        else ++fps_interp_stats.read_fail;
    }
    if(profile)fps_interp_perf_add(&fps_interp_perf.body,probe);
}
static void fps_interp_report_one(const char *scope,const FPSInterpCounts *w){
    char line[768];
    snprintf(line,sizeof(line),"FPS-INTERP: epoch=%u scope=%s samples=%u seed=%u pairs=%u repeat=%u drift=%u gap=%u identity=%u pos_move=%u rot_move=%u anim_move=%u large_jump=%u invalid_basis=%u phase0=%u phase1=%u mid_pos=%u mid_rot=%u render_pos_write=%u render_rot_write=%u render_anim_write=%u max_world_delta=%lu",
        fps_logic_epoch,scope,w->samples,w->seed,w->pairs,w->repeat,w->drift,w->gap,w->identity,
        w->pos_move,w->rot_move,w->anim_move,w->large_jump,w->invalid_basis,w->phase0,w->phase1,w->mid_pos,w->mid_rot,
        w->render_pos_write,w->render_rot_write,w->render_anim_write,(unsigned long)w->max_world_delta);
    fps_timing_log(line);
}
static void fps_interp_report(void){
    char line[512];
    if(!fps_interp_installed)return;
    snprintf(line,sizeof(line),"FPS-INTERP-WINDOW: epoch=%u frames=%u body_calls=%u player_calls=%u read_fail=%u overflow=%u context_refused=%u; render transform pilot, compare native snapshots",
        fps_logic_epoch,fps_interp_stats.frames,fps_interp_stats.body_calls,fps_interp_stats.player_calls,
        fps_interp_stats.read_fail,fps_interp_stats.overflow,fps_interp_stats.context_refused);
    fps_timing_log(line);
    snprintf(line,sizeof(line),"FPS-INTERP-LIVE-WINDOW: epoch=%u camera=%u camera_restored=%u bodies=%u bodies_restored=%u player=%u frame_refused=%u body_refused=%u mismatch=%u disabled=%u",
        fps_logic_epoch,fps_interp_stats.live_camera,fps_interp_stats.live_camera_restored,fps_interp_stats.live_body,fps_interp_stats.live_body_restored,
        fps_interp_stats.live_player,fps_interp_stats.live_refused,fps_interp_stats.live_body_refused,fps_interp_stats.live_mismatch,fps_interp_visible_disabled);
    fps_timing_log(line);
    if(fps_interp_test_mode==FPS_INTERP_TEST_RELATIVE){
        snprintf(line,sizeof(line),"FPS-INTERP-RELATIVE-WINDOW: epoch=%u applied=%u player=%u changed=%u player_changed=%u refused=%u held=%u",
            fps_logic_epoch,fps_interp_stats.relative_applied,fps_interp_stats.relative_player,
            fps_interp_stats.relative_changed,fps_interp_stats.relative_player_changed,fps_interp_stats.relative_refused,fps_interp_stats.relative_hold);
        fps_timing_log(line);
    }
    if(fps_interp_world_mode){
        snprintf(line,sizeof(line),"FPS-WORLD-WINDOW: epoch=%u verified=%u prepare_refused=%u restored=%u end_refused=%u trace_count=%u",
            fps_logic_epoch,fps_interp_stats.world_verified,fps_interp_stats.world_prepare_refused,
            fps_interp_stats.world_restored,fps_interp_stats.world_end_refused,fps_interp_world_trace_count);
        fps_timing_log(line);
    }
    if(fps_interp_affine_camera){
        snprintf(line,sizeof(line),"FPS-AFFINE-WINDOW: epoch=%u camera_mid=%u camera_rigid_fallback=%u body_basis_fallback=%u",
            fps_logic_epoch,fps_interp_affine_ok,fps_interp_affine_fallback,fps_interp_affine_body_fallback);
        fps_timing_log(line);
        fps_interp_affine_ok=fps_interp_affine_fallback=fps_interp_affine_body_fallback=0;
    }
    if(fps_interp_camera_guard){
        snprintf(line,sizeof(line),"FPS-CAMERA-GUARD-WINDOW: epoch=%u camera_rescued=%u relative_applied=%u relative_refused=%u",
            fps_logic_epoch,fps_interp_camera_guard_applied,fps_interp_camera_guard_relative,fps_interp_camera_guard_relative_refused);
        fps_timing_log(line);
        fps_interp_camera_guard_applied=fps_interp_camera_guard_relative=fps_interp_camera_guard_relative_refused=0;
    }
    fps_interp_report_one("camera",&fps_interp_stats.camera);
    fps_interp_report_one("player",&fps_interp_stats.player);
    fps_interp_report_one("other_bodies",&fps_interp_stats.actors);
    fps_bone_report();
    memset(&fps_interp_stats,0,sizeof(fps_interp_stats));
}
/* fps_timing_sig uses a 32-byte local buffer. Check every byte of long
 * renderer signatures in bounded chunks (not just the first 32 bytes).
 * Report the exact rejected range, including later chunks. */
static int fps_interp_verify_span(uintptr_t address,const BYTE *bytes,SIZE_T length){
    SIZE_T offset=0;
    while(offset<length){
        SIZE_T count=length-offset;
        if(count>32u)count=32u;
        if(!fps_timing_sig(address+offset,bytes+offset,count)){
            char line[128];
            snprintf(line,sizeof(line),"FPS-INTERP-LIVE: preflight mismatch address=%08lX bytes=%lu",
                (unsigned long)(address+offset),(unsigned long)count);
            fps_timing_log(line);return 0;
        }
        offset+=count;
    }
    return length!=0u;
}
static int fps_interp_install(void){
    static const uintptr_t sites[2]={0x455633u,0x473debu},entries[2]={0x472dc0u,0x474c10u};
    static const BYTE ctx[2][32]={
        {0x56,0x00,0x8b,0x51,0x70,0x52,0x68,0x90,0xd4,0x54,0x00,0x68,0xb0,0xf1,0x56,0x00,0xe8,0x88,0xd7,0x01,0x00,0xa1,0x74,0xd3,0x54,0x00,0x83,0xc4,0x0c,0x85,0xc0,0x74},
        {0x61,0x00,0x66,0x8b,0x96,0x02,0x01,0x00,0x00,0x66,0x89,0x15,0x98,0x4f,0x61,0x00,0xe8,0x20,0x0e,0x00,0x00,0x66,0x8b,0x44,0x24,0x14,0x83,0xc4,0x08,0x66,0x89,0x3d}};
    static const BYTE entry[2][32]={
        {0xa1,0xa4,0xcf,0x65,0x00,0x81,0xec,0xc0,0x00,0x00,0x00,0xa3,0x88,0x0f,0x66,0x00,0x8b,0x0d,0xa8,0x4c,0x6b,0x00,0x3b,0xc1,0x89,0x0d,0xa4,0xcf,0x65,0x00,0x74,0x06},
        {0x81,0xec,0xd4,0x04,0x00,0x00,0x53,0x55,0x8b,0xac,0x24,0xe0,0x04,0x00,0x00,0xa1,0x28,0x00,0x55,0x00,0x56,0x57,0xdb,0x45,0x08,0x8b,0x3d,0x38,0x90,0x6a,0x00,0x33}};
    static const BYTE camera_copy[32]={0x56,0x8b,0xf1,0x68,0xe4,0xf1,0x56,0x00,0x8b,0x46,0x08,0x8b,0x4e,0x0c,0x8b,0x56,0x10,0xc1,0xf8,0x0c,0xa3,0xb4,0xf1,0x56,0x00,0x8d,0x86,0x14,0x02,0x00,0x00,0xc1};
    static const BYTE body_copy[32]={0x56,0x8b,0x74,0x24,0x08,0xf6,0x86,0x2c,0x01,0x00,0x00,0x01,0x75,0x13,0x8d,0x86,0x64,0x01,0x00,0x00,0x8d,0x4e,0x14,0x50,0x51,0xe8,0xc2,0x87,0xff,0xff,0x83,0xc4};
    uintptr_t hooks[2]={(uintptr_t)fps_interp_camera_hook,(uintptr_t)fps_interp_body_hook};
    uintptr_t pages[2];DWORD protection[2],ignored;
    BYTE patches[2][5];SYSTEM_INFO si;unsigned i,opened=0;int ok=0;
    if(fps_interp_attempted)return fps_interp_installed;
    fps_interp_attempted=1;GetSystemInfo(&si);
    if(si.dwPageSize<5u || !fps_timing_sig(0x416a20u,camera_copy,sizeof(camera_copy)) || !fps_timing_sig(0x475f50u,body_copy,sizeof(body_copy)))goto done;
    for(i=0;i<2u;++i){
        uint32_t rel=(uint32_t)(hooks[i]-(sites[i]+5u));
        pages[i]=sites[i]-sites[i]%si.dwPageSize;
        if(sites[i]-pages[i]>si.dwPageSize-5u || !fps_timing_sig(sites[i]-16u,ctx[i],sizeof(ctx[i])) || !fps_timing_sig(entries[i],entry[i],sizeof(entry[i])))goto done;
        patches[i][0]=0xe8;memcpy(patches[i]+1,&rel,4);
    }
    /* These two native sites are far apart on ordinary Win32 pages. */
    if(pages[0]==pages[1])goto done;
    for(i=0;i<2u;++i){if(!VirtualProtect((void*)pages[i],si.dwPageSize,PAGE_EXECUTE_READWRITE,&protection[i]))goto done;++opened;}
    for(i=0;i<2u;++i)memcpy((void*)sites[i],patches[i],5);
    ok=1;
    for(i=0;i<2u;++i)if(!FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5))ok=0;
    if(!ok)for(i=0;i<2u;++i){memcpy((void*)sites[i],ctx[i]+16,5);FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5);}
done:
    while(opened){--opened;if(!VirtualProtect((void*)pages[opened],si.dwPageSize,protection[opened],&ignored))fps_timing_log("FPS-INTERP: page protection restore warning");}
    fps_interp_installed=ok;
    if(ok){
        /* Authenticate the exact native derived-matrix/translation and
         * camera-relative animated-body paths before allowing writes. */
        static const BYTE derive[74]={0x8b,0x6c,0x24,0x10,0x8d,0x57,0x54,0x52,0x55,0xe8,0x66,0xa3,0xff,0xff,0x83,0xc4,0x08,0x8d,0x47,0x74,0xb9,0x03,0x00,0x00,0x00,0x0f,0xbf,0x50,0xe0,0x0f,0xaf,0x15,0x5c,0x4f,0x65,0x00,0xc1,0xfa,0x0c,0x66,0x89,0x10,0x0f,0xbf,0x50,0xe6,0x0f,0xaf,0x15,0x58,0x4f,0x65,0x00,0xc1,0xfa,0x0c,0x66,0x89,0x50,0x06,0x66,0x8b,0x50,0xec,0x66,0x89,0x50,0x0c,0x83,0xc0,0x02,0x49,0x75,0xcf};
        static const BYTE translate[77]={0xa0,0xe8,0x0f,0x66,0x00,0x83,0xc4,0x24,0x3a,0xc3,0x74,0x12,0x8b,0x57,0x04,0x8b,0x47,0x08,0x8b,0x4f,0x0c,0x89,0x57,0x48,0x89,0x47,0x4c,0x89,0x4f,0x50,0x8b,0x15,0x30,0x07,0x66,0x00,0x8b,0x47,0x48,0x8b,0x4f,0x4c,0x03,0xc2,0x8b,0x57,0x50,0x89,0x47,0x48,0xa1,0x34,0x07,0x66,0x00,0x68,0x38,0xe7,0x56,0x00,0x03,0xc8,0x55,0x89,0x4f,0x4c,0x8b,0x0d,0x38,0x07,0x66,0x00,0x03,0xd1,0x89,0x57,0x50};
        static const BYTE relative[67]={0xa1,0x40,0x86,0x62,0x00,0x8b,0x4d,0x08,0xc1,0xf9,0x0c,0x8b,0x50,0x04,0x2b,0xca,0x8b,0x55,0x0c,0x89,0x8c,0x24,0x20,0x01,0x00,0x00,0x8b,0x48,0x08,0xc1,0xfa,0x0c,0x2b,0xd1,0x8b,0x4d,0x10,0x89,0x94,0x24,0x24,0x01,0x00,0x00,0x8b,0x50,0x0c,0xc1,0xf9,0x0c,0x2b,0xca,0x8d,0x94,0x24,0x20,0x01,0x00,0x00,0x52,0x89,0x8c,0x24,0x2c,0x01,0x00,0x00};
        {
            int derive_ok=fps_interp_verify_span(0x47325cu,derive,sizeof(derive));
            int translate_ok=fps_interp_verify_span(0x473339u,translate,sizeof(translate));
            int relative_ok=fps_interp_verify_span(0x474e16u,relative,sizeof(relative));
            char line[160];
            snprintf(line,sizeof(line),"FPS-INTERP-LIVE: preflight derive=%d translate=%d relative=%d",derive_ok,translate_ok,relative_ok);
            fps_timing_log(line);
            fps_interp_visible_armed=derive_ok&&translate_ok&&relative_ok;
        }
        fps_timing_log(fps_interp_visible_armed?"FPS-INTERP-LIVE: derived camera/relative-body paths verified; visible pilot armed":"FPS-INTERP-LIVE: extra preflight refused; shadow only");
        fps_interp_select_mode();
        if(fps_interp_visible_armed && fps_interp_bench_mode!=FPS_INTERP_BENCH_OFF)fps_aim_install();
    }
    fps_timing_log(ok?"FPS-INTERP: authenticated camera/body snapshots installed; guarded render-only scopes":"FPS-INTERP: probe preflight/install refused; fixed logic unchanged");
    return ok;
}

static void fps_fixed_reset(void){
    fps_interp_reset();
    if(fps_fixed_valid)fps_logic_reset();
    fps_fixed_valid=0;fps_fixed_clock.credit=0;fps_fixed_skip_camera=0;
    memset(&fps_present_clock,0,sizeof(fps_present_clock));
    memset(&fps_anim_step_clock,0,sizeof(fps_anim_step_clock));fps_anim_step_ticks=0;
    fps_body_step_candidate=0;memset(&fps_body_step_stats,0,sizeof(fps_body_step_stats));
}
static void fps_fixed_report(void){
    const FPSLogicWindow *w=&fps_logic_stats;
    char line[640];
    snprintf(line,sizeof(line),"FPS-FIXED-LOGIC-WINDOW: epoch=%u opportunities=%u updates=%u ticks=%u skipped=%u render_calls=%u queue_calls=%u queue_missing=%u queue_multiple=%u queue_before=%u queue_after=%u queue_read_fail=%u frame_bad=%u camera_updates=%u camera_skips=%u camera_refused=%u missed_steps=%u remainder=%u tick_hist_0_to_6=%u,%u,%u,%u,%u,%u,%u; trial 30Hz logic / 60 FPS presentation; render pilot separately reported",
        fps_logic_epoch,w->opportunities,w->updates,w->ticks,w->skipped,w->render_calls,
        w->queue_calls,w->queue_missing,w->queue_multiple,w->queue_before,w->queue_after,
        w->queue_read_fail,w->update_frame_bad,w->cam_run,w->cam_skip,w->cam_refused,
        w->missed_steps,fps_fixed_clock.credit,w->delta_hist[0],w->delta_hist[1],w->delta_hist[2],
        w->delta_hist[3],w->delta_hist[4],w->delta_hist[5],w->delta_hist[6]);
    fps_timing_log(line);if(fps_anim_installed)fps_anim_report();
    if(fps_present_trial){
        snprintf(line,sizeof(line),"FPS-PRESENT-CLOCK-WINDOW: epoch=%u opportunities=%u regular=%u adjusted=%u debt=%d effective_hist=%u,%u,%u,%u,%u,%u,%u; native tick budget bounded to one tick",
            fps_logic_epoch,w->opportunities,w->present_regular,w->present_adjusted,fps_present_clock.debt,
            w->present_hist[0],w->present_hist[1],w->present_hist[2],w->present_hist[3],
            w->present_hist[4],w->present_hist[5],w->present_hist[6]);
        fps_timing_log(line);
    }
    if(fps_anim_step_trial){
        snprintf(line,sizeof(line),"FPS-ANIM-STEP-WINDOW: epoch=%u mode=%s candidates=%u calls=%u player=%u from1=%u from3=%u player_from1=%u player_from3=%u applied=%u player_applied=%u unexpected=%u",
            fps_logic_epoch,fps_anim_step_trial==2u?"normalize":"audit",w->anim_step_candidates,
            w->anim_step_calls,w->anim_step_player,w->anim_step_from1,w->anim_step_from3,
            w->anim_step_player_from1,w->anim_step_player_from3,w->anim_step_applied,w->anim_step_player_applied,
            w->anim_step_unexpected);
        fps_timing_log(line);
    }
    if(fps_body_step_mode){
        const FPSBodyStepStats *v=&fps_body_step_stats;
        snprintf(line,sizeof(line),"FPS-BODY-STEP-WINDOW: epoch=%u mode=%s candidates=%u seen=%u player=%u verified=%u player_verified=%u from1=%u from3=%u applied=%u player_applied=%u refused=%u",
            fps_logic_epoch,fps_body_step_mode==2u?"normalize":"audit",v->candidates,
            v->seen,v->player,v->verified,v->player_verified,v->from1,v->from3,
            v->applied,v->player_applied,v->refused);
        fps_timing_log(line);memset(&fps_body_step_stats,0,sizeof(fps_body_step_stats));
    }
    fps_interp_bench_report();fps_interp_report();fps_interp_bench_next();++fps_logic_windows;
}
/* Returns 1 iff the opportunity was handled by the fixed-logic trial.
 * The first opportunity or any discontinuity executes the complete
 * original update. No skipped updates during paused/special states. */
static int fps_fixed_update(void){
    FPSFixedSample a={0},b={0};
    unsigned delta=0,q,missed=0,cap,effective;
    int stable,run=1,watch,regular=0;
    fps_fixed_skip_camera=0;
    if(!fps_fixed_camera_installed || fps_timing_script_cap!=60u ||
       !fps_timing_fixed60 || !fps_logic_eligible || !fps_fixed_sample(&a)){
        if(fps_fixed_valid && !fps_timing_fixed60)
            fps_timing_log("FPS-FIXED-LOGIC: functional timing gate closed; native cadence restored");
        fps_fixed_reset();return 0;
    }
    delta=a.logic.tick-fps_fixed_prev.logic.tick;
    stable=fps_fixed_valid && fps_fixed_same(&a,&fps_fixed_prev) &&
        a.logic.frame==fps_fixed_prev.logic.frame && delta<=6u;
    if(!stable){
        fps_fixed_reset();fps_logic_reset();++fps_logic_epoch;
        fps_fixed_valid=1;fps_fixed_clock.credit=0;
    }
    if(!fps_fixed_announced){
        char mode[8];
        fps_fixed_announced=1;
#ifdef SPIDER_FPS_PACING_TRACE_H
        fps_present_trial=GetEnvironmentVariableA("SPIDERMAN2K1FIX_PRESENT_CLOCK",mode,sizeof(mode))==1u && mode[0]=='1';
#else
        (void)mode;
#endif
        fps_timing_log("FPS-FIXED-LOGIC: built-in ACTIVE; 30Hz simulation, 60 FPS presentation; guarded interpolation");
        if(fps_present_trial)fps_timing_log("FPS-PRESENT-CLOCK: ACTIVE consecutive successful 60 FPS presentations; native tick budget bounded to one tick");
        if(fps_present_trial && GetEnvironmentVariableA("SPIDERMAN2K1FIX_ANIM_STEP",mode,sizeof(mode))==1u &&
           (mode[0]=='1'||mode[0]=='2')){
            fps_anim_step_trial=(unsigned)(mode[0]-'0');
            fps_timing_log(fps_anim_step_trial==2u?"FPS-ANIM-STEP: ACTIVE experimental common animation delta normalization on regular pairs; native delta restored immediately":
                "FPS-ANIM-STEP: ACTIVE audit only; native animation delta unchanged");
        }
        if(fps_present_trial && GetEnvironmentVariableA("SPIDERMAN2K1FIX_BODY_STEP",mode,sizeof(mode))==1u &&
           (mode[0]=='1'||mode[0]=='2')){
            fps_body_step_mode=(unsigned)(mode[0]-'0');
            fps_anim_step_trial=0; /* mutually exclusive with test K */
            fps_timing_log(fps_body_step_mode==2u?
                "FPS-BODY-STEP: ACTIVE experimental common actor delta normalization; animation and virtual update share 2 ticks; native timestamps and accumulators unchanged":
                "FPS-BODY-STEP: ACTIVE audit only; native actor delta unchanged");
        }
        if(fps_logic_pacing_watch())
            fps_timing_log("FPS-INTERP-TRACE: bounded 120-opportunity fixed logic, player transform and bone census enabled by pacing trace");
    }
    if(stable && fps_logic_watch() && fps_logic_stats.opportunities==FPS_LOGIC_WINDOW){
        fps_fixed_report();memset(&fps_logic_stats,0,sizeof(fps_logic_stats));
    }
    watch=stable && fps_logic_watch();
    effective=delta;
    if(fps_present_trial){
        regular=fps_present_regular(&fps_present_clock);
        if(stable)effective=fps_present_ticks(&fps_present_clock,delta,regular);
    }
    if(stable)run=fps_fixed_step(&fps_fixed_clock,effective,&missed);
    fps_anim_step_ticks=(fps_anim_step_trial || fps_body_step_mode)?fps_anim_step_candidate(&fps_anim_step_clock,
        a.logic.tick,stable,regular,effective,run,missed):0u;
    if(watch && fps_anim_step_trial && fps_anim_step_ticks)++fps_logic_stats.anim_step_candidates;
    fps_logic_pending_render=0;
    q=fps_logic_stats.queue_calls;
    if(run){
        /* The class-203 script wait compensates for simulation handoff
         * opportunities, not render FPS. Use 30 only within this update.
         * Class-402 stationary waits already use the native elapsed clock. */
        cap=fps_timing_script_cap;fps_timing_script_cap=30u;
        fps_logic_in_update=1;
        fps_body_step_candidate=fps_body_step_mode?fps_anim_step_ticks:0u;
        if(fps_body_step_candidate)++fps_body_step_stats.candidates;
        fps_logic_update_original();
        fps_body_step_candidate=0;
        fps_anim_step_ticks=0;
        fps_logic_in_update=0;
        fps_timing_script_cap=cap;
    }
    if(!fps_fixed_sample(&b) || !fps_fixed_same(&a,&b) || !fps_logic_eligible ||
       !fps_timing_fixed60 || b.logic.frame-a.logic.frame!=(unsigned)run){
        fps_fixed_reset();return 1;
    }
    /* Store the PRE-update tick but the POST-update frame count. A change
     * from outside this call is a discontinuity; never skip across it. */
    fps_fixed_prev=b;fps_fixed_prev.logic.tick=a.logic.tick;
    fps_fixed_skip_camera=!run;
    /* Interpolation needs the render opportunity even without telemetry. */
    fps_logic_pending_render=stable;
    if(watch){
        ++fps_logic_stats.opportunities;
        fps_logic_stats.ticks+=delta;++fps_logic_stats.delta_hist[delta];
        if(fps_present_trial){
            fps_logic_stats.present_regular+=regular;
            fps_logic_stats.present_adjusted+=effective!=delta;
            ++fps_logic_stats.present_hist[effective];
        }
        fps_logic_stats.missed_steps+=missed;
        if(run){
            ++fps_logic_stats.updates;
            q=fps_logic_stats.queue_calls-q;
            if(!q)++fps_logic_stats.queue_missing;
            else if(q>1u)++fps_logic_stats.queue_multiple;
        }else ++fps_logic_stats.skipped;
    }else if(!stable){
        /* Baseline is not part of a measured window (including any queue
         * and animation probes executed during its original update). */
        memset(&fps_logic_stats,0,sizeof(fps_logic_stats));
    }
    return 1;
}
static void fps_logic_update_impl(void){
    FPSLogicSample a={0},b={0};
    unsigned q;
    uint32_t delta=0;
    int watch;
    /* Do not touch the main-thread stats on another thread. */
    if(GetCurrentThreadId()!=fps_timing_thread || fps_logic_in_update){
        fps_logic_update_original();return;
    }
    if(fps_fixed_update())return;
    watch=fps_logic_watch() && fps_logic_sample(&a);
    if(!watch){
        fps_logic_reset();fps_logic_update_original();return;
    }
    if(fps_logic_valid){
        delta=a.tick-fps_logic_prev.tick;
        if(a.resource!=fps_logic_prev.resource ||
           a.frame-fps_logic_prev.frame!=1u || delta>6u)fps_logic_reset();
    }
    /* First sample establishes a baseline. Each counted update has
     * one observed preceding native tick interval in the same epoch. */
    if(!fps_logic_valid){
        ++fps_logic_epoch;fps_logic_prev=a;fps_logic_valid=1;
        fps_logic_update_original();return;
    }
    if(fps_logic_stats.updates==FPS_LOGIC_WINDOW){
        fps_logic_report();memset(&fps_logic_stats,0,sizeof(fps_logic_stats));
        if(!fps_logic_watch()){
            fps_logic_reset();fps_logic_update_original();return;
        }
    }
    fps_logic_pending_render=0;
    fps_logic_in_update=1;
    q=fps_logic_stats.queue_calls;
    fps_logic_update_original();
    fps_logic_in_update=0;
    if(!fps_logic_sample(&b) || a.resource!=b.resource || !fps_logic_watch()){
        fps_logic_reset();return;
    }
    ++fps_logic_stats.updates;
    fps_logic_stats.ticks+=delta;++fps_logic_stats.delta_hist[delta];
    q=fps_logic_stats.queue_calls-q;
    if(!q)++fps_logic_stats.queue_missing;
    else if(q>1u)++fps_logic_stats.queue_multiple;
    if(b.frame-a.frame!=1u)++fps_logic_stats.update_frame_bad;
    fps_logic_prev=a;fps_logic_pending_render=1;
}
static void __cdecl fps_logic_update_hook(void){
#ifdef SPIDER_FPS_PACING_TRACE_H
    int profile=spider_pacing_span_begin(PACING_LOGIC);
#endif
    fps_logic_update_impl();
#ifdef SPIDER_FPS_PACING_TRACE_H
    spider_pacing_span_end(PACING_LOGIC,profile);
#endif
}
static void fps_logic_queue_snapshot(unsigned *total,unsigned *holes){
    uint32_t records[32];
    unsigned i,empty=0,hole=0,count=0;
    if(!fps_timing_read(0x6b4688u,records,sizeof(records))){
        ++fps_logic_stats.queue_read_fail;return;
    }
    for(i=0;i<16u;++i){
        if(!records[2u*i+1u])empty=1;
        else {++count;if(empty)hole=1;}
    }
    *total+=count;*holes+=hole;
}
static void __cdecl fps_logic_queue_hook(void){
    int watch=fps_logic_in_update && fps_logic_watch();
    if(watch){
        ++fps_logic_stats.queue_calls;
        fps_logic_queue_snapshot(&fps_logic_stats.queue_before,&fps_logic_stats.queue_holes);
    }
    fps_logic_queue_original();
    if(watch)fps_logic_queue_snapshot(&fps_logic_stats.queue_after,&fps_logic_stats.queue_holes);
}
static void fps_logic_render_impl(void){
    int watch=fps_logic_pending_render && fps_logic_watch() && !fps_logic_in_render;
    int scope=watch || (fps_timing_fixed60 && fps_logic_eligible && fps_fixed_valid &&
        fps_logic_pending_render && !fps_logic_in_render && GetCurrentThreadId()==fps_timing_thread);
    int profile=watch && fps_fixed_valid && fps_interp_bench_enabled;
    uint64_t start=0,restore=0;
    if(watch)++fps_logic_stats.render_calls;
    if(scope){fps_logic_pending_render=0;fps_logic_in_render=1;}
    /* Always draw each frame. Gate ONLY the known camera actor list
     * dispatch within render, never the entire render routine. */
    if(GetCurrentThreadId()==fps_timing_thread){
        fps_fixed_rendering=1;
        fps_pose_audit_begin();
    }
    if(profile){fps_interp_bench_in_render=1;start=fps_interp_perf_now();}
    fps_logic_render_original();
    if(GetCurrentThreadId()==fps_timing_thread){
        if(profile)restore=fps_interp_perf_now();
        fps_interp_end();
        fps_pose_audit_end();
        if(profile)fps_interp_perf_add(&fps_interp_perf.restore,restore);
        fps_fixed_rendering=0;fps_fixed_skip_camera=0;
    }
    if(profile){
        fps_interp_perf_add(&fps_interp_perf.render,start);
        ++fps_interp_perf.frames;fps_interp_bench_in_render=0;
    }
    if(scope)fps_logic_in_render=0;
}
static void __cdecl fps_logic_render_hook(void){
#ifdef SPIDER_FPS_PACING_TRACE_H
    int profile=spider_pacing_span_begin(PACING_RENDER_BUILD);
#endif
    fps_logic_render_impl();
#ifdef SPIDER_FPS_PACING_TRACE_H
    spider_pacing_span_end(PACING_RENDER_BUILD,profile);
#endif
}
#ifdef SPIDER_FPS_PACING_TRACE_H
/* Native minimum-tick wait: only observe the gameplay-loop CALL after
 * the tick comparison at 0x455b4e. Other callers (startup, menus, etc.)
 * remain untouched. Let the verified QPC limiter own presentation cadence only for a stable
 * fixed-logic gameplay opportunity; preserve every other original wait. */
static void __cdecl fps_pacing_native_wait_hook(unsigned ticks){
    int profile=spider_pacing_span_begin(PACING_NATIVE_WAIT),stable=0;
    if(spider_pacing.native_wait_enabled && (!spider_pacing.enabled || profile) && ticks==1u &&
       fps_timing_fixed60 && fps_timing_script_cap==60u && fps_logic_eligible &&
       fps_fixed_camera_installed && fps_fixed_valid && GetCurrentThreadId()==fps_timing_thread &&
       !fps_fixed_rendering && !fps_logic_in_render && !fps_interp_camera_applied && !fps_interp_active){
        FPSFixedSample s={0};
        stable=fps_fixed_sample(&s) && fps_fixed_same(&s,&fps_fixed_prev) &&
            s.logic.frame==fps_fixed_prev.logic.frame && s.logic.tick-fps_fixed_prev.logic.tick<=6u;
    }
    if(!spider_pacing_try_bypass_wait(ticks,profile,stable))
        ((void (__cdecl *)(unsigned))(uintptr_t)0x4e5d60u)(ticks);
    spider_pacing_span_end(PACING_NATIVE_WAIT,profile);
}
static void fps_pacing_native_wait_install(void){
    static int attempted;
    static const BYTE ctx[]={0xa1,0xa0,0x4c,0x6b,0x00,0x3b,0xc6,0x75,0x0a,0x6a,0x01,0xe8,0x02,0x02,0x09,0x00,0x83,0xc4,0x04};
    static const BYTE entry[]={0xa1,0xa0,0x4c,0x6b,0x00,0x8b,0x4c,0x24,0x04,0x03,0xc1,0x8b,0x0d,0xa0,0x4c,0x6b,0x00,0x3b,0xc8,0x73,0x0a,0x8b,0x0d,0xa0,0x4c,0x6b,0x00,0x3b,0xc8,0x72,0xf6,0xc3};
    static const uintptr_t site=0x455b59u;
    BYTE patch[5]={0xe8,0,0,0,0};uint32_t rel;DWORD protection,ignored;SYSTEM_INFO si;uintptr_t page;
    if(attempted || (!spider_pacing.enabled && !spider_pacing.native_wait_enabled))return;
    attempted=1;
    if(!fps_timing_sig(0x455b4eu,ctx,sizeof(ctx)) || !fps_timing_sig(0x4e5d60u,entry,sizeof(entry)))goto done;
    GetSystemInfo(&si);if(si.dwPageSize<sizeof(patch))goto done;
    page=site-site%si.dwPageSize;
    if(site-page>si.dwPageSize-sizeof(patch))goto done;
    rel=(uint32_t)((uintptr_t)fps_pacing_native_wait_hook-(site+5u));memcpy(patch+1,&rel,4);
    if(!VirtualProtect((void*)page,si.dwPageSize,PAGE_EXECUTE_READWRITE,&protection))goto done;
    memcpy((void*)site,patch,sizeof(patch));
    spider_pacing.native_wait_hook=FlushInstructionCache(GetCurrentProcess(),(void*)site,sizeof(patch))!=0;
    if(!spider_pacing.native_wait_hook){memcpy((void*)site,ctx+11,sizeof(patch));FlushInstructionCache(GetCurrentProcess(),(void*)site,sizeof(patch));}
    if(!VirtualProtect((void*)page,si.dwPageSize,protection,&ignored))fps_timing_log("FPS-PACING: native wait page protection restore warning");
 done:
    fps_timing_log(spider_pacing.native_wait_hook?(spider_pacing.native_wait_enabled?
        "FPS-PACING: authenticated native gameplay tick wait replacement installed; original wait remains fallback":
        "FPS-PACING: authenticated native gameplay tick wait observer installed; original wait retained"):
        "FPS-PACING: native wait preflight/install refused; original wait retained");
}
#endif
static void __cdecl fps_fixed_camera_hook(void *list,int flags){
    FPSFixedSample s={0};
    int own=GetCurrentThreadId()==fps_timing_thread && fps_fixed_rendering && fps_fixed_valid;
    int watch=own && fps_logic_in_render && fps_logic_watch();
    if(own && fps_fixed_skip_camera){
        /* Recheck every skip at the actual callsite. An intervening
         * transition or changed root forces the complete native call. */
        if((uintptr_t)list==0x56f3b8u && !flags && fps_timing_fixed60 &&
           fps_logic_eligible && fps_fixed_sample(&s) && fps_fixed_same(&s,&fps_fixed_prev)){
            if(watch)++fps_logic_stats.cam_skip;
            return;
        }
        if(watch)++fps_logic_stats.cam_refused;
        if(fps_fixed_refusal_logs<16u){
            ++fps_fixed_refusal_logs;
            fps_timing_log("FPS-FIXED-LOGIC: camera recheck refused; native camera update and epoch reset");
        }
        /* Drop this incomplete window, even if the ordinary gameplay
         * eligibility has changed in the meantime. */
        fps_fixed_reset();
    }
    if(watch)++fps_logic_stats.cam_run;
    fps_fixed_camera_original(list,flags);
}
static int fps_fixed_install_camera(void){
    static const BYTE ctx[25]={
        0x6a,0x00,0x68,0xb8,0xf3,0x56,0x00,0xe8,0xbf,0xb9,0x00,0x00,
        0x83,0xc4,0x08,0x8b,0x0d,0xb8,0xf3,0x56,0x00,0xe8,0x91,0x26,0xfc};
    static const BYTE entry[32]={
        0x53,0x55,0x56,0x57,0x8b,0x7c,0x24,0x14,0x33,0xed,0x8b,0x37,0x3b,0xf5,0x0f,0x84,
        0x87,0x01,0x00,0x00,0x8b,0x46,0x20,0xbb,0x01,0x00,0x00,0x00,0x89,0x44,0x24,0x14};
    static const BYTE counters[32]={
        0x8b,0x15,0xf4,0xcc,0x5f,0x00,0x8b,0x0d,0xa8,0xcf,0x60,0x00,0x42,0x41,0x89,0x15,
        0xf4,0xcc,0x5f,0x00,0x89,0x0d,0xa8,0xcf,0x60,0x00,0xe8,0xa4,0x02,0x0b,0x00,0xa1};
    const uintptr_t site=0x4555fcu;
    BYTE patch[5]={0xe8,0,0,0,0};
    uint32_t rel;
    DWORD protection,ignored;
    int ok=0;
    if(fps_fixed_camera_attempted)return fps_fixed_camera_installed;
    fps_fixed_camera_attempted=1;
    if(!fps_timing_sig(0x4555f5u,ctx,sizeof(ctx)) ||
       !fps_timing_sig(0x460fc0u,entry,sizeof(entry)) ||
       !fps_timing_sig(0x45545du,counters,sizeof(counters)))goto done;
    rel=(uint32_t)((uintptr_t)fps_fixed_camera_hook-(site+5u));
    memcpy(patch+1,&rel,4);
    if(!VirtualProtect((void*)site,sizeof(patch),PAGE_EXECUTE_READWRITE,&protection))goto done;
    memcpy((void*)site,patch,5);
    ok=FlushInstructionCache(GetCurrentProcess(),(void*)site,5)!=0;
    if(!ok){
        memcpy((void*)site,ctx+7,5);
        FlushInstructionCache(GetCurrentProcess(),(void*)site,5);
    }
    if(!VirtualProtect((void*)site,sizeof(patch),protection,&ignored))
        fps_timing_log("FPS-FIXED-LOGIC: camera patch page protection restore warning");
done:
    fps_fixed_camera_installed=ok;
    fps_timing_log(ok?"FPS-FIXED-LOGIC: authenticated camera call installed; trial armed":
                      "FPS-FIXED-LOGIC: preflight/install refused; original cadence retained");
    return ok;
}
static int fps_logic_install(void){
    static const uintptr_t sites[3]={0x455a8bu,0x45551du,0x455aa1u};
    static const uintptr_t entries[3]={0x455400u,0x4de7f0u,0x4555a0u};
    static FPSLogicCall const hooks[3]={fps_logic_update_hook,fps_logic_queue_hook,fps_logic_render_hook};
    static const BYTE ctx[3][32]={
        {0x00,0x6f,0x01,0x00,0x81,0xe1,0xff,0xff,0xff,0x7f,0x89,0x0d,0x1c,0xcd,0x5f,0x00,0xe8,0x70,0xf9,0xff,0xff,0x39,0x1d,0xa4,0xcf,0x60,0x00,0x0f,0x85,0x57,0x01,0x00},
        {0x00,0xe8,0x1d,0xc6,0xfb,0xff,0xe8,0xf8,0x30,0xfb,0xff,0xe8,0x93,0x80,0x03,0x00,0xe8,0xce,0x92,0x08,0x00,0xa0,0xc4,0xcf,0x60,0x00,0x84,0xc0,0x74,0x0b,0x8b,0x0d},
        {0x1d,0xa4,0xcf,0x60,0x00,0x0f,0x85,0x57,0x01,0x00,0x00,0xe8,0xaf,0x3b,0x00,0x00,0xe8,0xfa,0xfa,0xff,0xff,0xe8,0xd5,0xad,0xfd,0xff,0x39,0x1d,0xfc,0xcf,0x60,0x00}};
    static const BYTE entry[3][16]={
        {0xa1,0x8c,0x98,0xe0,0x02,0xf6,0xc4,0x06,0x74,0x05,0xe9,0x11,0x03,0x0b,0x00,0x56},
        {0x56,0xbe,0x8c,0x46,0x6b,0x00,0x8b,0x06,0x85,0xc0,0x74,0x1d,0x33,0xc9,0x6a,0x00},
        {0xa1,0x9c,0xcf,0x60,0x00,0x85,0xc0,0x74,0x3d,0x6a,0x00,0x6a,0x00,0x6a,0x00,0x68}};
    BYTE patch[3][5];
    SYSTEM_INFO si;
    uintptr_t page;
    DWORD protection,ignored;
    unsigned i;
    int ok=0;
    if(fps_logic_attempted)return fps_logic_installed;
    fps_logic_attempted=1;
    GetSystemInfo(&si);
    if(!si.dwPageSize)goto done;
    page=sites[0]-sites[0]%si.dwPageSize;
    for(i=0;i<3u;++i){
        uint32_t rel=(uint32_t)((uintptr_t)hooks[i]-(sites[i]+5u));
        if(sites[i]<page || sites[i]-page>si.dwPageSize-5u ||
           !fps_timing_sig(sites[i]-16u,ctx[i],sizeof(ctx[i])) ||
           !fps_timing_sig(entries[i],entry[i],sizeof(entry[i])))goto done;
        patch[i][0]=0xe8;memcpy(patch[i]+1,&rel,4);
    }
    if(!VirtualProtect((void*)page,si.dwPageSize,PAGE_EXECUTE_READWRITE,&protection))goto done;
    for(i=0;i<3u;++i)memcpy((void*)sites[i],patch[i],5);
    ok=1;
    for(i=0;i<3u;++i)
        if(!FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5))ok=0;
    if(!ok){
        for(i=0;i<3u;++i){
            memcpy((void*)sites[i],ctx[i]+16,5);
            FlushInstructionCache(GetCurrentProcess(),(void*)sites[i],5);
        }
    }
    if(!VirtualProtect((void*)page,si.dwPageSize,protection,&ignored))
        fps_timing_log("FPS-LOGIC: page protection restore warning");
done:
    fps_logic_installed=ok;
    fps_timing_log(ok?"FPS-LOGIC: three authenticated common CALL observers installed":
                      "FPS-LOGIC: preflight/install refused");
    return ok;
}
/* Separate all-or-nothing animation observer. Narrow contexts start
 * after the existing body-clock CALL hooks, so both can coexist.
 * Only redirect the five verified animation CALL instructions. */
static int fps_anim_install(void){
    static const BYTE entry[32]={
        0x8b,0x81,0x80,0x00,0x00,0x00,0x85,0xc0,0x75,0x0a,0xc7,0x81,0x80,0x00,0x00,0x00,
        0x02,0x00,0x00,0x00,0x8b,0x81,0x4c,0x01,0x00,0x00,0x53,0x0f,0xaf,0x81,0x80,0x00};
    static const BYTE ctx[FPS_ANIM_SITES][12]={
        {0x8b,0xce,0xe8,0xfb,0xfd,0xff,0xff,0x8b,0x06,0x8b,0xce,0xff},
        {0x8b,0xce,0xe8,0x83,0xfc,0xff,0xff,0x8b,0x06,0x8b,0xce,0xff},
        {0x8b,0xce,0xe8,0x28,0x32,0xfd,0xff,0x66,0x83,0xbe,0x28,0x01},
        {0x8b,0xce,0xe8,0x23,0xf1,0xfc,0xff,0x8a,0x86,0xd8,0x01,0x00},
        {0x74,0x0e,0xe8,0x1c,0xd4,0xfc,0xff,0x56,0xe8,0xc6,0x25,0xfe}};
    SYSTEM_INFO si;
    uintptr_t pages[FPS_ANIM_SITES];
    DWORD protection[FPS_ANIM_SITES];
    BYTE patch[FPS_ANIM_SITES][5];
    unsigned i,j,n=0,opened=0;
    int ok=0;
    if(fps_anim_attempted)return fps_anim_installed;
    fps_anim_attempted=1;
    GetSystemInfo(&si);
    if(!si.dwPageSize || !fps_timing_sig(0x460da0u,entry,sizeof(entry)))goto done;
    for(i=0;i<FPS_ANIM_SITES;++i){
        uintptr_t site=fps_anim_sites[i],page=site-site%si.dwPageSize;
        uint32_t rel=(uint32_t)((uintptr_t)fps_anim_wrappers[i]-(site+5u));
        if(site-page>si.dwPageSize-5u || !fps_timing_sig(site-2u,ctx[i],sizeof(ctx[i])))goto done;
        patch[i][0]=0xe8;memcpy(patch[i]+1,&rel,4);
        for(j=0;j<n && pages[j]!=page;++j){}
        if(j==n)pages[n++]=page;
    }
    for(i=0;i<n;++i){
        if(!VirtualProtect((void*)pages[i],si.dwPageSize,PAGE_EXECUTE_READWRITE,&protection[i]))goto done;
        ++opened;
    }
    for(i=0;i<FPS_ANIM_SITES;++i)memcpy((void*)fps_anim_sites[i],patch[i],5);
    ok=1;
    for(i=0;i<FPS_ANIM_SITES;++i)
        if(!FlushInstructionCache(GetCurrentProcess(),(void*)fps_anim_sites[i],5))ok=0;
    if(!ok)for(i=0;i<FPS_ANIM_SITES;++i){
        memcpy((void*)fps_anim_sites[i],ctx[i]+2,5);
        FlushInstructionCache(GetCurrentProcess(),(void*)fps_anim_sites[i],5);
    }
done:
    while(opened){
        DWORD ignored;--opened;
        if(!VirtualProtect((void*)pages[opened],si.dwPageSize,protection[opened],&ignored))
            fps_timing_log("FPS-ANIM: page protection restore warning");
    }
    fps_anim_installed=ok;
    fps_timing_log(ok?"FPS-ANIM: five authenticated common animation observers installed; native calls unchanged":
                      "FPS-ANIM: preflight/install refused; animation unobserved");
    return ok;
}
static void fps_logic_onflip(int eligible){
    /* Fixed 60 FPS gameplay remains functional after diagnostics stop.
     * Passive observers at other caps retain the census budget. */
    fps_logic_eligible=eligible &&
        (fps_timing_fixed60 || (fps_timing_enabled && fps_logic_windows<FPS_LOGIC_MAX_WINDOWS)) &&
        fps_logic_install();
    /* Its CALL words occur in the body observer's wider signatures.
     * Install that observer first, including passive 20 FPS runs. */
    if(fps_logic_eligible && fps_obj_install()){
        int anim_ok=fps_anim_install();
        if(anim_ok && fps_timing_script_cap==60u && fps_timing_fixed60)
            if(fps_fixed_install_camera()){
                fps_interp_install();
#ifdef SPIDER_FPS_PACING_TRACE_H
                fps_pacing_native_wait_install();
#endif
            }
    }
}
#endif

