#ifndef SPIDER_FPS_VENOM_SIGNAL_TRACE_H
#define SPIDER_FPS_VENOM_SIGNAL_TRACE_H
/* V47: observe one native pending-command dispatcher CALL, not
 * the producers of every possible signal. All known points come
 * from the SHA-verified original L5A1_T.trg, not a byte scan.
 * No game data writes; preserve the original cdecl call once. */
#define FPS_SIGNAL_MAX 96u
typedef void (__cdecl *FPSSignalCall)(uint32_t,uint32_t,uint32_t);
static FPSSignalCall const fps_signal_original=(FPSSignalCall)(uintptr_t)0x4e0210u;
typedef struct FPSSignalPoint {
    uint32_t node,node_offset,command_offset,hash,count,opcode;
} FPSSignalPoint;
static const FPSSignalPoint fps_signal_points[]={
    {21,2444,2456,0,1,10},
    {70,3848,3868,0xf24c5ef1u,6,134},
    {34,2660,2676,0x6c28cb52u,3,134},
    {39,2748,2764,0x1b2ffbc4u,3,134},
    {44,2862,2888,0x854b6e67u,8,134},
    {193,7836,7848,0,1,10},
    {237,9700,9712,0,1,10},
    {242,9780,9792,0,1,10},
    {290,11436,11448,0x72e137efu,1,134},
    {291,11456,11468,0xe25e2a7eu,1,134},
    {331,13062,13076,0,2,11}
};
static int fps_signal_attempted,fps_signal_installed,fps_signal_active,fps_signal_busy;
static unsigned fps_signal_reports;
static long fps_signal_flip;

static const FPSSignalPoint *fps_signal_point(uint32_t node){
    unsigned i;
    for(i=0;i<sizeof(fps_signal_points)/sizeof(fps_signal_points[0]);++i)
        if(fps_signal_points[i].node==node)return &fps_signal_points[i];
    return NULL;
}
static int fps_signal_point_matches(const FPSSignalPoint *point,uint32_t commands,
    uint32_t *resource_out){
    uint32_t bounds[4],trg[3],resource,ptr,hash;
    BYTE magic[12],node[4],op[8],skip=1;
    char name[9];
    if(!fps_timing_read(0x68285cu,name,sizeof(name)) ||
       memcmp(name,"l5a1_t",7) ||
       !fps_timing_read(0x60cfc4u,&skip,1) || skip ||
       !fps_timing_read(0x60d214u,bounds,sizeof(bounds)) ||
       bounds[2]>=bounds[3] || bounds[3]-bounds[2]>SPIDER_STATE_ARENA_MAX ||
       !fps_timing_read(0x6b4668u,trg,sizeof(trg)))return 0;
    resource=trg[0];
    if(!resource || resource<bounds[2] || resource>=bounds[3] ||
       bounds[3]-resource<SPIDER_STATE_VENOM_TRG_BYTES ||
       trg[1]!=resource+12u || trg[2]!=SPIDER_PHASE_NODES ||
       commands!=resource+point->command_offset ||
       !fps_timing_read(resource,magic,sizeof(magic)) ||
       spider_state_le32(magic)!=0x4752545fu ||
       spider_state_le32(magic+4)!=0x10002u ||
       spider_state_le32(magic+8)!=SPIDER_PHASE_NODES ||
       !fps_timing_read(trg[1]+4u*point->node,&ptr,4) ||
       ptr!=resource+point->node_offset ||
       !fps_timing_read(ptr,node,sizeof(node)) ||
       spider_animation_word(node)!=6u ||
       spider_animation_word(node+2)!=point->count ||
       !fps_timing_read(commands-4u,&hash,4) || hash!=point->hash ||
       !fps_timing_read(commands,op,point->opcode==134u?8u:4u) ||
       spider_animation_word(op)!=point->opcode)return 0;
    if(point->opcode==134u){
        if(spider_animation_word(op+2)!=1u || spider_animation_word(op+4)!=3u ||
           spider_animation_word(op+6)!=0xffffu)return 0;
    }else if(spider_animation_word(op+2)!=0xffffu)return 0;
    *resource_out=resource;
    return 1;
}

