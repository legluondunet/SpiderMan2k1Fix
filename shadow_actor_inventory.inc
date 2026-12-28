/* Development-only runtime observer. The current native HD shadows remain
 * exactly as before. No hook, texture allocation, or renderer mutation. */
#include "shadow_actor_inventory.h"
static int shadow_actor_inventory_mode;
static unsigned shadow_actor_inventory_count;
static unsigned shadow_blackcat_native_verified;
#include "shadow_actor_blackcat.inc"
#include "shadow_actor_mesh.inc"
static void shadow_actor_inventory_frame(LONG next_flip) {
  SpiderShadowInventory r;
  unsigned i;
  char line[480];
  if(!shadow_actor_inventory_mode){
    char mode[8];
    static const BYTE quad_list[]={0xa1,0x2c,0xeb,0x56,0x00,0x89,0x46,0x08,0x89,0x5e,0x04,0x89,0x35,0x2c,0xeb,0x56,0x00};
    static const BYTE player[]={0x8b,0xbe,0xc0,0x0a,0x00,0x00,0x50,0x8b,0xcf};
    static const BYTE alt[]={0x8b,0x8e,0xc4,0x0a,0x00,0x00,0x57};
    static const BYTE generic[]={0x8b,0x86,0xcc,0x00,0x00,0x00,0x33,0xff};
    DWORD n=GetEnvironmentVariableA("SPIDERMAN2K1FIX_SHADOW_SILHOUETTES",mode,sizeof(mode));
    unsigned visual=n==1u && mode[0]=='1';
    shadow_actor_inventory_mode=-1;
    /* Visual mode is a rendering feature, not a logging diagnostic.
     * With Log=0 still authenticate and install the exact same hooks.
     * The passive inventory and projection-only trials require logging. */
    if(!visual){
      if(!debug_log_enabled)return;
      n=GetEnvironmentVariableA("SPIDERMAN2K1FIX_SHADOW_ACTOR_TRACE",mode,sizeof(mode));
      if(n!=1u || mode[0]!='1'){
        n=GetEnvironmentVariableA("SPIDERMAN2K1FIX_SHADOW_PROJECTION_TRACE",mode,sizeof(mode));
        if(n!=1u || mode[0]!='1')return;
      }
    }
    if(!shadow_trace_signature(0x40900bu,quad_list,sizeof(quad_list)) ||
       !shadow_trace_signature(0x4c2afbu,player,sizeof(player)) ||
       !shadow_trace_signature(0x4c2d43u,alt,sizeof(alt)) ||
       !shadow_trace_signature(0x4605c8u,generic,sizeof(generic))){
      log_line("SHADOW-ACTOR: native ownership preflight refused; original rendering unchanged");return;
    }
    shadow_actor_inventory_mode=1;
    log_line("SHADOW-ACTOR: read-only receiver inventory armed; exact native player/generic sources; no render changes");
    shadow_blackcat_native_verified=(unsigned)shadow_blackcat_preflight();
    log_line(shadow_blackcat_native_verified?
      "SHADOW-BLACKCAT: original dedicated receiver ownership verified; no receiver creation":
      "SHADOW-BLACKCAT: dedicated ownership preflight refused; native shadows preserved");
    shadow_mesh_arm();
  }
  if(!debug_log_enabled || shadow_actor_inventory_mode!=1 || (shadow_projection_mode!=2u && shadow_actor_inventory_count>=120u) ||
       next_flip%60!=0 || (shadow_projection_mode==2u && next_flip%120!=0) || !shadow_hd_frame_candidates ||
       shadow_hd_registry_flip!=next_flip-1 || !shadow_hd_registry.descriptor)return;
  ++shadow_actor_inventory_count;
  spider_shadow_inventory(shadow_hd_registry_read,shadow_hd_registry.descriptor,shadow_blackcat_native_verified,&r);
  snprintf(line,sizeof(line),"SHADOW-ACTOR: flip=%ld sample=%u native-quads=%u exact-Shadow2=%u player-main=%u player-alt=%u generic=%u pickup=%u unmatched=%u aliases=%u list-incomplete=%u/%u native-draw-candidates=%u; ownership inventory, not individual visibility",
    (long)(next_flip-1),shadow_actor_inventory_count,r.quads,r.named,r.player_direct,
    r.player_alt,r.generic,r.pickup,r.unmatched,r.aliases,r.quad_incomplete,r.body_incomplete,shadow_hd_frame_candidates);
  log_line(line);
  shadow_mesh_report(next_flip-1,&r);
  for(i=0;i<r.count;++i){
    const SpiderShadowReceiverSample *s=&r.samples[i];
    snprintf(line,sizeof(line),"SHADOW-ACTOR-RECEIVER: kind=%u owner=%08lX class=%08lX quad=%08lX material=%08lX named=%u resource=%u parts-candidate=%u color=%06X actor=(%ld,%ld,%ld) corners=(%ld,%ld,%ld)/(%ld,%ld,%ld)/(%ld,%ld,%ld)/(%ld,%ld,%ld)",
      s->kind,(unsigned long)s->owner,(unsigned long)s->vtable,(unsigned long)s->quad,
      (unsigned long)s->descriptor,s->named,s->resource,s->parts,s->color,(long)s->position[0],(long)s->position[1],(long)s->position[2],
      (long)s->corners[0][0],(long)s->corners[0][1],(long)s->corners[0][2],
      (long)s->corners[1][0],(long)s->corners[1][1],(long)s->corners[1][2],
      (long)s->corners[2][0],(long)s->corners[2][1],(long)s->corners[2][2],
      (long)s->corners[3][0],(long)s->corners[3][1],(long)s->corners[3][2]);
    log_line(line);
  }
}
