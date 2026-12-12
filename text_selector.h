#ifndef SPIDER_TEXT_SELECTOR_H
#define SPIDER_TEXT_SELECTOR_H

/* Pure controller selector policy, not a game hook.
 * 6x6 A-Z/0-9, plus three double-width bottom-row actions.
 * Native editor alone owns text, length, validation, sound and cancellation.
 * The caller supplies verified editor ownership, focus and a unique
 * nonzero session token which changes on editor or controller change. */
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
    unsigned session, cell, previous, armed;
} SpiderTextSelector;
typedef struct SpiderTextCommand {
    enum SpiderTextAction action;
    char character;
} SpiderTextCommand;

#define SPIDER_TEXT_CELL_SPACE 36u
#define SPIDER_TEXT_CELL_BACK 37u
#define SPIDER_TEXT_CELL_OK 38u

static inline void spider_text_reset(SpiderTextSelector *s) {
    s->session=0; s->cell=0; s->previous=0; s->armed=0;
}

static inline unsigned spider_text_move(unsigned cell,unsigned direction) {
    if(cell>SPIDER_TEXT_CELL_OK)return 0;
    if(cell<36u) {
        unsigned row=cell/6u, col=cell%6u;
        if(direction==SPIDER_TEXT_LEFT && col) --cell;
        if(direction==SPIDER_TEXT_RIGHT && col<5u) ++cell;
        if(direction==SPIDER_TEXT_UP && row) cell-=6u;
        if(direction==SPIDER_TEXT_DOWN)
            cell=row<5u?cell+6u:36u+col/2u;
    } else {
        if(direction==SPIDER_TEXT_LEFT && cell>36u) --cell;
        if(direction==SPIDER_TEXT_RIGHT && cell<38u) ++cell;
        if(direction==SPIDER_TEXT_UP) cell=30u+2u*(cell-36u);
    }
    return cell;
}

/* Do not autorepeat. Physical keyboard activity, multiple simultaneous
 * commands, unsupported bits and any owner change require neutral rearm.
 * No pending action is retained; the caller must deliver only the result
 * of this sample, at most once in the verified native editor iteration. */
static inline SpiderTextCommand spider_text_update(SpiderTextSelector *s,
    int eligible,unsigned session,unsigned held,int keyboard_activity) {
    SpiderTextCommand out={SPIDER_TEXT_NONE,0};
    unsigned edge;
    static const char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    if(!eligible || !session) {
        spider_text_reset(s);
        return out;
    }
    if(s->session!=session) {
        spider_text_reset(s);
        s->session=session;
    }
    if(s->cell>SPIDER_TEXT_CELL_OK) {
        s->cell=0; s->armed=0;
    }
    if(keyboard_activity || (held&~127u) || (held && (held&(held-1u)))) {
        s->armed=0; s->previous=held;
        return out;
    }
    if(!held) {
        s->armed=1; s->previous=0;
        return out;
    }
    edge=held&~s->previous;
    s->previous=held;
    if(!s->armed || !edge)return out;
    /* Require full release before another action, even if buttons change
     * directly without an intervening neutral sample. */
    s->armed=0;
    if(edge<=SPIDER_TEXT_RIGHT) {
        s->cell=spider_text_move(s->cell,edge);
    } else if(edge==SPIDER_TEXT_CANCEL) {
        out.action=SPIDER_TEXT_ABORT;
    } else if(edge==SPIDER_TEXT_DELETE) {
        out.action=SPIDER_TEXT_ERASE;
    } else if(edge==SPIDER_TEXT_SELECT) {
        if(s->cell<36u) {
            out.action=SPIDER_TEXT_INSERT; out.character=alphabet[s->cell];
        } else if(s->cell==SPIDER_TEXT_CELL_SPACE) {
            out.action=SPIDER_TEXT_INSERT; out.character=' ';
        } else if(s->cell==SPIDER_TEXT_CELL_BACK) {
            out.action=SPIDER_TEXT_ERASE;
        } else {
            out.action=SPIDER_TEXT_ACCEPT;
        }
    }
    return out;
}
#endif
