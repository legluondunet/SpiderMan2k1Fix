#ifndef SPIDER_PICKUP_SHADOW_TRACE_H
#define SPIDER_PICKUP_SHADOW_TRACE_H
/* Retained read helpers for authenticated named Shadow2 registry. All former
 * pickup snapshots, descriptor correlations and native byte dumps retired. */
#include <windows.h>
#include <stdint.h>
#include <string.h>

static int shadow_trace_read(uintptr_t address,void *out,SIZE_T length) {
  SIZE_T received=0;
  if(!address || !out || !length || address>UINTPTR_MAX-length)return 0;
  return ReadProcessMemory(GetCurrentProcess(),(LPCVOID)address,out,length,&received)
    && received==length;
}
static int shadow_trace_signature(uintptr_t address,const BYTE *bytes,SIZE_T n) {
  BYTE actual[32];
  return n<=sizeof(actual) && shadow_trace_read(address,actual,n) &&
      !memcmp(actual,bytes,n);
}

#endif
