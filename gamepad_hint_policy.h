#ifndef SPIDER_GAMEPAD_HINT_POLICY_H
#define SPIDER_GAMEPAD_HINT_POLICY_H
/* Display policy only. The native action masks match the existing SDL3
 * keyboard bridge's seven contiguous semantic gameplay actions. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "sdl3_controller_profile.h"
enum SpiderHintFamily { SPIDER_HINT_GENERIC, SPIDER_HINT_PS, SPIDER_HINT_XBOX,
                        SPIDER_HINT_NINTENDO, SPIDER_HINT_FAMILY_COUNT };
#define SPIDER_HINT_COUNT 9u
#define SPIDER_HINT_CAPACITY 96u
static inline unsigned spider_hint_family(const unsigned labels[4],uint16_t vendor) {
    if(labels){
        if(labels[0]==5 && labels[1]==6 && labels[2]==7 && labels[3]==8)return SPIDER_HINT_PS;
        if(labels[0]==1 && labels[1]==2 && labels[2]==3 && labels[3]==4)return SPIDER_HINT_XBOX;
        if(labels[0]==2 && labels[1]==1 && labels[2]==4 && labels[3]==3)return SPIDER_HINT_NINTENDO;
        if(labels[0] || labels[1] || labels[2] || labels[3])return SPIDER_HINT_GENERIC;
    }
    if(vendor==0x054cu)return SPIDER_HINT_PS;
    if(vendor==0x045eu)return SPIDER_HINT_XBOX;
    if(vendor==0x057eu)return SPIDER_HINT_NINTENDO;
    return SPIDER_HINT_GENERIC;
}
static inline const char *spider_hint_label(unsigned family,unsigned native_mask) {
    static const char *const face[SPIDER_HINT_FAMILY_COUNT][4]={
        {"SOUTH","EAST","WEST","NORTH"},
        {"CROSS","CIRCLE","SQUARE","TRIANGLE"},
        {"A","B","X","Y"},
        {"B","A","Y","X"}
    };
    static const char *const shoulder[SPIDER_HINT_FAMILY_COUNT][2]={
        {"LEFT SHOULDER","RIGHT SHOULDER"},{"L1","R1"},{"LB","RB"},{"L","R"}
    };
    static const char *const trigger[SPIDER_HINT_FAMILY_COUNT][2]={
        {"LEFT TRIGGER","RIGHT TRIGGER"},{"L2","R2"},{"LT","RT"},{"ZL","ZR"}
    };
    SpiderSDL3ControllerProfile p;
    SpiderSDL3Binding b;
    unsigned action;
    if(family>=SPIDER_HINT_FAMILY_COUNT)return NULL;
    for(action=0;action<7u;++action)
        if(native_mask==(0x10u<<action))break;
    if(action==7u)return NULL;
    /* The canonical default profile is model-independent. No real device
     * is created, and no stored configuration is modified here. */
    if(!spider_sdl3_profile_default(&p,1u,1u))return NULL;
    b=p.actions[action];
    if(b.kind==SPIDER_SDL3_BIND_BUTTON){
        if(b.index<4u)return face[family][b.index];
        if(b.index==9u || b.index==10u)return shoulder[family][b.index-9u];
    }
    if(b.kind==SPIDER_SDL3_BIND_TRIGGER &&
       (b.index==SPIDER_SDL3_AXIS_LT || b.index==SPIDER_SDL3_AXIS_RT))
        return trigger[family][b.index-SPIDER_SDL3_AXIS_LT];
    return NULL;
}
/* Only a known native %s template is accepted. No printf interpretation
 * of game text, no mutation or truncation of an unknown template. */
static inline int spider_hint_format(char *out,size_t cap,const char *fmt,
                                      const char *first,const char *second) {
    const char *args[2]={first,second};size_t n=0;unsigned used=0;
    if(!out || !cap)return 0;
    out[0]=0;
    if(!fmt || !first)return 0;
    while(*fmt){
        if(*fmt=='%'){
            const char *value;size_t len;
            if(fmt[1]!='s' || used>=2u || !args[used])goto fail;
            value=args[used++];len=strlen(value);
            if(len>=cap-n)goto fail;
            memcpy(out+n,value,len);n+=len;fmt+=2;
        }else{
            if(n+1u>=cap)goto fail;
            out[n++]=*fmt++;
        }
    }
    if(used!=(second?2u:1u))goto fail;
    out[n]=0;return 1;
fail:
    out[0]=0;return 0;
}
/* The native script formatter stores one message per 256-byte slot; the
 * creation call retains this pointer. Reject interior/non-table strings. */
static inline int spider_hint_slot(uintptr_t text){
    const uintptr_t base=0x6b3914u;
    uintptr_t offset;
    if(text<base)return -1;
    offset=text-base;
    if(offset>=SPIDER_HINT_COUNT*256u || offset%256u)return -1;
    return (int)(offset/256u);
}
#endif
