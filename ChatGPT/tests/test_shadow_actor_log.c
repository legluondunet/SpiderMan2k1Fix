/* Host-side checks of the scoped shadow report writer. No game data. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef int32_t LONG;
static LONG thread_id=10;
static LONG GetCurrentThreadId(void){return thread_id;}
static LONG InterlockedCompareExchange(volatile LONG *p,LONG value,LONG test){
  LONG old=*p;
  if(old==test)*p=value;
  return old;
}
static void InterlockedExchange(volatile LONG *p,LONG value){*p=value;}
static int debug_log_enabled,focus_timeline_enabled;
static char output[65536];
static size_t used,writes;
static void log_line(const char *s){
  if(!debug_log_enabled)return;
  int n=snprintf(output+used,sizeof(output)-used,"%s\n",s);
  assert(n>0 && (size_t)n<sizeof(output)-used);
  used+=(size_t)n;
  ++writes;
}
#include "../../shadow_actor_log.h"

int main(void){
  shadow_s8_log=1;
  assert(!shadow_log_begin());
  shadow_log_line("disabled");
  assert(!writes);
  debug_log_enabled=1;
  shadow_s8_log=0;
  assert(!shadow_log_begin());
  shadow_log_line("legacy");
  assert(writes==1);
  shadow_s8_log=1;
  focus_timeline_enabled=1;
  assert(!shadow_log_begin());
  shadow_log_line("timeline");
  assert(writes==2);
  focus_timeline_enabled=0;
  assert(shadow_log_begin());
  shadow_log_end();
  assert(writes==2);
  assert(shadow_log_begin());
  shadow_log_line("first");
  shadow_log_line("");
  thread_id=11;
  assert(!shadow_log_begin());
  shadow_log_line("other thread");
  assert(writes==3);
  thread_id=10;
  assert(!shadow_log_begin());
  shadow_log_line("100% done");
  assert(writes==3);
  shadow_log_end();
  assert(writes==4);
  shadow_log_line("outside");
  assert(writes==5);
  assert(!strcmp(output,"legacy\ntimeline\nother thread\nfirst\n\n100% done\noutside\n"));

  /* Exact capacity, overflow, oversized line, then a smaller final record. */
  char line[sizeof(shadow_log_block)+1];
  used=writes=0;
  assert(shadow_log_begin());
  memset(line,'a',sizeof(line));
  line[sizeof(line)-2]=0;
  shadow_log_line(line);
  assert(!writes);
  shadow_log_line("x");
  assert(writes==1 && used==sizeof(shadow_log_block));
  assert(!memcmp(output,line,used-1) && output[used-1]=='\n');
  line[sizeof(line)-2]='b';
  line[sizeof(line)-1]=0;
  shadow_log_line(line);
  assert(writes==3 && !memcmp(output+sizeof(shadow_log_block),"x\n",2));
  assert(!memcmp(output+sizeof(shadow_log_block)+2,line,sizeof(line)-1));
  shadow_log_line("end");
  shadow_log_end();
  assert(writes==4 && !strcmp(output+used-5,"\nend\n"));
  assert(!shadow_log_owner && !shadow_log_used);
  return 0;
}
