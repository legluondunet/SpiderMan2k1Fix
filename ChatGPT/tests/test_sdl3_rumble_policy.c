#include <assert.h>
#include <stdio.h>
#include "../../sdl3_rumble_policy.h"
int main(void) {
  SpiderRumblePolicy s={0};
  SpiderRumbleAction a;
  /* No owner, no output; selection itself must not start a motor. */
  spider_rumble_policy_request(&s,1);
  a=spider_rumble_policy_boundary(&s,1,1,10);
  assert(!a.send && !a.stop && s.owner==1);
  spider_rumble_policy_request(&s,2);
  assert(!s.wanted);
  spider_rumble_policy_request(&s,1);
  a=spider_rumble_policy_boundary(&s,1,1,20);
  assert(a.send==1 && !a.stop);
  spider_rumble_policy_sent(&s,a.send,20,1);
  assert(!spider_rumble_policy_boundary(&s,1,1,89).send);
  assert(spider_rumble_policy_boundary(&s,1,1,90).send==1);
  /* Repeat native requests extend native deadline, not leases every frame. */
  spider_rumble_policy_request(&s,1);
  assert(!spider_rumble_policy_boundary(&s,1,1,40).send);
  /* Native expiry clears pending and cancels exact motor owner. */
  a=spider_rumble_policy_boundary(&s,1,0,100);
  assert(a.stop==1 && !a.send && !s.wanted);
  assert(!spider_rumble_policy_boundary(&s,1,1,110).send);
  spider_rumble_policy_request(&s,1);
  a=spider_rumble_policy_boundary(&s,1,1,120);
  spider_rumble_policy_sent(&s,a.send,120,1);
  /* Never carry the previous player's vibration to the next owner. */
  a=spider_rumble_policy_boundary(&s,2,1,121);
  assert(a.stop==1 && !a.send && !s.wanted && s.owner==2);
  assert(!spider_rumble_policy_boundary(&s,2,1,130).send);
  spider_rumble_policy_request(&s,2);
  a=spider_rumble_policy_boundary(&s,2,1,140);
  assert(a.send==2);
  spider_rumble_policy_sent(&s,2,140,0);
  spider_rumble_policy_request(&s,2);
  assert(!spider_rumble_policy_boundary(&s,2,1,220).send);
  assert(spider_rumble_policy_reset(&s)==0 && !s.owner && !s.failed);
  spider_rumble_policy_boundary(&s,2,1,230);
  assert(!spider_rumble_policy_boundary(&s,2,1,240).send);
  spider_rumble_policy_request(&s,2);
  a=spider_rumble_policy_boundary(&s,2,1,250);
  spider_rumble_policy_sent(&s,a.send,250,1);
  assert(spider_rumble_policy_reset(&s)==2 && !s.owner && !s.wanted);
  assert(SPIDER_RUMBLE_RENEW_MS<SPIDER_RUMBLE_LEASE_MS);
  puts("SDL3 rumble policy: native expiry, refresh, ownership, focus reset, failed API OK");
  return 0;
}
