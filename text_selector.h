#ifndef SPIDER_TEXT_SELECTOR_H
#define SPIDER_TEXT_SELECTOR_H

/* Dreamcast-style two rows of 13 letters, three central actions.
 * Native keyboard retains digit support. Only directions autorepeat;
 * text edits, accept and cancel remain one-shot, neutral-armed. */
#include <stdint.h>
enum SpiderTextButton {
    SPIDER_TEXT_UP=1u, SPIDER_TEXT_DOWN=2u, SPIDER_TEXT_LEFT=4u,
    SPIDER_TEXT_RIGHT=8u, SPIDER_TEXT_SELECT=16u, SPIDER_TEXT_CANCEL=32u,
    SPIDER_TEXT_DELETE=64u
};
enum SpiderTextAction {
    SPIDER_TEXT_NONE=0, SPIDER_TEXT_INSERT, SPIDER_TEXT_ERASE,
    SPIDER_TEXT_ACCEPT, SPIDER_TEXT_ABORT
};
typedef struct SpiderTextSelector {
    unsigned session, cell, previous, armed, column, repeating;
    uint32_t repeat_at;
} SpiderTextSelector;
typedef struct SpiderTextCommand {
    enum SpiderTextAction action;
    char character;
} SpiderTextCommand;

#define SPIDER_TEXT_CELL_SPACE 26u
#define SPIDER_TEXT_CELL_BACK 27u
#define SPIDER_TEXT_CELL_OK 28u
#define SPIDER_TEXT_REPEAT_DELAY 350u
#define SPIDER_TEXT_REPEAT_PERIOD 85u

static inline void spider_text_reset(SpiderTextSelector *s) {
    s->session=0; s->cell=0; s->previous=0; s->armed=0;
    s->column=0; s->repeating=0; s->repeat_at=0;
}

static inline unsigned spider_text_move(unsigned cell,unsigned direction,unsigned *column) {
    if(cell>SPIDER_TEXT_CELL_OK){*column=0;return 0;}
    if(cell<26u) {
        unsigned row=cell/13u,col=cell%13u;
        if(direction==SPIDER_TEXT_LEFT)col=(col+12u)%13u;
        if(direction==SPIDER_TEXT_RIGHT)col=(col+1u)%13u;
        *column=col;
        if(direction==SPIDER_TEXT_UP && row)return col;
        if(direction==SPIDER_TEXT_DOWN)return row?SPIDER_TEXT_CELL_SPACE:13u+col;
        return row*13u+col;
    }
    if(direction==SPIDER_TEXT_UP)
        return cell==SPIDER_TEXT_CELL_SPACE?13u+(*column<13u?*column:6u):cell-1u;
    if(direction==SPIDER_TEXT_DOWN && cell<SPIDER_TEXT_CELL_OK)return cell+1u;
    return cell;
}

/* Monotonic millisecond clock (wrap-safe within half the tick range).
 * No catch-up bursts after a slow frame; no repeat of edit or action keys.
 * Conflicts, physical keyboard and owner/focus loss disarm repeat. */
static inline SpiderTextCommand spider_text_update(SpiderTextSelector *s,
    int eligible,unsigned session,unsigned held,int keyboard_activity,uint32_t now) {
    SpiderTextCommand out={SPIDER_TEXT_NONE,0};
    unsigned edge;
    if(!eligible || !session) {
        spider_text_reset(s);return out;
    }
    if(s->session!=session) {
        spider_text_reset(s);s->session=session;
    }
    if(s->cell>SPIDER_TEXT_CELL_OK) {
        s->cell=0;s->armed=0;s->repeating=0;
    }
    if(keyboard_activity || (held&~127u) || (held && (held&(held-1u)))) {
        s->armed=0;s->previous=held;s->repeating=0;return out;
    }
    if(!held) {
        s->armed=1;s->previous=0;s->repeating=0;return out;
    }
    if(s->repeating && held==s->previous && held<=SPIDER_TEXT_RIGHT) {
        if((uint32_t)(now-s->repeat_at)<0x80000000u) {
            s->cell=spider_text_move(s->cell,held,&s->column);
            s->repeat_at=now+SPIDER_TEXT_REPEAT_PERIOD;
        }
        return out;
    }
    edge=held&~s->previous;
    s->previous=held;
    s->repeating=0;
    if(!s->armed || !edge)return out;
    s->armed=0;
    if(edge<=SPIDER_TEXT_RIGHT) {
        s->cell=spider_text_move(s->cell,edge,&s->column);
        s->repeating=1;s->repeat_at=now+SPIDER_TEXT_REPEAT_DELAY;
    } else if(edge==SPIDER_TEXT_CANCEL) {
        out.action=SPIDER_TEXT_ABORT;
    } else if(edge==SPIDER_TEXT_DELETE) {
        out.action=SPIDER_TEXT_ERASE;
    } else if(edge==SPIDER_TEXT_SELECT) {
        if(s->cell<26u) {
            out.action=SPIDER_TEXT_INSERT;out.character=(char)('A'+s->cell);
        } else if(s->cell==SPIDER_TEXT_CELL_SPACE) {
            out.action=SPIDER_TEXT_INSERT;out.character=' ';
        } else if(s->cell==SPIDER_TEXT_CELL_BACK) {
            out.action=SPIDER_TEXT_ERASE;
        } else out.action=SPIDER_TEXT_ACCEPT;
    }
    return out;
}
#endif
