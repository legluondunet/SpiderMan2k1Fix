#ifndef SPIDER_SAVESTATE_CAPTURE_H
#define SPIDER_SAVESTATE_CAPTURE_H
#include "savestate_arena.h"
/* #192 same-process arena capture only. No restoration: external
 * resources and a safe simulation boundary must be established first.
 * Private heap bytes are never written to disk or logged. */
typedef struct SpiderStateCapture {
    SpiderStateMeta meta;
    BYTE *data;
    uint32_t bytes,hash;
    long flip;
} SpiderStateCapture;
static SpiderStateCapture spider_state_capture;
static int spider_state_meta(SpiderStateMeta *m){
    static const uintptr_t roots[]={
        0x6a9038u,0x56f3b8u,0x56e990u,0x56e994u,0x60daacu,
        0x56e89cu,0x60fb94u,0x56efe4u,0x60dab4u,0x60dab8u,0x6b55a0u};
    unsigned i;
    memset(m,0,sizeof(*m));
    if(!fps_timing_read(0x60d214u,m->bounds,sizeof(m->bounds)) ||
       !fps_timing_read(0x60d118u,m->free_head,sizeof(m->free_head)) ||
       !fps_timing_read(0x60d204u,m->used,sizeof(m->used)) ||
       !fps_timing_read(0x60d22cu,&m->allocator_id,4) ||
       !fps_timing_read(0x6b4668u,m->trg,sizeof(m->trg)) ||
       !fps_timing_read(0x60cfa4u,&m->mode,4))return 0;
    for(i=0;i<sizeof(roots)/sizeof(roots[0]);++i)
        if(!fps_timing_read(roots[i],&m->roots[i],4))return 0;
    return m->mode==0 && m->trg[0] && spider_state_bounds(m) &&
        m->roots[0]>=m->bounds[2] && m->roots[0]<m->bounds[3];
}
static void spider_state_probe(const SpiderFPSTimingSample *s,int eligible){
    static unsigned armed;
    unsigned held=0,edges,free_count[2];
    SpiderStateMeta before,after;
    BYTE *candidate;
    uint32_t bytes;
    char line[256];
    if(!eligible){armed=0;return;}
    if(GetAsyncKeyState(VK_F3)&0x8000)held|=1u;
    if(GetAsyncKeyState(VK_F4)&0x8000)held|=2u;
    edges=held&armed;armed=(~held)&3u;
    if(!edges)return;
    if(!spider_state_meta(&before)){
        fps_timing_log("SAVESTATE-CAPTURE: refused invalid arena or engine context; previous capture retained");
        return;
    }
    if(edges&1u){
        bytes=before.bounds[3]-before.bounds[0];
        candidate=(BYTE*)HeapAlloc(GetProcessHeap(),0,bytes);
        if(!candidate){fps_timing_log("SAVESTATE-CAPTURE: allocation failed; previous capture retained");return;}
        if(!fps_timing_read(before.bounds[0],candidate,bytes) ||
           !spider_state_meta(&after) || memcmp(&before,&after,sizeof(before)) ||
           !spider_state_free_lists(&before,candidate,bytes,free_count)){
            HeapFree(GetProcessHeap(),0,candidate);
            fps_timing_log("SAVESTATE-CAPTURE: refused unstable metadata or invalid free list; previous capture retained");
            return;
        }
        if(spider_state_capture.data)HeapFree(GetProcessHeap(),0,spider_state_capture.data);
        spider_state_capture.meta=before;
        spider_state_capture.data=candidate;
        spider_state_capture.bytes=bytes;
        spider_state_capture.hash=spider_state_hash(candidate,bytes);
        spider_state_capture.flip=s->flip;
        snprintf(line,sizeof(line),"SAVESTATE-CAPTURE: flip=%ld bytes=%u free_blocks=%u,%u integrity=%08lX; arena captured in RAM; NOT restorable yet",
            s->flip,(unsigned)bytes,free_count[0],free_count[1],(unsigned long)spider_state_capture.hash);
        fps_timing_log(line);
    }
    if(edges&2u){
        if(!spider_state_capture.data){fps_timing_log("SAVESTATE-CAPTURE: no capture; no restore");return;}
        snprintf(line,sizeof(line),"SAVESTATE-COMPARE: flip=%ld captured_flip=%ld arena_same=%d roots_same=%d allocator_id_same=%d trg_same=%d integrity_ok=%d; no restore",
            s->flip,spider_state_capture.flip,
            !memcmp(before.bounds,spider_state_capture.meta.bounds,sizeof(before.bounds)),
            !memcmp(before.roots,spider_state_capture.meta.roots,sizeof(before.roots)),
            before.allocator_id==spider_state_capture.meta.allocator_id,
            !memcmp(before.trg,spider_state_capture.meta.trg,sizeof(before.trg)),
            spider_state_hash(spider_state_capture.data,spider_state_capture.bytes)==spider_state_capture.hash);
        fps_timing_log(line);
    }
}
#endif
