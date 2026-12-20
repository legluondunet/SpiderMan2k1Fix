#ifndef SPIDER_NATIVE_TEXT_ENTRY_API_H
#define SPIDER_NATIVE_TEXT_ENTRY_API_H
#include <windows.h>
#include <stdint.h>
/* Experimental CHEATS and SAVE NAME owner; no effect unless the exact editor
 * call wrappers were installed by the diagnostic build. Game thread only. */
int SpiderTextEntry_Active(void);
void SpiderTextEntry_ResetPad(void);
void SpiderTextEntry_StagePad(HWND hwnd,uint32_t id,unsigned held);
#endif
