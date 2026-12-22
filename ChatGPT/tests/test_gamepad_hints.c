#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../gamepad_hint_policy.h"
int main(void){
    static const unsigned ps[4]={5,6,7,8},xbox[4]={1,2,3,4},nintendo[4]={2,1,4,3},
                          unknown[4]={0,0,0,0},mixed[4]={1,6,3,8};
    static const char *const labels[SPIDER_HINT_FAMILY_COUNT][7]={
        {"SOUTH","EAST","WEST","NORTH","LEFT SHOULDER","RIGHT SHOULDER","RIGHT TRIGGER"},
        {"CROSS","CIRCLE","SQUARE","TRIANGLE","L1","R1","R2"},
        {"A","B","X","Y","LB","RB","RT"},
        {"B","A","Y","X","L","R","ZR"}
    };
    char out[96];unsigned f,a;
    assert(spider_hint_family(ps,0)==SPIDER_HINT_PS);
    assert(spider_hint_family(xbox,0)==SPIDER_HINT_XBOX);
    assert(spider_hint_family(nintendo,0)==SPIDER_HINT_NINTENDO);
    assert(spider_hint_family(unknown,0x054c)==SPIDER_HINT_PS);
    assert(spider_hint_family(unknown,0x045e)==SPIDER_HINT_XBOX);
    assert(spider_hint_family(unknown,0x057e)==SPIDER_HINT_NINTENDO);
    assert(spider_hint_family(mixed,0x054c)==SPIDER_HINT_GENERIC);
    for(f=0;f<SPIDER_HINT_FAMILY_COUNT;++f)
        for(a=0;a<7u;++a)
            assert(!strcmp(spider_hint_label(f,0x10u<<a),labels[f][a]));
    assert(!spider_hint_label(99,0x200));
    assert(!spider_hint_label(SPIDER_HINT_PS,0));
    assert(!spider_hint_label(SPIDER_HINT_PS,0x60));
    assert(spider_hint_format(out,sizeof(out),"Action %s",spider_hint_label(SPIDER_HINT_PS,0x200),NULL));
    assert(!strcmp(out,"Action R1"));
    assert(spider_hint_format(out,sizeof(out),"Action %s and %s",spider_hint_label(SPIDER_HINT_PS,0x40),spider_hint_label(SPIDER_HINT_PS,0x20)));
    assert(!strcmp(out,"Action SQUARE and CIRCLE"));
    assert(!spider_hint_format(out,sizeof(out),"No token","R1",NULL));
    assert(!spider_hint_format(out,sizeof(out),"%s %s","R1",NULL));
    assert(!spider_hint_format(out,sizeof(out),"%s %d","R1","R2"));
    assert(!spider_hint_format(out,5,"Action %s","R1",NULL) && !out[0]);
    for(a=0;a<SPIDER_HINT_COUNT;++a)assert(spider_hint_slot(0x6b3914u+256u*a)==(int)a);
    assert(spider_hint_slot(0x6b3913u)<0);
    assert(spider_hint_slot(0x6b3915u)<0);
    assert(spider_hint_slot(0x6b3914u+9u*256u)<0);
    puts("PASS native hint slots, semantic bindings, controller families, bounded templates");
    return 0;
}
