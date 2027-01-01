/* Phase C: derive world-space triangles and a bounded runtime-only mask.
 * No texture replacement yet. No asset data in the diagnostic output. */
#include "shadow_actor_projection.h"
static unsigned shadow_projection_mode; /* 1 sampled trace; 2 visual trial */
static uintptr_t shadow_visual_original_quad;
static uint32_t shadow_visual_quad_copy[0x84u/4u];
static LONG shadow_visual_quad_flip=-1;
static int shadow_projection_active_frame(LONG flip){
  return shadow_projection_mode && flip>=0 && (shadow_projection_mode==2u || flip%60==59);
}
#if defined(__i386__)
static int shadow_visual_install(void);
#endif
static SAGeometry shadow_projection_mesh[SHADOW_MESH_ACTORS];
static uint8_t shadow_projection_mask[SA_MASK_SIZE*SA_MASK_SIZE],shadow_projection_alpha[SA_MASK_SIZE*SA_MASK_SIZE];
enum { SA_QUEUE_CAP=0x3c00, SA_QUAD_CAP=128 };
typedef struct {uint32_t quad,material,count,seq;LONG flip;} SAQueueEntry;
typedef struct {uint32_t quad,first_seq,last_seq;unsigned submitted,drawn;} SAQuadEntry;
static SAQueueEntry shadow_projection_queue[SA_QUEUE_CAP];
static SAQuadEntry shadow_projection_quads[SA_QUAD_CAP];
static LONG shadow_projection_queue_flip=-1;
static unsigned shadow_projection_quad_count,shadow_projection_draw_miss;
static uint32_t shadow_projection_sequence,shadow_projection_mesh_seq[SHADOW_MESH_ACTORS];
static SAQuadEntry *shadow_projection_quad(uint32_t q){
  unsigned i;
  for(i=0;i<shadow_projection_quad_count;++i)if(shadow_projection_quads[i].quad==q)return &shadow_projection_quads[i];
  if(i>=SA_QUAD_CAP)return NULL;
  ++shadow_projection_quad_count;
  memset(&shadow_projection_quads[i],0,sizeof(shadow_projection_quads[i]));
  shadow_projection_quads[i].quad=q;return &shadow_projection_quads[i];
}
static void shadow_projection_queue_epoch(LONG flip){
  if(shadow_projection_queue_flip==flip)return;
  shadow_projection_queue_flip=flip;
  shadow_projection_quad_count=shadow_projection_draw_miss=0;
}
/* render_fast_init checks the entire static queue in the pinned image.
 * The header itself must still be read fresh for each new submission. */
