"""Compile the production class-203 cadence model; no game data required."""
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def test_terminal_wait_all_caps(tmp_path):
    source = tmp_path / "model.c"
    binary = tmp_path / "model"
    source.write_text(r'''
#include <string.h>
#include "script_wait_model.h"
#include "effect_wait_policy.h"
static int phase_check(unsigned duration,unsigned cap){
    SpiderScriptWaitTrial p;
    unsigned phase;
    if(!spider_wait_trial_plan_for_cap(duration,cap,&p))return 0;
    for(phase=0;phase<cap;phase++){
        unsigned span=spider_wait_span_cap(p.adjusted,cap,phase);
        if(span<p.reference_span || span-p.reference_span>3)return 1;
    }
    return 0;
}
int main(void){
    unsigned cap,d;
    SpiderScriptWaitTrial p,q;
    for(d=1;d<=65535;d++){
        int a=spider_wait_trial_plan(d,&p);
        int b=spider_wait_trial_plan_for_cap(d,30,&q);
        if(a!=b || (a && memcmp(&p,&q,sizeof(p))))return 1;
    }
    for(cap=21;cap<=240;cap++){
        for(d=1;d<=65535;d++){
            unsigned ref=spider_wait_span(d,3);
            unsigned adjusted=ref+2-180/cap;
            int eligible=adjusted>=d && adjusted<=65535;
            if(spider_wait_trial_plan_for_cap(d,cap,&p)!=eligible)return 2;
            if(eligible && (p.reference_span!=ref || p.adjusted!=adjusted ||
                p.trial_span<p.reference_span || p.trial_span-p.reference_span>3))return 3;
        }
        /* Phase errors repeat every 60 elapsed ticks: all small
         * durations cover the period, plus the 16-bit boundary. */
        for(d=1;d<=70;d++)if(phase_check(d,cap))return 4;
        for(d=65500;d<=65535;d++)if(phase_check(d,cap))return 5;
    }
    for(d=1;d<=65535;d++){
        unsigned ref=spider_wait_span(d,3);
        if(spider_wait_trial_plan_for_cap(d,0,&p)!=(ref+2<=65535))return 6;
        if(ref+2<=65535 && (p.adjusted!=ref+2 || p.trial_span!=ref))return 7;
    }
    for(cap=1;cap<=20;cap++)
        if(spider_wait_trial_plan_for_cap(10,cap,&p)||spider_effect_wait_requested(cap))return 8;
    if(spider_wait_trial_plan_for_cap(10,241,&p)||
       spider_wait_trial_plan_for_cap(0,60,&p)||
       spider_wait_trial_plan_for_cap(65536,60,&p)||
       spider_wait_trial_plan_for_cap(10,60,0))return 9;
    if(!spider_wait_trial_plan_for_cap(10,60,&p)||p.adjusted!=17||p.trial_span!=18)return 10;
    if(!spider_wait_trial_plan_for_cap(10,120,&p)||p.adjusted!=19||p.trial_span!=18)return 11;
    /* Exercise the independent literal validator (no game asset). */
    {
        uint8_t bytes[32]={1,0,203,0};
        size_t command=0;uint32_t duration=0;
        bytes[8]=0xff;bytes[26]=0x80;bytes[27]=0x42;
        bytes[28]=10;bytes[31]=0x41;
        /* A malformed tiny node is rejected. */
        if(spider_wait_single_node(bytes,32,0,2,&command,&duration))return 12;
    }
    return 0;
}
''')
    subprocess.run(["cc", "-O2", "-std=c99", "-Wall", "-Wextra", "-Werror",
                    "-I", str(ROOT), str(source), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)


def test_native_tick_model_matches_explicit_updates():
    # Compare independently stepping native 60Hz time against rational
    # cap math, including zero-tick updates above 60 FPS.
    for cap in range(21, 241):
        for phase in (0, cap // 2, cap - 1):
            for duration in (1, 2, 3, 5, 10, 31, 120):
                remaining = max(duration - 2, 0)
                update = 0
                t = 0
                while remaining:
                    update += 1
                    now = (phase + update * 60) // cap
                    remaining = max(0, remaining - (now - t))
                    t = now
                actual = (phase + (update + 3) * 60) // cap
                threshold = max(duration - 2, 0)
                predicted_updates = ((threshold * cap - phase + 59) // 60
                                     if threshold else 0)
                assert actual == (phase + (predicted_updates + 3) * 60) // cap
