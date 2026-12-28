#include "../../shadow_actor_projection.h"
#include <assert.h>
#include <stdio.h>
static void vertex(unsigned char *p,float x,float y,float z,uint32_t flags){
  float a[3]={x,y,z};memcpy(p,a,sizeof(a));memcpy(p+12,&flags,4);
}
static void face(unsigned char *p,uint16_t a,uint16_t b,uint16_t c,uint16_t d){
  uint16_t q[4]={a,b,c,d};memcpy(p+12,q,8);
}
int main(void){
  static SAGeometry g;
  uint8_t mask[SA_MASK_SIZE*SA_MASK_SIZE],alpha[SA_MASK_SIZE*SA_MASK_SIZE];
  SAProjection p;
  float m[16]={1,0,0,0,0,1,0,0,0,0,1,0,10,20,30,1};
  unsigned char v[4*16]={0},f[56]={0};
  int32_t corners[4][3]={{10*4096,0,30*4096},{14*4096,0,30*4096},{10*4096,0,34*4096},{14*4096,0,34*4096}};
  vertex(v,1,0,1,1);vertex(v+16,3,0,1,0);
  vertex(v+32,1,0,3,0);vertex(v+48,3,0,3,0);
  face(f,0,1,2,4);f[7]=3; /* UV-seam alias of vertex 3 */
  assert(sa_decode_part(&g,m,v,4,f,1,5));
  assert(g.nt==2&&g.nv==4&&g.ne==1&&g.vertices[0].x==11.f);
  assert(sa_project(&g,corners,mask,&p));
  assert(p.covered==4096u && p.border==0 && p.clipped==0 && !p.budget);
  sa_feather(mask,alpha);assert(alpha[64*SA_MASK_SIZE+64]==96u && alpha[0]==0u);
  assert(alpha[32*SA_MASK_SIZE+31]>0u && alpha[32*SA_MASK_SIZE+31]<96u);
  assert(fabsf(p.umin-.25f)<1e-5f && fabsf(p.umax-.75f)<1e-5f);
  vertex(v,0,0,0,2);vertex(v+16,3,0,1,0);
  vertex(v+32,1,0,3,0);vertex(v+48,3,0,3,0);
  face(f,0,1,2,3);
  assert(sa_decode_part(&g,m,v,4,f,1,4));
  assert(g.refs==1&&g.vertices[4].x==11.f&&g.vertices[4].z==31.f);
  assert(sa_project(&g,corners,mask,&p) && p.covered==4096u);
  /* Same quad geometry on a vertical wall; project by its own basis. */
  int32_t wall[4][3]={{10*4096,18*4096,30*4096},{14*4096,18*4096,30*4096},
    {10*4096,22*4096,30*4096},{14*4096,22*4096,30*4096}};
  assert(!sa_project(&g,wall,mask,&p)); /* perfectly edge on */
  vertex(v,0,0,0,0);vertex(v+16,4,0,0,0);
  vertex(v+32,0,4,0,0);vertex(v+48,4,4,0,0);
  memset(&g,0,sizeof(g));m[13]=18.f;
  assert(sa_decode_part(&g,m,v,4,f,1,4));assert(sa_project(&g,wall,mask,&p));
  assert(p.covered==SA_MASK_SIZE*SA_MASK_SIZE&&p.border>0);
  SAReceiverFit fit;
  /* Expansion maintains world size and creates a transparent feather margin. */
  g.vertices[0].x=8.f;g.vertices[2].x=8.f;g.vertices[1].x=15.f;g.vertices[3].x=15.f;
  assert(sa_project(&g,wall,mask,&p)&&p.clipped>0);
  assert(sa_project_expanded(&g,wall,mask,&p,&fit));
  assert(p.clipped==0 && p.border==0 && fit.u0<-.5f && fit.u1>1.25f);
  assert(fit.corners[0][0]<8*4096 && fit.corners[1][0]>15*4096);
  assert(fit.corners[0][2]==30*4096 && fit.corners[3][2]==30*4096);
  sa_feather(mask,alpha);assert(alpha[0]==0&&alpha[64*SA_MASK_SIZE+64]==96);
  g.vertices[0].x=-100.f;assert(!sa_project_expanded(&g,wall,mask,&p,&fit));
  /* Explicitly reject unresolved refs rather than inventing a vertex. */
  memset(&g,0,sizeof(g));vertex(v,0,0,0,2);
  assert(!sa_decode_part(&g,m,v,4,f,1,4)&&g.failed&&g.flags_refused);
  assert(!sa_project(&g,corners,mask,&p));
  puts("actor shadow: transforms, shared vertices, UV aliases, floor/wall mask and fallback OK");
}
