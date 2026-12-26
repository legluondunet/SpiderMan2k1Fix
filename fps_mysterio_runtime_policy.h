#ifndef SPIDER_FPS_MYSTERIO_RUNTIME_POLICY_H
#define SPIDER_FPS_MYSTERIO_RUNTIME_POLICY_H
/* Functional correction and voluntary diagnostics are independent. */
enum {
    FPS_MYST_TRACE=1u,
    FPS_MYST_ROTATION=2u,
    FPS_MYST_REPORT_LIMIT=600u
};
static unsigned fps_myst_select_mode(int log_enabled,int trace_requested,
        unsigned cap,int rotation_disabled){
    return (log_enabled && trace_requested?FPS_MYST_TRACE:0u) |
           (cap==60u && !rotation_disabled?FPS_MYST_ROTATION:0u);
}
static unsigned fps_myst_hook_mask(unsigned mode){
    /* 0: actor scope; 1,2: beam observers; 3,4: sweep task and rotation. */
    return mode?1u | ((mode&FPS_MYST_TRACE)?6u:0u) |
           ((mode&FPS_MYST_ROTATION)?24u:0u):0u;
}
static int fps_myst_trace_live(unsigned mode,unsigned reports){
    return (mode&FPS_MYST_TRACE) && reports<FPS_MYST_REPORT_LIMIT;
}
static int fps_myst_track_live(unsigned mode,unsigned reports){
    return (mode&FPS_MYST_ROTATION) || fps_myst_trace_live(mode,reports);
}
#endif
