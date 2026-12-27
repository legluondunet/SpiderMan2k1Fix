#ifndef SPIDERMAN2K1FIX_CONTROLLER_GUIDE_FOOTER_H
#define SPIDERMAN2K1FIX_CONTROLLER_GUIDE_FOOTER_H
/* Coordinates are native 512-unit menu coordinates, and the inputs
 * are measured advances at the current native font scale. */
typedef struct {
  int toggle_button,toggle_action,return_button,return_action;
} SpiderGuideFooterLayout;
static inline int spider_guide_footer_layout(
    int south,int toggle,int east,int back,int space,SpiderGuideFooterLayout *out) {
  const int gap=48;
  int total;
  if(!out || south<1 || south>464 || toggle<1 || toggle>464 ||
     east<1 || east>464 || back<1 || back>464 || space<0 || space>32)
    return 0;
  if(space<4)space=4;
  total=south+toggle+east+back+2*space+gap;
  if(total>464)return 0;
  out->toggle_button=(512-total)/2;
  out->toggle_action=out->toggle_button+south+space;
  out->return_button=out->toggle_action+toggle+gap;
  out->return_action=out->return_button+east+space;
  return 1;
}
#endif