static inline int shadow_projection_read_header(uint32_t idx,uint32_t header[4]){
  const size_t bytes=4u*sizeof(*header);
  if(idx>=SA_QUEUE_CAP || idx>=SPIDER_MENUBG43_RECORD_CAP ||
     SPIDER_MENUBG43_RECORD_STRIDE<bytes)return 0;
  const uintptr_t record=(uintptr_t)SPIDER_MENUBG43_RECORD_BASE+
                         (uintptr_t)idx*SPIDER_MENUBG43_RECORD_STRIDE;
  if(!render_fast_queue_ready)return shadow_trace_read(record,header,bytes);
  memcpy(header,(const void*)record,bytes);return 1;
}
static void shadow_projection_submit(uintptr_t quad,uint32_t first,uint32_t last){
  LONG flip=InterlockedCompareExchange(&flip_count,0,0);
  uint32_t vtable,header[4];
  SAQuadEntry *q;
  if(quad==(uintptr_t)shadow_visual_quad_copy && shadow_visual_quad_flip==flip)
    quad=shadow_visual_original_quad;
  else if(shadow_projection_mode==2u && flip%120!=119)return;
  if(!shadow_projection_active_frame(flip) ||
     GetCurrentThreadId()!=shadow_mesh_thread || last<=first || last-first>4u ||
     last>SA_QUEUE_CAP || !spider_shadow_addr((uint32_t)quad,4) ||
     !shadow_trace_read(quad,&vtable,4) || vtable!=0x53b35cu)return;
  shadow_projection_queue_epoch(flip);
  q=shadow_projection_quad((uint32_t)quad);if(!q)return;
  q->last_seq=++shadow_projection_sequence;
  if(!q->first_seq)q->first_seq=q->last_seq;
  for(uint32_t idx=first;idx<last;++idx){
    if(!shadow_projection_read_header(idx,header) ||
       header[3]<3u || header[3]>8u)continue;
    shadow_projection_queue[idx]=(SAQueueEntry){(uint32_t)quad,header[1],header[3],q->last_seq,flip};
    ++q->submitted;
  }
}
static void shadow_projection_draw(LONG flip,uint32_t idx,uint32_t material,uint32_t count){
  SAQueueEntry *e;
  SAQuadEntry *q;
  if(!shadow_projection_active_frame(flip) || idx>=SA_QUEUE_CAP)return;
  shadow_projection_queue_epoch(flip);
  e=&shadow_projection_queue[idx];
  if(e->flip!=flip || !e->quad || e->material!=material || e->count!=count){
    if(shadow_projection_mode!=2u || flip%120==119)++shadow_projection_draw_miss;
    return;
  }
  q=shadow_projection_quad(e->quad);
  if(q)++q->drawn;else ++shadow_projection_draw_miss;
}
#if defined(__i386__)
static int shadow_projection_preflight(void){
  static const BYTE exports0[]={0xc7,0x05,0x1c,0x86,0x62,0x00,0xb8,0x4f,0x65,0x00,0xc7,0x05,0xcc,0xf5,0x64,0x00,0x28,0x8e,0x65,0x00};
  static const BYTE reference[]={0x8b,0x06,0xa8,0x02,0x89,0x44,0x24,0x10,0x74,0x3a,0x8b,0x0d,0x1c,0x86,0x62,0x00,0x33,0xd2,0x8a,0x54,0x24,0x12};
  static const BYTE exports1[]={0xf6,0x06,0x01,0x74,0x2d,0x8b,0xc1,0x8b,0x0d,0xcc,0xf5,0x64,0x00,0x89,0x01,0xa1,0xcc,0xf5,0x64,0x00};
  static const BYTE face[]={0x8b,0x44,0x24,0x28,0x66,0x8b,0x00,0x66,0x85,0xc0,0x66,0x89,0x07,0x7d,0x0b,0x25,0xff,0x7f,0x00,0x00};
  static const BYTE queue[]={0xa1,0xf4,0x08,0xac,0x00,0x83,0xec,0x08,0x3d,0x00,0x3c,0x00,0x00,0x7c,0x0a,0x40,0xa3,0xf4,0x08,0xac,0x00,0x83,0xc4,0x08,0xc3};
  return shadow_trace_signature(0x4750b8u,exports0,sizeof(exports0)) &&
    shadow_trace_signature(0x4771edu,reference,sizeof(reference)) &&
    shadow_trace_signature(0x47748au,exports1,sizeof(exports1)) &&
    shadow_trace_signature(0x4778a2u,face,sizeof(face)) &&
    shadow_trace_signature(0x5071b0u,queue,sizeof(queue));
}
#endif
static void shadow_projection_new_frame(void){
  if(shadow_projection_mode){
    for(unsigned i=0;i<SHADOW_MESH_ACTORS;++i){
      SAGeometry *g=&shadow_projection_mesh[i];
      memset(&g->nv,0,sizeof(*g)-offsetof(SAGeometry,nv));
    }
    memset(shadow_projection_mesh_seq,0,sizeof(shadow_projection_mesh_seq));
  }
}
/* The render-thread observer consumes each part synchronously. Keep the
 * vertex and face scratch space together, off the hook's stack. The
 * native loader (43158e..4315a3) normally packs faces just after the
 * original vertices, before any UV-seam aliases are counted. */