static void __cdecl fps_signal_hook(uint32_t commands,uint32_t node,uint32_t kind){
    const FPSSignalPoint *point=NULL;
    FPSVenomSample a={0},b={0};
    FPSPlayerScriptSample player={0};
    uint32_t resource=0,venom=0,p=0,again=0,tick=0;
    int pre=0,post=0,player_ok=0;
    int watch=fps_signal_active && !fps_signal_busy && kind==0u &&
        fps_timing_enabled && GetCurrentThreadId()==fps_timing_thread &&
        fps_signal_reports<FPS_SIGNAL_MAX;
    char line[512];
    if(watch){
        point=fps_signal_point(node);
        watch=point && fps_signal_point_matches(point,commands,&resource) &&
            fps_timing_read(0x6b4ca8u,&tick,4);
    }
    if(watch){
        fps_signal_busy=1;
        pre=fps_timing_read(0x56e990u,&venom,4) &&
            fps_venom_sample(venom,&a) && a.resource==resource;
        player_ok=fps_timing_read(0x6a9038u,&p,4) &&
            fps_player_sample(p,&player) && player.resource==resource;
    }
    fps_signal_original(commands,node,kind);
    if(!watch)return;
    post=pre && fps_timing_read(0x56e990u,&again,4) && again==venom &&
        fps_venom_sample(again,&b) && b.resource==resource && b.node==a.node;
    ++fps_signal_reports;
    snprintf(line,sizeof(line),"FPS-VENOM-SIGNAL-DISPATCH: id=%u flip_before=%ld tick=%u source=%u command_offset=%u opcode=%u hash=%08X venom_before=%d venom_after=%d node=%u cursor=%u,%u event=%u,%u player_valid=%d player_cursor_valid=%u player_cursor=%u player_elapsed=%u; source dispatch, not enqueue provenance",
        fps_signal_reports,fps_signal_flip,tick,node,point->command_offset,point->opcode,
        point->hash,pre,post,pre?a.node:0u,pre?a.cursor:0u,post?b.cursor:0u,
        pre?a.event:0u,post?b.event:0u,player_ok,
        player_ok?player.cursor_valid:0u,player_ok?player.cursor:0u,
        player_ok?player.elapsed:0u);
    fps_timing_log(line);
    if(fps_signal_reports==FPS_SIGNAL_MAX)
        fps_timing_log("FPS-VENOM-SIGNAL-DISPATCH: diagnostic cap reached");
    fps_signal_busy=0;
}

static int fps_signal_install(void){
    static const BYTE ctx[32]={
        0x8b,0x06,0x85,0xc0,0x74,0x1d,0x33,0xc9,0x6a,0x00,0x66,0x8b,0x4e,0xfc,0x51,0x50,
        0xe8,0x05,0x1a,0x00,0x00,0x83,0xc6,0x08,0x83,0xc4,0x0c,0x81,0xfe,0x0c,0x47,0x6b};
    static const BYTE entry[16]={
        0x55,0x8b,0xec,0x83,0xe4,0xf8,0x6a,0xff,0x68,0x5c,0xa2,0x53,0x00,0x64,0xa1,0x00};
    const uintptr_t site=0x4de806u;
    BYTE patch[5]={0xe8,0,0,0,0};
    uint32_t rel;
    DWORD protection,ignored;
    int ok=0;
    if(fps_signal_attempted)return fps_signal_installed;
    fps_signal_attempted=1;
    if(!fps_timing_sig(site-16u,ctx,sizeof(ctx)) ||
       !fps_timing_sig(0x4e0210u,entry,sizeof(entry)))goto done;
    rel=(uint32_t)((uintptr_t)fps_signal_hook-(site+5u));
    memcpy(patch+1,&rel,4);
    if(!VirtualProtect((void*)site,5,PAGE_EXECUTE_READWRITE,&protection))goto done;
    memcpy((void*)site,patch,5);
    ok=FlushInstructionCache(GetCurrentProcess(),(void*)site,5)!=0;
    if(!ok){
        memcpy((void*)site,ctx+16,5);
        FlushInstructionCache(GetCurrentProcess(),(void*)site,5);
    }
    if(!VirtualProtect((void*)site,5,protection,&ignored))
        fps_timing_log("FPS-VENOM-SIGNAL-DISPATCH: warning: page protection not restored");
done:
    fps_signal_installed=ok;
    fps_timing_log(ok?"FPS-VENOM-SIGNAL-DISPATCH: authenticated pending CALL installed":
                      "FPS-VENOM-SIGNAL-DISPATCH: preflight/install refused");
    return ok;
}
static void fps_signal_onflip(long flip,int eligible){
    fps_signal_flip=flip;
    fps_signal_active=eligible && fps_signal_reports<FPS_SIGNAL_MAX && fps_signal_install();
}
#endif
