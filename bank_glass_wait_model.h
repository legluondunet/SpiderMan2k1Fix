#ifndef SPIDER_BANK_GLASS_WAIT_MODEL_H
#define SPIDER_BANK_GLASS_WAIT_MODEL_H
#include <stdint.h>

/* Bank Approach glass: the retail script initializes a 50-update wait
 * and a 140-tick auxiliary wait. Class 402 decrements the former by one
 * per update; 0x404d6e ends BOTH waits when either expires.
 * Preserve the existing elapsed-time limit as the governing one at 30Hz.
 * This is not a general duration conversion or an asset rewrite. */
static int spider_bank_glass_wait_plan(uint32_t frames,uint32_t ticks,
    uint32_t movement,uint32_t *replacement){
    if(!replacement || frames!=50u || ticks!=140u || movement)return 0;
    *replacement=ticks;
    return 1;
}

/* Original on-disk node location in the two supported retail resources.
 * The loader relocates the offset table, not this node's contents. */
static int spider_bank_glass_node(uint32_t count,uint32_t *node,uint32_t *offset){
    if(!node || !offset)return 0;
    if(count==181u){*node=74u;*offset=0xe18u;return 1;}
    if(count==172u){*node=71u;*offset=0xc54u;return 1;}
    return 0;
}
#endif