static unsigned char shadow_projection_records[SA_PART_VERT_CAP*16u + SA_TRI_CAP/2u*56u];
static unsigned shadow_projection_joined_reads;
static int shadow_projection_read_prepared(uint32_t stream,unsigned nv,uint32_t face_stream,
    unsigned nf,const unsigned char **joined_faces){
  *joined_faces=NULL;
  if(!nv || nv>SA_PART_VERT_CAP || !spider_shadow_addr(stream,nv*16u))return 0;
  const unsigned bytes=nv*16u;
  /* The two checked ranges must abut exactly. Never read a gap or
   * assume that the expanded vertex count describes physical storage.
   * On a failed/partial copy, retry both original reads independently. */
  if(shadow_projection_mode && nf && nf<=SA_TRI_CAP/2u &&
     face_stream==stream+bytes && spider_shadow_addr(face_stream,nf*56u) &&
     shadow_trace_read(stream,shadow_projection_records,bytes+nf*56u)){
    *joined_faces=shadow_projection_records+bytes;
    ++shadow_projection_joined_reads;
    return 1;
  }
  return shadow_trace_read(stream,shadow_projection_records,bytes);
}
static void shadow_projection_part(unsigned owner_index,unsigned path,uint32_t face_stream,uint32_t prepared_nv,
    const uint32_t m[16],const unsigned char *joined_faces,unsigned nv,unsigned nf){
  unsigned char *face_data=shadow_projection_records+SA_PART_VERT_CAP*16u;
  float matrix[16];
  SAGeometry *g;
  if(!shadow_projection_mode || owner_index>=SHADOW_MESH_ACTORS)return;
  g=&shadow_projection_mesh[owner_index];
  shadow_projection_mesh_seq[owner_index]=++shadow_projection_sequence;
  if(g->failed)return;
  if(path || !nf || nf>SA_TRI_CAP/2u ||
     !spider_shadow_addr(face_stream,nf*56u) ||
     (!joined_faces && !shadow_trace_read(face_stream,face_data,nf*56u))){
    ++g->failed;return;
  }
  memcpy(matrix,m,sizeof(matrix));
  sa_decode_part(g,matrix,shadow_projection_records,nv,joined_faces?joined_faces:face_data,nf,prepared_nv);
}
static void shadow_projection_report(LONG flip,const SpiderShadowReceiverSample *s,
    const ShadowMeshActor *a,unsigned owner_index){
  SAProjection p={0};
  SAGeometry *g=&shadow_projection_mesh[owner_index];
  int ok=0;
  char line[640];
  unsigned submit=0,drawn=0,queue_after_mesh=0,alpha_sum=0,alpha_peak=0;
  if(!shadow_projection_mode)return;
  if(!g->failed && !a->refused && !a->duplicate && g->parts==s->parts &&
     a->valid_stream==s->parts && a->finite_matrix==s->parts)
    ok=sa_project(g,s->corners,shadow_projection_mask,&p);
  if(ok){
    sa_feather(shadow_projection_mask,shadow_projection_alpha);
    for(unsigned i=0;i<sizeof(shadow_projection_alpha);++i){
      unsigned a8=shadow_projection_alpha[i];alpha_sum+=a8;if(a8>alpha_peak)alpha_peak=a8;
    }
  }
  if(shadow_projection_queue_flip==flip){
    for(unsigned i=0;i<shadow_projection_quad_count;++i)if(shadow_projection_quads[i].quad==s->quad){
      const SAQuadEntry *q=&shadow_projection_quads[i];
      submit=q->submitted;drawn=q->drawn;
      queue_after_mesh=q->first_seq>shadow_projection_mesh_seq[owner_index];break;
    }
  }
  snprintf(line,sizeof(line),"SHADOW-PROJECTION: flip=%ld owner=%08lX kind=%u resource=%u complete=%u parts=%u/%u vertices=%u triangles=%u refs=%u exports=%u refusal=%u flags=%u faces=%u disabled=%u mask=%u covered=%u border=%u outside=%u raster-tris=%u uv=(%.4g,%.4g)..(%.4g,%.4g) plane-error=%.4g work=%u budget=%u alpha-sum=%u alpha-peak=%u queue-submit=%u queue-draw=%u queue-after-mesh=%u",
    (long)flip,(unsigned long)s->owner,s->kind,s->resource,g->parts==s->parts && !g->failed,
    g->parts,s->parts,g->nv,g->nt,g->refs,g->ne,g->failed,g->flags_refused,g->face_refused,g->disabled,
    ok,p.covered,p.border,p.clipped,p.triangles,p.umin,p.vmin,p.umax,p.vmax,p.plane_error,p.work,p.budget,alpha_sum,alpha_peak,submit,drawn,queue_after_mesh);
  log_line(line);
}
