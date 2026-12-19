#ifndef SPIDER_TEXT_EDITOR_ADAPTER_H
#define SPIDER_TEXT_EDITOR_ADAPTER_H
#include "text_selector.h"

/* Pure editor-local command delivery model. No hooks or native writes.
 * A caller must verify the live editor and its input-update boundary,
 * inspect the physical keyboard's fresh edges BEFORE preparing a command,
 * and resolve the complete effective native scan-to-label map.
 * A ticket is valid for exactly one editor session and one iteration. */
#define SPIDER_TEXT_LABEL_COUNT 38u
#define SPIDER_TEXT_CONFIRM_MASK 0x10010u
#define SPIDER_TEXT_CANCEL_MASK 0x20220u
typedef struct SpiderTextEditorMap {
    unsigned scans[SPIDER_TEXT_LABEL_COUNT]; /* A-Z, 0-9, SPACE, BACK */
} SpiderTextEditorMap;
typedef struct SpiderTextEditorAdapter {
    unsigned session, iteration, scan, mask, pending;
} SpiderTextEditorAdapter;

static inline void spider_text_editor_clear(SpiderTextEditorAdapter *a) {
    a->session=0; a->iteration=0; a->scan=0; a->mask=0; a->pending=0;
}

static inline int spider_text_editor_map_valid(const SpiderTextEditorMap *m) {
    unsigned i,j;
    if(!m)return 0;
    for(i=0;i<SPIDER_TEXT_LABEL_COUNT;i++) {
        if(!m->scans[i] || m->scans[i]>255u)return 0;
        for(j=0;j<i;j++)if(m->scans[i]==m->scans[j])return 0;
    }
    return 1;
}

/* Once per editor iteration, after native input sampling. A repeated
 * prepare for the same ticket must not rearm a consumed command.
 * Losing eligibility invalidates the entire ticket; the caller must use
 * a new session on reentry, focus recovery or controller owner changes. */
static inline void spider_text_editor_prepare(SpiderTextEditorAdapter *a,
    int eligible,unsigned session,unsigned iteration,int keyboard_activity,
    const SpiderTextEditorMap *map,SpiderTextCommand command) {
    unsigned index;
    if(!eligible || !session || !iteration) {
        spider_text_editor_clear(a);return;
    }
    if(a->session==session && a->iteration==iteration) {
        if(keyboard_activity)a->pending=0;
        return;
    }
    spider_text_editor_clear(a);
    a->session=session; a->iteration=iteration;
    if(keyboard_activity || !spider_text_editor_map_valid(map))return;
    if(command.action==SPIDER_TEXT_ACCEPT || command.action==SPIDER_TEXT_ABORT) {
        a->mask=command.action==SPIDER_TEXT_ACCEPT?
            SPIDER_TEXT_CONFIRM_MASK:SPIDER_TEXT_CANCEL_MASK;
        a->pending=1;return;
    }
    if(command.action==SPIDER_TEXT_ERASE)index=37u;
    else if(command.action==SPIDER_TEXT_INSERT) {
        if(command.character>='A' && command.character<='Z')
            index=(unsigned)(command.character-'A');
        else if(command.character>='0' && command.character<='9')
            index=26u+(unsigned)(command.character-'0');
        else if(command.character==' ')index=36u;
        else return;
    } else return;
    a->scan=map->scans[index];
    a->pending=1;
}

static inline int spider_text_editor_matches(SpiderTextEditorAdapter *a,
    int eligible,unsigned session,unsigned iteration) {
    if(!eligible || !session || !iteration || a->session!=session ||
       a->iteration!=iteration) {
        spider_text_editor_clear(a);return 0;
    }
    return a->pending!=0;
}

/* Only the authenticated 0x48E032 reader call may use this result.
 * Always invoke the original reader first. Preserve its return value.
 * Any native fresh input cancels a pending controller action. */
static inline int spider_text_editor_key_result(SpiderTextEditorAdapter *a,
    int eligible,unsigned session,unsigned iteration,unsigned scan,
    int fresh,int original) {
    if(!spider_text_editor_matches(a,eligible,session,iteration))return original;
    if(original){a->pending=0;return original;}
    if(fresh!=1 || a->mask || scan!=a->scan)return original;
    a->pending=0;return 1;
}

/* Only the two authenticated confirm/cancel calls may use this result.
 * A character cannot also trigger confirmation or cancellation. */
static inline int spider_text_editor_action_result(SpiderTextEditorAdapter *a,
    int eligible,unsigned session,unsigned iteration,unsigned mask,
    int arg2,int arg3,int original) {
    if(!spider_text_editor_matches(a,eligible,session,iteration))return original;
    if(original){a->pending=0;return original;}
    if(arg2!=1 || arg3!=1 || !a->mask || mask!=a->mask)return original;
    a->pending=0;return 1;
}
#endif
