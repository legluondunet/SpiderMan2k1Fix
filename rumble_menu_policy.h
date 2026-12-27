#ifndef SPIDER_RUMBLE_MENU_POLICY_H
#define SPIDER_RUMBLE_MENU_POLICY_H
#include <stdint.h>
/* The native guide's confirm is consumed, not forwarded to binding capture.
 * Require 80ms of released input after entry, focus loss, device change
 * or a toggle. This also absorbs the SDL bridge's delayed Return KEYUP. */
typedef struct {
  uint32_t owner,neutral_since;
  unsigned neutral,armed;
} SpiderRumbleMenuEdge;
static inline int spider_rumble_menu_edge(SpiderRumbleMenuEdge *s,
    uint32_t owner,int foreground,int down,uint32_t now) {
  if(!foreground || owner!=s->owner) {
    *s=(SpiderRumbleMenuEdge){0};
    s->owner=owner;
    return 0;
  }
  if(!down) {
    if(!s->neutral) {s->neutral=1;s->neutral_since=now;}
    if((uint32_t)(now-s->neutral_since)>=80u)s->armed=1;
    return 0;
  }
  s->neutral=0;
  if(!s->armed)return 0;
  s->armed=0;
  return 1;
}
#endif
