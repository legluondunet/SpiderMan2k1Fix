#ifndef SPIDER_FPS_TRIGGER_WAIT_TRACE_H
#define SPIDER_FPS_TRIGGER_WAIT_TRACE_H
/* V48: use the EXISTING site2 CBody_EveryFrame observer. Sample
 * authenticated type203 nodes after timing update, before their
 * native class update 0x407840. No additional native hooks. */
#define FPS_TRIGGER_WAIT_MAX 512u
typedef struct FPSTriggerWaitPoint {
    uint32_t node,node_offset,opcode_offset,duration;
} FPSTriggerWaitPoint;
static const FPSTriggerWaitPoint fps_trigger_wait_points[]={
    {76u,4156u,4190u,32u},
    {87u,4488u,4526u,128u},
    {78u,4220u,4254u,256u},
    {95u,4752u,4786u,128u},
    {98u,4840u,4878u,4u},
    {106u,5072u,5106u,4u},
    {102u,4956u,4994u,4u},
    {107u,5112u,5146u,4u},
    {108u,5152u,5190u,4u},
    {115u,5340u,5374u,4u},
    {118u,5428u,5466u,4u},
    {120u,5496u,5530u,4u},
    {123u,5584u,5622u,4u},
    {137u,5960u,5994u,4u},
    {140u,6080u,6118u,4u},
    {138u,6000u,6034u,4u},
    {136u,5916u,5954u,4u},
    {139u,6040u,6074u,4u},
    {141u,6124u,6162u,4u},
    {143u,6192u,6226u,4u},
    {150u,6376u,6414u,4u},
    {160u,6692u,6726u,4u},
    {152u,6444u,6482u,4u},
    {155u,6536u,6570u,4u},
    {157u,6600u,6638u,4u},
    {161u,6732u,6766u,4u},
    {166u,6868u,6906u,4u},
    {175u,7160u,7194u,4u},
    {168u,6936u,6974u,4u},
    {171u,7028u,7062u,4u},
    {173u,7092u,7130u,4u},
    {81u,4308u,4342u,128u},
    {89u,4556u,4594u,32u},
    {94u,4704u,4746u,128u},
    {84u,4396u,4434u,96u},
    {339u,13294u,13326u,16u},
    {187u,7504u,7538u,128u},
    {192u,7794u,7830u,4u}
};
#define FPS_TRIGGER_WAIT_POINTS (sizeof(fps_trigger_wait_points)/sizeof(fps_trigger_wait_points[0]))
typedef struct FPSTriggerWaitSeen {
    uint32_t resource,tick,reported_tick,wait,frame_wait,cursor,flags,seen;
} FPSTriggerWaitSeen;
static FPSTriggerWaitSeen fps_trigger_wait_seen[FPS_TRIGGER_WAIT_POINTS];
static unsigned fps_trigger_wait_reports;
static long fps_trigger_wait_flip;
static uint32_t fps_trigger_wait_u32(const BYTE *p){
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 |
           (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
static uint32_t fps_trigger_wait_u16(const BYTE *p){
    return (uint32_t)p[0] | (uint32_t)p[1]<<8;
}
static void fps_trigger_wait_reset(void){
    memset(fps_trigger_wait_seen,0,sizeof(fps_trigger_wait_seen));
}
static void fps_trigger_wait_observe(void *obj,uint32_t tick,uint32_t stamp,
    int32_t delta,int init){
    const FPSTriggerWaitPoint *point;
    FPSTriggerWaitSeen *prev;
    uint32_t bounds[4],trg[3],resource,ptr,node,ip,cursor,wait,frame_wait,flags;
    uint32_t index,changed;
    BYTE body[0x2b8],magic[12],nodehead[4],op[6],skip=1;
    uint16_t node_word;
    char line[512];
    const uintptr_t actor=(uintptr_t)obj;
    if(fps_trigger_wait_reports>=FPS_TRIGGER_WAIT_MAX || delta<0 || delta>6 ||
       !fps_timing_read(actor+0xdeu,&node_word,sizeof(node_word)))return;
    node=node_word;
    for(index=0;index<FPS_TRIGGER_WAIT_POINTS;++index)
        if(fps_trigger_wait_points[index].node==node)break;
    if(index==FPS_TRIGGER_WAIT_POINTS)return;
    point=&fps_trigger_wait_points[index];prev=&fps_trigger_wait_seen[index];
    if(!fps_timing_read(0x60cfc4u,&skip,1) || skip ||
       !fps_timing_read(0x60d214u,bounds,sizeof(bounds)) ||
       bounds[2]>=bounds[3] || bounds[3]-bounds[2]>0x2000000u ||
       actor<bounds[2] || actor>=bounds[3] || (actor&31u) ||
       bounds[3]-actor<sizeof(body) ||
       !fps_timing_read(actor,body,sizeof(body)) ||
       fps_trigger_wait_u32(body)!=0x53b2e8u ||
       fps_trigger_wait_u16(body+0x38u)!=203u ||
       fps_trigger_wait_u16(body+0xdeu)!=node ||
       !fps_timing_read(0x6b4668u,trg,sizeof(trg)))return;
    resource=trg[0];
    if(!resource || resource<bounds[2] || resource>=bounds[3] ||
       bounds[3]-resource<13434u || trg[1]!=resource+12u || trg[2]!=344u ||
       !fps_timing_read(resource,magic,sizeof(magic)) ||
       fps_trigger_wait_u32(magic)!=0x4752545fu ||
       fps_trigger_wait_u32(magic+4)!=0x10002u ||
       fps_trigger_wait_u32(magic+8)!=344u ||
       !fps_timing_read(trg[1]+4u*node,&ptr,4) ||
       ptr!=resource+point->node_offset ||
       !fps_timing_read(ptr,nodehead,sizeof(nodehead)) ||
       fps_trigger_wait_u16(nodehead)!=1u || fps_trigger_wait_u16(nodehead+2)!=203u ||
       !fps_timing_read(resource+point->opcode_offset,op,sizeof(op)) ||
       fps_trigger_wait_u16(op)!=0x4280u ||
       fps_trigger_wait_u16(op+2)!=point->duration ||
       fps_trigger_wait_u16(op+4)!=0x4100u)return;
    ip=fps_trigger_wait_u32(body+0x24cu);
    if(ip<resource || ip-resource<point->node_offset ||
       ip-resource>point->opcode_offset+6u || (ip&1u))return;
    cursor=ip-resource;
    wait=fps_trigger_wait_u32(body+0x230u);
    frame_wait=fps_trigger_wait_u32(body+0x238u);
    flags=(uint32_t)body[0x20cu] | (uint32_t)body[0x211u]<<8 |
          (uint32_t)body[0x210u]<<16 | (uint32_t)(body[0x44u]&1u)<<24;
    if(prev->resource!=resource || init){
        FPSTriggerWaitSeen empty={0};*prev=empty;prev->resource=resource;
    }
    changed=!prev->seen || (prev->wait==0u)!=(wait==0u) ||
        (prev->frame_wait==0u)!=(frame_wait==0u) || prev->flags!=flags ||
        prev->cursor!=cursor || tick-prev->tick>6u ||
        tick-prev->reported_tick>=32u;
    if(changed){
        ++fps_trigger_wait_reports;
        snprintf(line,sizeof(line),"FPS-TRIGGER-WAIT: id=%u flip_before=%ld tick=%u stamp=%u node=%u duration=%u delta=%ld init=%d seen=%u cursor=%u wait=%u frame_wait=%u active=%u latched=%u pulses=%u event=%u timer_b0=%u timer_b4=%u; before native class update",
            fps_trigger_wait_reports,fps_trigger_wait_flip,tick,stamp,node,
            point->duration,(long)delta,init,prev->seen+1u,cursor,wait,frame_wait,
            (unsigned)body[0x20cu],(unsigned)body[0x211u],(unsigned)body[0x210u],
            (unsigned)(body[0x44u]&1u),fps_trigger_wait_u32(body+0x2b0u),
            fps_trigger_wait_u32(body+0x2b4u));
        fps_timing_log(line);prev->reported_tick=tick;
        if(fps_trigger_wait_reports==FPS_TRIGGER_WAIT_MAX)
            fps_timing_log("FPS-TRIGGER-WAIT: diagnostic cap reached");
    }
    ++prev->seen;prev->tick=tick;prev->wait=wait;prev->frame_wait=frame_wait;
    prev->flags=flags;prev->cursor=cursor;
}
#endif
