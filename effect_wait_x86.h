#ifndef SPIDER_EFFECT_WAIT_X86_H
#define SPIDER_EFFECT_WAIT_X86_H
/* Native x86 CALL replacements. No prologue, no C calls, no allocation,
 * no extra process-memory reads. The caller owns ESI (actor) and EAX
 * (frame count or newly computed auxiliary duration).
 *
 * The original update (4691ef) debits one frame even when 404d6e
 * already debits elapsed ticks; the first clock to expire wins.
 * Keep the frame latch positive whenever the stationary tick clock
 * is running. The original elapsed helper clears both on expiry.
 * Otherwise execute the original DEC/MOV, including moving waits.
 * Flags are dead: the continuation tests [esi+218] before using them.
 */
static void __attribute__((naked,noinline)) spider_effect_wait_decrement(void){
    __asm__ volatile(
        "cmpw $402, 0x38(%esi)\n\t"
        "jne 1f\n\t"
        "testl %eax, %eax\n\t"
        "jle 1f\n\t"
        "cmpl $0, 0x2b4(%esi)\n\t"
        "jne 1f\n\t"
        "cmpl $0, 0x2b0(%esi)\n\t"
        "jle 1f\n\t"
        "ret\n"
        "1: decl %eax\n\t"
        "movl %eax, 0x230(%esi)\n\t"
        "ret\n\t");
}

/* Native extended stationary wait (406220): EDI is the signed
 * script operand, EAX is its native 2*F+40 tick limit. This branch
 * is already restricted by the game's own class/act checks.
 * Preserve the earlier 20Hz frame ceiling for short waits:
 * min(2*F+40, 3*(F+1)). Initialization is itself an elapsed update.
 * Generic stationary 2*F waits already satisfy this bound.
 * Only EAX (dead at the following XOR) and flags may change. */
static void __attribute__((naked,noinline)) spider_effect_wait_extended(void){
    __asm__ volatile(
        "pushl %ecx\n\t"
        "testl %edi, %edi\n\t"
        "jle 1f\n\t"
        "cmpl $32767, %edi\n\t"
        "ja 1f\n\t"
        "cmpl $0, 0x2b4(%esi)\n\t"
        "jne 1f\n\t"
        "leal 3(%edi,%edi,2), %ecx\n\t"
        "cmpl %ecx, %eax\n\t"
        "jbe 1f\n\t"
        "movl %ecx, %eax\n"
        "1: movl %eax, 0x2b0(%esi)\n\t"
        "popl %ecx\n\t"
        "ret\n\t");
}
#endif
