#ifndef SPIDER_EFFECT_WAIT_POLICY_H
#define SPIDER_EFFECT_WAIT_POLICY_H
/* Shared class-203/class-402 activation policy. The accepted FPSLimit domain is 0..240; zero means unlimited.
 * Keep caps <=20 native, and fail closed for an invalid unvalidated cap. */
static int spider_effect_wait_requested(unsigned fps_limit){
    return fps_limit==0u || (fps_limit>20u && fps_limit<=240u);
}
#endif
