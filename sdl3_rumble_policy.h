#ifndef SPIDER_SDL3_RUMBLE_POLICY_H
#define SPIDER_SDL3_RUMBLE_POLICY_H
#include <stdint.h>
/* Finite SDL output leases, independent of presentation FPS. The native
 * game owns event start, cancellation and expiry. Never carry an event
 * over to a different owner or across a blocked gameplay boundary. */
#define SPIDER_RUMBLE_LEASE_MS 150u
#define SPIDER_RUMBLE_RENEW_MS 70u
#define SPIDER_RUMBLE_TEST_MAGNITUDE 13107u /* provisional 20% each motor */
typedef struct {
  uint32_t owner,output_owner,last_send;
  unsigned wanted,failed;
} SpiderRumblePolicy;
typedef struct {uint32_t stop,send;} SpiderRumbleAction;
static uint32_t spider_rumble_policy_cancel(SpiderRumblePolicy *s) {
  uint32_t stop=s->output_owner;
  s->wanted=0;
  s->output_owner=0;
  return stop;
}
static uint32_t spider_rumble_policy_reset(SpiderRumblePolicy *s) {
  uint32_t stop=spider_rumble_policy_cancel(s);
  s->owner=0;s->failed=0;s->last_send=0;
  return stop;
}
static void spider_rumble_policy_request(SpiderRumblePolicy *s,uint32_t current) {
  if(s->owner && s->owner==current && !s->failed)s->wanted=1;
}
static SpiderRumbleAction spider_rumble_policy_boundary(SpiderRumblePolicy *s,
    uint32_t owner,int native_live,uint32_t now) {
  SpiderRumbleAction a={0,0};
  if(owner!=s->owner) {
    a.stop=spider_rumble_policy_reset(s);
    s->owner=owner;
    return a;
  }
  if(!owner || !native_live) {
    a.stop=spider_rumble_policy_cancel(s);
    return a;
  }
  if(s->wanted && !s->failed &&
     (!s->output_owner || (uint32_t)(now-s->last_send)>=SPIDER_RUMBLE_RENEW_MS))
    a.send=owner;
  return a;
}
static void spider_rumble_policy_sent(SpiderRumblePolicy *s,uint32_t owner,
    uint32_t now,int ok) {
  if(owner!=s->owner)return;
  s->last_send=now;
  if(ok)s->output_owner=owner;
  else {
    /* Fail closed for this owner. An earlier finite lease ends by itself. */
    s->failed=1;s->wanted=0;
  }
}
#endif
