#ifndef SPIDER_SHADOW_ACTOR_LOG_H
#define SPIDER_SHADOW_ACTOR_LOG_H

/* Collect only the synchronous reports inside shadow_hd_finish_frame.
 * The ordinary logger still owns session setup, newlines and file lifetime.
 * Keep each focus timestamp at its original call site by opting out there.
 * The thread that wins the scope alone touches the block. Other threads
 * continue to log immediately, without waiting for the frame to end. */
static unsigned shadow_s8_log;
static volatile LONG shadow_log_owner;
static char shadow_log_block[16384];
static size_t shadow_log_used;

static int shadow_log_begin(void){
  if(!shadow_s8_log || !debug_log_enabled || focus_timeline_enabled)return 0;
  return InterlockedCompareExchange(&shadow_log_owner,(LONG)GetCurrentThreadId(),0)==0;
}
static void shadow_log_flush(void){
  if(shadow_log_used){
    /* log_line appends its own final newline, including for empty lines. */
    shadow_log_block[shadow_log_used-1u]='\0';
    log_line(shadow_log_block);
    shadow_log_used=0;
  }
}
static void shadow_log_line(const char *line){
  if(InterlockedCompareExchange(&shadow_log_owner,0,0)!=(LONG)GetCurrentThreadId()){
    log_line(line);
    return;
  }
  size_t n=strlen(line);
  if(n>=sizeof(shadow_log_block)-shadow_log_used)shadow_log_flush();
  if(n>=sizeof(shadow_log_block)){
    log_line(line);
    return;
  }
  memcpy(shadow_log_block+shadow_log_used,line,n);
  shadow_log_used+=n;
  shadow_log_block[shadow_log_used++]='\n';
}
static void shadow_log_end(void){
  shadow_log_flush();
  InterlockedExchange(&shadow_log_owner,0);
}
#endif
