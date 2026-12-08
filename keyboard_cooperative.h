#ifndef SPIDER_KEYBOARD_COOPERATIVE_H
#define SPIDER_KEYBOARD_COOPERATIVE_H

/* Retail DirectInput8 keyboard initializer, 0x501590.
 * CreateDevice(GUID_SysKeyboard) stores the device at 0x6B7A5C.
 * 0x5015DD..0x5015E8 computes flags = arg ? 0x15 : 0x06.
 * Force only the keyboard to foreground/nonexclusive (0x06) by
 * replacing the AND EAX,0x0F immediate with zero. No COM hooks.
 * Do not change mouse, joystick, bindings, polling or WndProc.
 * Called once by the SHA-verified core before native acquisition. */
static void SpiderKeyboardCooperative_Install(void (*logger)(const char *)){
    static const BYTE owner[]={
        0xa1,0x30,0x7a,0x6b,0x00,0x83,0xec,0x14,0x8b,0x08,0x56,
        0x6a,0x00,0x68,0x5c,0x7a,0x6b,0x00,0x68,0xe8,0xc9,0x53,0x00,
        0x50,0xff,0x51,0x0c
    };
    static const BYTE signature[]={
        0x8b,0x44,0x24,0x1c,0x8b,0x0d,0x5c,0x7a,0x6b,0x00,
        0xf7,0xd8,0x1b,0xc0,0x8b,0x11,0x83,0xe0,0x0f,0x83,0xc0,
        0x06,0x50,0xa1,0x60,0x7a,0x6b,0x00,0x50,0x51,0xff,0x52,0x34
    };
    static const BYTE caller[]={
        0x8b,0x15,0x8c,0x98,0xe0,0x02,0x6a,0x01,0xf7,0xd2,
        0x83,0xe2,0x01,0x52,0xe8,0x0b,0x70,0xff,0xff
    };
    BYTE *base=(BYTE*)GetModuleHandleA(NULL);
    BYTE *imm;
    DWORD old,ignored;
    if(!base || (uintptr_t)base!=0x400000u ||
       memcmp(base+0x101590u,owner,sizeof(owner)) ||
       memcmp(base+0x1015d3u,signature,sizeof(signature)) ||
       memcmp(base+0x10a572u,caller,sizeof(caller))){
        logger("KEYBOARD-COOP: REFUSED signature/layout mismatch; original keyboard unchanged");
        return;
    }
    /* If initialization has already begun, leave native device alone;
     * no late Unacquire/SetCooperativeLevel calls. */
    if(*(const DWORD*)(base+0x2b7a5cu)){
        logger("KEYBOARD-COOP: REFUSED keyboard already initialized; original keyboard unchanged");
        return;
    }
    imm=base+0x1015e5u;
    if(!VirtualProtect(imm,1,PAGE_EXECUTE_READWRITE,&old)){
        logger("KEYBOARD-COOP: REFUSED memory protection change failed");
        return;
    }
    *imm=0;
    if(!FlushInstructionCache(GetCurrentProcess(),imm,1)){
        *imm=0x0f;
        FlushInstructionCache(GetCurrentProcess(),imm,1);
        if(!VirtualProtect(imm,1,old,&ignored))
            logger("KEYBOARD-COOP: WARNING protection restore failed after rollback");
        logger("KEYBOARD-COOP: REFUSED instruction cache flush failed; rolled back");
        return;
    }
    if(!VirtualProtect(imm,1,old,&ignored))
        logger("KEYBOARD-COOP: WARNING original page protection restore failed");
    logger("KEYBOARD-COOP: ACTIVE keyboard foreground/nonexclusive flags=0x06; mouse/joystick untouched; multimedia field validation pending");
}
#endif
