#ifndef TEST_WINDOWS_H
#define TEST_WINDOWS_H
#include <stdint.h>
#include <string.h>
typedef int32_t LONG;
typedef uint32_t DWORD;
typedef int64_t LONGLONG;
typedef struct { LONGLONG QuadPart; } LARGE_INTEGER;
static LONGLONG mock_now=1;
static DWORD mock_thread=1;
static const char *mock_mode="1";
static const char *mock_trial="";
static int QueryPerformanceFrequency(LARGE_INTEGER *f){f->QuadPart=1000000;return 1;}
static int QueryPerformanceCounter(LARGE_INTEGER *f){f->QuadPart=mock_now;return 1;}
static DWORD GetEnvironmentVariableA(const char *n,char *s,DWORD c){const char *v=!strcmp(n,"SPIDERMAN2K1FIX_NATIVE_WAIT_TRIAL")?mock_trial:mock_mode;DWORD l=(DWORD)strlen(v);if(l>=c)return l+1;memcpy(s,v,l+1);return l;}
static DWORD GetCurrentThreadId(void){return mock_thread;}
static LONG InterlockedCompareExchange(volatile LONG *p,LONG a,LONG b){LONG o=*p;if(o==b)*p=a;return o;}
#endif
