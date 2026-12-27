#include "../../controller_guide_footer.h"
#include <assert.h>
#include <stdio.h>
#include "../../sdl3_rumble_policy.h"
#include "../../rumble_menu_policy.h"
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
  /* Actual accepted damage has a separate 180ms lifetime even if the
   * native deadline is absent; the existing native path wins on overlap. */
  spider_rumble_policy_boundary(&s,1,0,1000);
  assert(!spider_rumble_policy_damage(&s,2,1001));
  assert(spider_rumble_policy_damage(&s,1,1001));
  a=spider_rumble_policy_boundary(&s,1,0,1002);
  assert(a.send==1);
  spider_rumble_policy_sent(&s,a.send,1002,1);
  assert(!spider_rumble_policy_native_cancel(&s));
  assert(s.damage_pending && s.output_owner==1);
  a=spider_rumble_policy_boundary(&s,1,0,1181);
  assert(a.stop==1 && !a.send && !s.damage_pending);
  assert(spider_rumble_policy_damage(&s,1,1200));
  spider_rumble_policy_request(&s,1);
  assert(s.wanted && !s.damage_pending);
  assert(!spider_rumble_policy_damage(&s,1,1210));
  a=spider_rumble_policy_boundary(&s,1,1,1211);
  spider_rumble_policy_sent(&s,a.send,1211,1);
  assert(spider_rumble_policy_native_cancel(&s)==1);
  assert(spider_rumble_policy_damage(&s,1,1250));
  a=spider_rumble_policy_boundary(&s,1,0,1251);
  spider_rumble_policy_sent(&s,a.send,1251,1);
  a=spider_rumble_policy_boundary(&s,0,0,1252);
  assert(a.stop==1 && !a.send && !s.damage_pending);
  assert(SPIDER_RUMBLE_RENEW_MS<SPIDER_RUMBLE_LEASE_MS);
  /* Disabling clears both sources and cannot restart an old event. */
  spider_rumble_policy_boundary(&s,1,1,2000);
  assert(spider_rumble_policy_damage(&s,1,2001));
  a=spider_rumble_policy_boundary(&s,1,1,2002);
  spider_rumble_policy_sent(&s,a.send,2002,1);
  assert(spider_rumble_policy_reset(&s)==1 && !s.damage_pending && !s.wanted);
  assert(!spider_rumble_policy_boundary(&s,1,1,2010).send);
  assert(!spider_rumble_policy_boundary(&s,1,1,2200).send);
  /* Entry press is ignored, a held confirm toggles once, delayed synthetic
   * keyboard release cannot arm again before 80ms neutral. */
  SpiderRumbleMenuEdge edge={0};
  assert(!spider_rumble_menu_edge(&edge,7,1,1,0));
  assert(!spider_rumble_menu_edge(&edge,7,1,1,100));
  assert(!spider_rumble_menu_edge(&edge,7,1,0,110));
  assert(!spider_rumble_menu_edge(&edge,7,1,0,190));
  assert(spider_rumble_menu_edge(&edge,7,1,1,200));
  assert(!spider_rumble_menu_edge(&edge,7,1,1,300));
  assert(!spider_rumble_menu_edge(&edge,7,1,0,310));
  assert(!spider_rumble_menu_edge(&edge,7,1,1,320));
  assert(!spider_rumble_menu_edge(&edge,7,1,0,330));
  assert(!spider_rumble_menu_edge(&edge,7,1,0,410));
  assert(spider_rumble_menu_edge(&edge,7,1,1,420));
  assert(!spider_rumble_menu_edge(&edge,7,0,1,430));
  assert(!spider_rumble_menu_edge(&edge,7,1,1,440));
  assert(!spider_rumble_menu_edge(&edge,8,1,1,450));
  assert(!spider_rumble_menu_edge(&edge,8,1,0,460));
  assert(!spider_rumble_menu_edge(&edge,8,1,0,540));
  assert(spider_rumble_menu_edge(&edge,8,1,1,550));
  /* The menu acknowledgement is finite, never a gameplay request, and
   * exactly one successful one-shot per enable. Stops target its owner. */
  SpiderRumbleMenuPulse confirmation={0};
  assert(!spider_rumble_menu_pulse_boundary(&confirmation,1,1,0));
  spider_rumble_menu_pulse_sent(&confirmation,1,100,0);
  assert(!confirmation.owner && !spider_rumble_menu_pulse_cancel(&confirmation));
  spider_rumble_menu_pulse_sent(&confirmation,1,200,1);
  assert(!spider_rumble_menu_pulse_boundary(&confirmation,1,1,319));
  assert(spider_rumble_menu_pulse_boundary(&confirmation,1,1,320)==1);
  assert(!spider_rumble_menu_pulse_boundary(&confirmation,1,1,321));
  spider_rumble_menu_pulse_sent(&confirmation,1,400,1);
  assert(spider_rumble_menu_pulse_boundary(&confirmation,1,0,410)==1);
  spider_rumble_menu_pulse_sent(&confirmation,1,500,1);
  assert(spider_rumble_menu_pulse_boundary(&confirmation,2,1,510)==1);
  spider_rumble_menu_pulse_sent(&confirmation,2,600,1);
  assert(spider_rumble_menu_pulse_cancel(&confirmation)==2);
  assert(!spider_rumble_menu_pulse_cancel(&confirmation));
  spider_rumble_menu_pulse_sent(&confirmation,3,UINT32_MAX-59u,1);
  assert(!spider_rumble_menu_pulse_boundary(&confirmation,3,1,59u));
  assert(spider_rumble_menu_pulse_boundary(&confirmation,3,1,60u)==3);
  assert(!s.owner || !s.wanted);
  /* Measure each family independently; button labels need not have the same width. */
  SpiderGuideFooterLayout footer;
  const int samples[][5]={{8,60,8,62,5},{50,60,59,62,5},
                          {8,60,9,62,5},{50,60,38,62,0}};
  for(unsigned i=0;i<sizeof(samples)/sizeof(samples[0]);++i) {
    const int *m=samples[i];
    int space=m[4]<4?4:m[4];
    assert(spider_guide_footer_layout(m[0],m[1],m[2],m[3],m[4],&footer));
    assert(footer.toggle_action-footer.toggle_button==m[0]+space);
    assert(footer.return_button-footer.toggle_action==m[1]+48);
    assert(footer.return_action-footer.return_button==m[2]+space);
    assert(footer.toggle_button>=24);
    assert(512-footer.toggle_button-footer.return_action-m[3]>=0);
    assert(512-footer.toggle_button-footer.return_action-m[3]<=1);
  }
  assert(!spider_guide_footer_layout(0,60,8,62,5,&footer));
  assert(!spider_guide_footer_layout(240,60,200,62,5,&footer));
  assert(!spider_guide_footer_layout(8,60,8,62,33,&footer));
  assert(!spider_guide_footer_layout(8,60,8,62,5,0));
  puts("SDL3 rumble policy: native expiry, refresh, ownership, focus reset, failed API OK");
  return 0;
}
