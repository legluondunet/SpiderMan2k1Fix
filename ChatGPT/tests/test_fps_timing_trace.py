"""Static contract for #152 read-only timing reconnaissance."""
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]

def test_timing_trace_signature_gated_and_passive():
    h=(ROOT/"fps_timing_trace.h").read_text()
    m=(ROOT/"spiderman2k1fix.c").read_text()
    for addr in ("0x455e62u","0x4de770u","0x4dec2bu","0x4e5d2bu","0x460ed0u"):
        assert "fps_timing_sig("+addr in h
    for addr in ("0x68285cu","0x6b4668u","0x6b4ca0u","0x5fae98u","0x60cfb0u"):
        assert "fps_timing_read("+addr in h
    for forbidden in ("WriteProcessMemory(", "VirtualProtect(", "VirtualAlloc(", "Sleep(", "SpiderFrameLimiter_"):
        assert forbidden not in h
    assert "fps_timing_reports>=FPS_TIMING_LIMIT" in h
    assert "fps_timing_thread!=GetCurrentThreadId()" in h
    assert 'GetPrivateProfileIntA("Debug","FPSTimingTrace",0,ini)==1' in m
    assert "if(fps_timing_enabled || fps_timing_script_trial)" in m
    assert m.index("SpiderFPSTiming_OnFlip(count,") < m.index("SpiderFrameLimiter_Wait(&g_frame_limiter);")
    assert "FPSTimingTrace=" not in (ROOT/"ChatGPT/tests/fixtures/SpiderMan2k1Fix.generated-example.ini").read_text()

def test_trace_never_accepts_arbitrary_strings_or_dereferences_level_resource():
    h=(ROOT/"fps_timing_trace.h").read_text()
    assert "raw[6]==0" in h
    assert 'else memcpy(dest,"unknown",8)' in h
    assert "now.resource!=0" in h
    assert "fps_timing_read(now.resource" not in h
    assert 'changed?"transition":"sample"' in h


def test_v3_object_observer_is_scoped_and_calls_original_once_per_path():
    h=(ROOT/"fps_object_timing_trace.h").read_text()
    timing=(ROOT/"fps_timing_trace.h").read_text()
    for site in ("0x460f99u","0x460faeu","0x461111u","0x461126u","0x4f6c19u"):
        assert site in h
    assert "fps_timing_sig(fps_obj_site[i]-16u,fps_obj_context[i],32)" in h
    assert "fps_timing_sig(fps_obj_site[i],fps_obj_expected[i],5)" in h
    assert h.index("++opened;") < h.index("memcpy((void *)fps_obj_site[i],patch[i],5)")
    assert "fps_obj_original(obj,edx);return;" in h
    assert "fps_obj_original(obj,edx);\n    after_tick" in h
    assert "GetCurrentThreadId()!=fps_obj_thread" in h
    assert "fps_obj_busy" in h and "FPS_OBJ_CALL_LIMIT" in h
    assert "FPS_OBJ_WINDOW_LIMIT" in h
    assert "before_tick!=after_tick" in h
    assert "now.context==0x12u" in timing and '"l5a1_t"' in timing
    assert "now.ms-last.ms>250u" in timing
    for forbidden in ("Sleep(", "WriteProcessMemory(", "SpiderFrameLimiter_"):
        assert forbidden not in h
    # Object field access remains read-only. Only authenticated CALL bytes change.
    assert "const volatile uint32_t" in h and "const volatile uint16_t" in h


def test_v4_keyboard_markers_are_passive_edges_and_separate_from_windows():
    h=(ROOT/"fps_timing_trace.h").read_text()
    m=h.split("static void fps_timing_marker(",1)[1].split("static void SpiderFPSTiming_OnFlip(",1)[0]
    assert "GetAsyncKeyState(VK_F7)&0x8000" in m
    assert "GetAsyncKeyState(VK_F8)&0x8000" in m
    assert "if(!eligible){armed=0;return;}" in m
    assert "edges=held&armed;" in m
    assert "armed=(~held)&3u;" in m
    assert "sequence>=64u" in m
    assert '"control_regained":"expected_release"' in m
    assert "fps_timing_read((uintptr_t)owner+0x1a4u,script,sizeof(script))" in m
    assert "FPS-MARK-OBJECT:" in m and "FPS-OBJECT:" not in m
    assert "fps_obj_reset(" not in m
    assert "SendInput(" not in m and "keybd_event(" not in m
    assert h.index("fps_timing_marker(&now") < h.index("fps_obj_onflip(flip,")
    assert 'foreground && world && !menu && !pause && now.resource' in h
    assert 'trace_version=52' in h



def test_v6_arena_capture_is_private_and_never_restores():
    h=(ROOT/"fps_timing_trace.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    for addr in ("0x60d214u","0x60d118u","0x60d204u","0x60d22cu","0x6b4668u"):
        assert "fps_timing_read("+addr in m
    assert "spider_state_probe(&now,now.context==0x12u" in h
    assert "memcmp(&before,&after,sizeof(before))" in m
    assert m.index("spider_state_free_lists(&before") < m.index("spider_state_capture.data=candidate")
    assert "HeapAlloc(GetProcessHeap(),0,bytes)" in m
    assert "previous capture retained" in m
    assert "NOT restorable yet" in m and "no restore" in m
    for forbidden in ("WriteProcessMemory(", "SendInput(", "fopen(", "CreateFile", "0x004DEA20", "0x004DE970"):
        assert forbidden not in m


def test_v7_global_capture_is_bounded_and_observational():
    m=(ROOT/"savestate_capture.h").read_text()
    for addr in ("0x6b4214u","0x6b4688u","0x6b4708u","0x55804cu","0x6b4b90u","0x6b4c7cu","0x6b4ca0u","0x6b4cb8u"):
        assert "fps_timing_read("+addr in m
    assert "uint32_t trigger_hash[256]" in m
    assert "uint32_t pending[32]" in m
    assert "memcmp(&globals_before,&globals_after,sizeof(globals_before))" in m
    assert m.index("spider_state_observe_world(s);") < m.index("if(!eligible)")
    assert m.index("spider_state_clock(&clock_before)") < m.index("fps_timing_read(before.bounds[0],candidate,bytes)") < m.index("spider_state_clock(&clock_after)")
    assert "observed_epoch_same" in m
    assert "NOT a lifetime token" in m
    assert "not atomic" in m
    assert "globals_integrity_ok" in m
    for forbidden in ("WriteProcessMemory(", "fopen(", "CreateFile"):
        assert forbidden not in m


def test_v8_native_boundary_preserves_original_calls_and_never_restores_data():
    m=(ROOT/"savestate_capture.h").read_text()
    update=m.split("static void __cdecl spider_state_update_hook(void){",1)[1].split("static void __cdecl spider_state_cleanup_hook(void){",1)[0]
    cleanup=m.split("static void __cdecl spider_state_cleanup_hook(void){",1)[1].split("static int spider_state_install_hooks",1)[0]
    assert update.count("spider_state_update_original();")==1
    assert update.index("spider_state_request=0;") < update.index("spider_state_execute(&s,edges,epoch);")
    assert update.index("spider_state_execute(&s,edges,epoch);") < update.index("spider_state_update_original();")
    assert "epoch==spider_state_request_epoch" in update and "GetTickCount()-s.ms<=250u" in update
    assert "GetCurrentThreadId()==spider_state_owner" in update
    assert cleanup.index("InterlockedIncrement(&spider_state_cleanup_epoch)") < cleanup.index("spider_state_cleanup_original();")
    assert "0x455a8bu,0x443b05u" in m
    assert "fps_timing_sig(sites[i]-16u,original[i],32)" in m
    assert m.index("++opened;") < m.index("memcpy((void*)sites[i],patch[i],5)")
    assert "memcpy((void*)sites[i],original[i]+16,5)" in m
    assert "cleanup_epoch_same=%d" in m
    execute=m.split("static void spider_state_execute(",1)[1].split("typedef void (__cdecl *SpiderStateNativeCall)",1)[0]
    assert "VirtualProtect(" not in execute
    assert "WriteProcessMemory(" not in execute
    assert "cleanup_epoch==InterlockedCompareExchange" in m


def test_v9_inventory_does_not_infer_lifetime_across_cleanup():
    m=(ROOT/"savestate_capture.h").read_text()
    a=(ROOT/"savestate_arena.h").read_text()
    assert "w->used!=w->meta->used[w->heap]" in a
    assert "b->size>hi-w->pos-32u" in a
    assert "x.id==y.id && x.size==y.size" in a
    assert "spider_state_inventory(&before,candidate,bytes,&inv)" in m
    assert m.index("SAVESTATE-DIFF: skipped across world lifetime") < m.index("!spider_state_diff(&spider_state_capture.meta")
    assert "candidates only, no restore" in m
    assert "WriteProcessMemory(" not in m


def test_v10_private_restore_trial_does_not_target_live_game():
    m=(ROOT/"savestate_capture.h").read_text()
    a=(ROOT/"savestate_transaction.h").read_text()
    assert "spider_state_apply_private(candidate,bytes,&plan,&changed_fields)" in m
    assert "private copy only, NO live restore" in m
    assert m.index("SAVESTATE-DIFF: skipped across world lifetime") < m.index("spider_state_plan_player(&spider_state_capture.meta")
    assert a.index("memcmp(scratch+e->off,e->expected,e->len)") < a.index("memcpy(scratch+e->off,e->desired,e->len)")
    assert "x!=y || a.off!=b.off || a.id!=b.id || a.size!=b.size" in a
    assert "memcpy(scratch+p->off,p->expected,p->len)" in a
    assert "WriteProcessMemory(" not in a and "VirtualProtect(" not in a


def test_v11_timer_lease_is_explicit_and_never_redirects_running_timer():
    native=(ROOT/"savestate_timer_native.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    launcher=(ROOT/"installer/spiderman2k1fix_installer.c").read_text()
    core=(ROOT/"spiderman2k1fix.c").read_text()
    callback=native.split("static void CALLBACK spider_state_timer_callback(",1)[1].split("static inline void spider_state_timer_early_attach(",1)[0]
    assert callback.count("spider_state_timer_original(id,msg,user,one,two);")==1
    assert "spider_timer_callback_begin" in callback and "spider_timer_callback_end" in callback
    for forbidden in ("Sleep(", "WaitFor", "fps_timing_log(", "HeapAlloc(", "LoadLibrary"):
        assert forbidden not in callback
    assert "0x51109au" in native
    assert "fps_timing_sig(0x51108eu" in native
    assert "fps_timing_sig(0x511130u" in native
    assert "fps_timing_sig(0x5110bcu" in native
    assert "|| timer_id ||" in native and "|| registered)return;" in native
    assert "spider_state_timer_early_attach();" in core.split("BOOL WINAPI DllMain(",1)[1]
    assert 'GetPrivateProfileIntW(L"Debug",L"SaveStateTimerGate",0,first_ini)==1' in launcher
    assert launcher.index('state_gate_changed=1;') < launcher.index('CreateProcessW(path,cmd,NULL,NULL,FALSE,CREATE_SUSPENDED')
    assert 'had_state_gate?old_state_gate:NULL' in launcher
    for addr in ("0xadb498u","0xadb440u","0xadb4d0u","0xadb4d8u"):
        assert "fps_timing_read("+addr in m
    helper=m.split("static int spider_state_take_image(",1)[1].split("static void spider_state_execute(",1)[0]
    assert helper.index("spider_timer_capture_begin(") < helper.index("fps_timing_read(before.bounds[0],candidate,bytes)") < helper.index("spider_timer_capture_end(")
    assert helper.index("spider_timer_capture_end(") < helper.index("snprintf(line,")
    for forbidden in ("HeapAlloc(", "spider_state_hash(", "spider_state_diff(", "Sleep(", "WriteProcessMemory("):
        assert forbidden not in helper
    assert "callbacks_omitted_total" in helper
    assert "other workers not excluded" in helper
    assert "if(leased && (!clock_equal || !release_ok))ok=0;" in helper


def test_v12_explicit_timer_activation_and_ini_validation():
    ini=(ROOT/"ini_validation.h").read_text()
    native=(ROOT/"savestate_timer_native.h").read_text()
    core=(ROOT/"spiderman2k1fix.c").read_text()
    launcher=(ROOT/"installer/spiderman2k1fix_installer.c").read_text()
    assert '"FPSTimingTrace","SaveStateTimerGate"' in ini
    assert 'GetPrivateProfileIntA("Debug","SaveStateTimerGate",0,ini)==1' in core
    assert "launcher opt-in=%d" in launcher
    report=native.split("static void spider_state_timer_report_startup(",1)[1]
    assert "if(ini_requested)spider_state_timer_requested=1;" in report
    assert "startup ini_requested=%d early_requested=%d installed=%d ready=%d" in report
    assert "if(spider_state_timer_requested)" not in report
    assert "VirtualProtect(" not in report


def test_v13_grouped_restore_stays_private_and_checks_actor_identity():
    a=(ROOT/"savestate_actors.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    for vt in ("0x53c464u","0x53b4bcu","0x53c6b8u"):
        assert vt in a
    assert "++hops>256u" in a and "++matches>1u" in a
    assert "spider_state_le32(data+off+0x34u)!=previous" in a
    assert "a->block.id==b->block.id" in a
    assert "age>6u" in a and "*stamp=new_tick-age" in a
    assert "spider_state_apply_edits(candidate,bytes,actors.edits,actors.count,&changed_fields)" in m
    assert "rebased stamps; private copy only, NO live restore" in m
    assert "spider_state_timer_requested &&" in m
    assert "WriteProcessMemory(" not in a and "VirtualProtect(" not in a


def test_v14_venom_script_trial_is_phase_limited():
    a=(ROOT/"savestate_venom_script.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    assert "i>=SPIDER_STATE_VENOM_COMMAND_MAX" in a
    assert "out->nodes[k].block.off==b.off" in a
    assert "words<3u || words>64u" in a
    assert "script_a!=script_b" in a
    assert "spider_state_actor_same(&resource_a,&resource_b)" in a
    assert "memcmp(saved+resource_a.off,current+resource_b.off,SPIDER_STATE_VENOM_TRG_BYTES)" in a
    assert "spider_state_actor_same(&old.nodes[i],&now.nodes[i])" in a
    assert "plan->count=initial;" in a
    assert "spider_state_actor_edit(plan,offb+12u,4u" in a
    assert "spider_state_actor_edit(plan,b.off+0x350u,4u" in a
    assert a.count("spider_state_actor_edit(")==2
    assert m.index("spider_state_extend_venom_plan(") < m.index("spider_state_apply_edits(candidate,bytes,actors.edits")
    assert "phase-limited private plan only" in m
    assert "WriteProcessMemory(" not in a and "VirtualProtect(" not in a


def test_v15_logical_venom_queue_rebuild_is_detached():
    a=(ROOT/"savestate_venom_logical.h").read_text()
    script=(ROOT/"savestate_venom_script.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    assert "words!=spider_state_venom_command_words(op)" in script
    assert "old.opcode[i]==6u || old.opcode[i]==8u" in script
    assert "if(op!=6u && op!=8u && op!=14u)return SPIDER_LOGICAL_UNSUPPORTED;" in a
    assert "out->words[i][4]=i+1u<q->count?i+2u:0u;" in a
    assert "memset(out,0,sizeof(*out));" in a
    assert "q->count>SPIDER_STATE_VENOM_COMMAND_MAX" in a
    assert "spider_state_venom_check_preview(&q,&p)" in a
    assert "saved_opcodes=%04X" in m and "current_opcodes=%04X" in m
    assert m.index("old_queue_rc=spider_state_venom_preview(") < m.index("spider_state_plan_actors(&spider_state_capture.meta")
    for forbidden in ("WriteProcessMemory(", "VirtualProtect(", "HeapAlloc(", "0x4581a0u", "0x458210u"):
        assert forbidden not in a


def test_v16_path_preview_is_detached_and_bounded():
    a=(ROOT/"savestate_venom_path.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    assert "chain.count!=1u" in a
    assert "s.opcode!=11u && s.opcode!=12u" in a
    assert "s->count==48u" in a and "s->index<s->count" in a
    assert "report->helper_present || (s.opcode==12u && !raw_index)" in a
    assert "s.count*12u,&path.block,&off" in a
    assert "path.block.off==chain.nodes[0].block.off" in a
    assert "ptr-m->trg[0]" in a
    assert "spider_venom_path_check(&s,&p)" in a
    assert "SAVESTATE-VENOM-PATH:" in m
    assert m.index("old_path_rc=spider_venom_path_preview(") < m.index("spider_state_plan_actors(&spider_state_capture.meta")
    for forbidden in ("WriteProcessMemory(", "VirtualProtect(", "HeapAlloc(", "0x4581a0u", "0x458210u"):
        assert forbidden not in a


def test_v17_helper_inventory_is_private_and_clock_guarded():
    a=(ROOT/"savestate_venom_helper.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    for vt in ("0x53c784u","0x53c758u","0x53b420u","0x53b39cu"):
        assert vt in a
    assert "g->blocks[i].off==b.off" in a
    assert "r->points>SPIDER_VENOM_WEB_MAX" in a
    assert "r->points*28u" in a and "records+28u*i+20u" in a
    assert "s.age>6u" in a and "new_tick-stamp!=s.age" in a
    assert "SAVESTATE-VENOM-HELPER:" in m and "dependency inventory only" in m
    assert "spider_venom_helper_preview(&spider_state_capture.meta" in m
    for forbidden in ("WriteProcessMemory(", "VirtualProtect(", "HeapAlloc(", "0x4581a0u", "0x458210u"):
        assert forbidden not in a


def test_v18_animation_step_is_detached():
    a=(ROOT/"savestate_animation.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    for off in ("0x128u","0x12au","0x140u","0x141u","0x142u","0x144u","0x146u","0x148u","0x14cu","0x80u"):
        assert off in a
    assert "if(!a.delta)a.delta=2u" in a
    assert "frame-=a.length" in a and "frame+=a.length" in a
    assert "a.fraction=(uint32_t)(fixed-frame*65536)" in a
    assert "SAVESTATE-VENOM-ANIM:" in m and "detached step only" in m
    assert "spider_animation_venom_preview(&spider_state_capture.meta" in m
    for forbidden in ("WriteProcessMemory(", "VirtualProtect(", "HeapAlloc(", "spider_state_actor_edit(", "spider_state_apply_edits("):
        assert forbidden not in a


def test_v19_cross_phase_subset_is_detached():
    a=(ROOT/"savestate_venom_phase.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    assert "relative=ptr-base" in a
    assert "relative<=previous" in a and "m->trg[1]!=base+12u" in a
    assert "spider_venom_resource_equal(saved,&av,current,&bv)" in a
    assert "if(phase->helper)return SPIDER_PHASE_DEPENDENCY" in a
    assert "spider_venom_phase_build(&source,&plan)" in a
    assert "p.animation=b->animation" in a
    assert "SAVESTATE-VENOM-PHASE:" in m and "subset only, NO live restore" in m
    assert m.index("phase_rc=spider_venom_phase_trial(") < m.index("spider_state_plan_actors(&spider_state_capture.meta")
    for forbidden in ("WriteProcessMemory(", "VirtualProtect(", "HeapAlloc(", "spider_state_actor_edit(", "spider_state_apply_edits("):
        assert forbidden not in a


def test_v20_geometry_roundtrip_is_not_complete_restore():
    a=(ROOT/"savestate_helper_geometry.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    assert "SPIDER_GEOMETRY_HEADER_WORDS+12u*s->count" in a
    assert "spider_venom_helper_encode(m,image,n,captured_tick" in a
    assert "memcmp(wire,check,bytes)" in a
    assert "effect_slots=restored.count" in a
    assert "SAVESTATE-VENOM-GEOMETRY:" in m and "unresolved_effects" in m
    assert "SAVESTATE-ACTOR-PREFLIGHT:" in m
    assert "spider_actor_preflight_report(" in m
    for forbidden in ("WriteProcessMemory(", "VirtualProtect(", "HeapAlloc(", "spider_state_apply_edits("):
        assert forbidden not in a


def test_v21_segment_phase_preview_only():
    a=(ROOT/"savestate_venom_segments.h").read_text()
    h=(ROOT/"savestate_venom_helper.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    assert "(rate*tick+phase)&0xfffu" in a
    assert "spider_segment_angle(rate,phase,from)-rate*to" in a
    assert "seg->phase=" in h and "seg->effect_color=" in h
    assert "SAVESTATE-VENOM-SEGMENTS:" in m and "resources unresolved" in m
    for forbidden in ("WriteProcessMemory(", "VirtualProtect(", "HeapAlloc(", "spider_state_apply_edits("):
        assert forbidden not in a


def test_v22_wait_and_texture_identity_are_partial():
    a=(ROOT/"savestate_venom_logical.h").read_text()
    p=(ROOT/"savestate_venom_phase.h").read_text()
    h=(ROOT/"savestate_venom_helper.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    assert "out->words[i][1]=3u" in a and "actor.off+0x218u" in a
    assert "if(phase->opcode_mask&(1u<<14))return SPIDER_PHASE_DEPENDENCY" in p
    assert "fps_timing_read(0x56ea74u,&m->web_texture_slot4,4)" in m
    assert "spider_state_le32(fx+0x48u)==m->web_texture_slot4" in h
    assert "spider_state_le32(fx+0x4cu)==m->web_texture_slot4" in h
    assert "SAVESTATE-VENOM-WAIT:" in m and "SAVESTATE-VENOM-TEXTURE:" in m


def test_v23_fade_completion_is_detached():
    a=(ROOT/"savestate_venom_fade.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    for off in ("0x218u","0x45cu","0x454u","0x3acu","0x80u"):
        assert off in a
    assert "s.hold<50u" in a
    assert "s.brightness>4u*delta" in a
    assert "s.shade<2u*delta" in a
    assert "chain.opcode[i]==14u" in a
    assert "SAVESTATE-VENOM-FADE:" in m and "fixed-delta model only" in m
    for forbidden in ("WriteProcessMemory(", "VirtualProtect(", "HeapAlloc(", "spider_state_apply_edits("):
        assert forbidden not in a


def test_v24_composite_plan_never_authorizes_live_restore():
    a=(ROOT/"savestate_venom_plan.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    assert "report.shared_slot4!=s->count" in a
    assert "fr.waiting!=q.wait_flag" in a
    assert "r->blockers=source.blockers|dest.blockers" in a
    assert "SPIDER_BLOCK_WORLD|SPIDER_BLOCK_POSE|SPIDER_BLOCK_NATIVE_QUEUE|SPIDER_BLOCK_SCRIPT_BOUNDARY" in a
    assert "SAVESTATE-VENOM-COMPOSITE:" in m
    assert m.index("composite_rc=spider_composite_pair(") < m.index("spider_state_plan_actors(&spider_state_capture.meta")
    for forbidden in ("WriteProcessMemory(", "VirtualProtect(", "HeapAlloc(", "spider_state_apply_edits("):
        assert forbidden not in a


def test_v25_lifecycle_is_private_rehearsal():
    a=(ROOT/"savestate_venom_lifecycle.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    assert "spider_life_stage(&a,i,&staged)!=0" in a
    assert "retired=old" in a and "spider_life_retire(&retired)" in a
    assert "g.objects[id-1u].texture_slot=4u" in a
    assert "r->blockers=saved->blockers|current->blockers" in a
    assert "SAVESTATE-VENOM-LIFECYCLE:" in m and "private bookkeeping only" in m
    for forbidden in ("WriteProcessMemory(", "VirtualProtect(", "HeapAlloc(", "spider_state_apply_edits("):
        assert forbidden not in a



def test_v26_opcode15_is_observation_only():
    a=(ROOT/"savestate_venom_plan.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    assert "o.phase.count!=1u || o.phase.opcode_mask!=(1u<<15)" in a
    assert "spider_venom_op15_observe(" in a
    assert "SAVESTATE-VENOM-OP15:" in m and "observation only" in m
    assert "(old_queue.opcode_mask|new_queue.opcode_mask)&(1u<<15)" in m
    # The existing typed queue must continue to refuse opcode 15.
    q=(ROOT/"savestate_venom_logical.h").read_text()
    assert "if(op!=6u && op!=8u && op!=14u)return SPIDER_LOGICAL_UNSUPPORTED;" in q



def test_v27_manifest_validation_is_independent_and_private():
    a=(ROOT/"savestate_venom_lifecycle.h").read_text()
    assert "if(!spider_life_graph_valid(g))return -1;" in a
    assert a.index("if(!spider_life_graph_valid(g))return -1;") < a.index("memset(p,0,sizeof(*p));p->graph=*g;")
    assert "g->count!=7u+n" in a
    assert "SPIDER_LIFE_EFFECT,0x68u,records,4u" in a
    assert "SPIDER_LIFE_STRIP_POINTS,32u*n,strip,0" in a
    assert "memcmp(&old,&retired,sizeof(old))" in a
    for forbidden in ("WriteProcessMemory(", "VirtualProtect(", "HeapAlloc(", "spider_state_apply_edits("):
        assert forbidden not in a



def test_v28_body_list_inventory_is_read_only():
    a=(ROOT/"savestate_actors.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    assert "SPIDER_BODY_LIST_MAX 256u" in a
    assert "sm->roots[i+1u]" in a and "cm->roots[i+1u]" in a
    assert "spider_body_list_alias(&a[0],&a[1])" in a
    assert "spider_state_actor_same(&a->items[i].actor,&b->items[j].actor)" in a
    assert "SAVESTATE-BODY-LISTS:" in m and "inventory only" in m
    assert m.index("spider_body_lists_report(&spider_state_capture.meta") < m.index("spider_state_plan_actors(&spider_state_capture.meta")



def test_v29_topology_rehearsal_never_relinks_native_objects():
    a=(ROOT/"savestate_actors.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    assert "saved->count!=current->count" in a
    assert "r->lists[i].removed || r->lists[i].added" in a
    assert "spider_body_topology_move_after(&t,target[i],prev)" in a
    assert "visited==t->count && last==t->tail" in a
    assert "SAVESTATE-BODY-TOPOLOGY:" in m and "detached slots only, NO live restore" in m
    section=a[a.index("typedef struct SpiderBodyTopology"):a.index("static void spider_body_lists_report")]
    for forbidden in ("WriteProcessMemory(", "VirtualProtect(", "HeapAlloc(", "spider_state_apply_edits("):
        assert forbidden not in section



def test_v30_actor_lifetime_observation_does_not_relax_guard():
    a=(ROOT/"savestate_actors.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    for field in ("payload_moved", "header_moved", "allocation_id_changed", "allocation_size_changed"):
        assert field in a
    assert "ptr==m->bounds[0]+a[i].off" in a
    assert "SPIDER_CAMERA_OTHER" in a
    assert "if(!spider_state_actor_same(&a[i],&b[i])" in a
    assert "SAVESTATE-ACTOR-LIFETIME:" in m and "identity observation only" in m
    assert m.index("SAVESTATE-ACTOR-LIFETIME:") < m.index("spider_state_apply_private(candidate,bytes,&plan")



def test_v31_effect_identity_is_inventory_only():
    a=(ROOT/"savestate_venom_helper.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    assert "r->blocks=g.count;r->graph=g;" in a
    assert "r->graph.count!=9u+r->points" in a
    assert "x->off!=y->off" in a
    assert "spider_helper_block_same(x,y)" in a
    assert "SAVESTATE-VENOM-EFFECT-IDENTITY:" in m
    assert "if(old_helper_rc==SPIDER_HELPER_OK && new_helper_rc==SPIDER_HELPER_OK)" in m
    for forbidden in ("WriteProcessMemory(", "VirtualProtect(", "HeapAlloc(", "spider_state_apply_edits("):
        assert forbidden not in a



def test_v32_shared_resource_borrow_accounting_is_private():
    a=(ROOT/"savestate_venom_lifecycle.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    assert "borrows==p->slot4_borrows" in a
    assert "staged.slot4_borrows || old.slot4_borrows!=r->slot4_old" in a
    assert "r->slot4_peak=r->slot4_old+r->slot4_new" in a
    assert "!(r->blockers&SPIDER_BLOCK_TEXTURE_LIFETIME)" in a
    assert "SAVESTATE-VENOM-RESOURCE-BORROWS:" in m
    assert "local simulated borrowers only, external resource never retired" in m



def test_v33_scalar_undo_and_unified_report_are_private():
    a=(ROOT/"savestate_transaction.h").read_text()
    l=(ROOT/"savestate_venom_lifecycle.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    assert "for(stop=0;stop<=count;++stop)" in a
    assert "r->hash_equal=spider_state_hash(scratch,n)==before" in a
    assert "scalar->rollback_cases==scalar->fields+1u" in l
    assert "r->private_ready=(r->passed&base)==base" in l
    assert "SAVESTATE-UNIFIED:" in m and "independent private trials, NO live restore" in m
    assert m.index("scalar_ok=spider_state_rehearse_edits(") < m.index("spider_state_apply_edits(candidate,bytes,actors.edits")



def test_v34_batched_effect_lookup_preserves_arena_validation():
    a=(ROOT/"savestate_transaction.h").read_text()
    h=(ROOT/"savestate_venom_helper.h").read_text()
    s=a[a.index("static int spider_state_blocks_at("):a.index("static int spider_state_player_block(")]
    assert s.count("spider_state_inventory(")==1
    assert s.count("spider_state_walk_init(")==1
    assert "matched!=count" in s and "memcpy(out,entries,count*sizeof(entries[0]))" in s
    assert "spider_state_blocks_at(m,image,n,effect_ptrs,r->points,0x68u,effect_blocks)" in h
    assert "g.blocks[j].off==effect_blocks[i].block.off" in h
    assert "spider_state_le32(image+effect)!=0x53b39cu" in h



def test_v35_helper_diagnostics_reuse_only_successful_private_decode():
    m=(ROOT/"savestate_capture.h").read_text()
    h=(ROOT/"savestate_venom_helper.h").read_text()
    assert "if(validated)*validated=s;" in h
    assert "old_geo_ok=old_helper_rc==SPIDER_HELPER_OK &&" in m
    assert "new_geo_ok=new_helper_rc==SPIDER_HELPER_OK &&" in m
    assert "old_segments_ok=old_helper_rc==SPIDER_HELPER_OK &&" in m
    assert "new_segments_ok=new_helper_rc==SPIDER_HELPER_OK &&" in m
    assert "spider_geometry_preview(&spider_state_capture.meta" not in m
    assert "spider_segments_preview(&spider_state_capture.meta" not in m
    assert "SAVESTATE-HELPER-COST:" in m and "excludes composite" in m



def test_v36_authenticated_handler_and_graphics_observation_only():
    p=(ROOT/"savestate_venom_plan.h").read_text()
    h=(ROOT/"savestate_venom_helper.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    assert "o->event_flags44&1u" in p
    assert "else if(o->animation_done_raw)v.restart_animation=1;" in p
    assert "if(o->pulse_enabled)v.next_pulse=300u;" in p
    assert "SAVESTATE-OP15-HANDLER:" in m
    assert "0x56ea50u,&m->graphics_roots[0]" in m
    assert "0x56e9d8u,&m->graphics_roots[1]" in m
    assert "0x56eb48u,&m->graphics_count" in m
    assert "spider_state_le32(image+off+4u)!=previous" in h
    assert "p=spider_state_le32(image+off+8u)" in h
    assert "a.count+b.count<=m->graphics_count" in h
    assert "SAVESTATE-GRAPHICS-LISTS:" in m
    for forbidden in ("WriteProcessMemory(", "VirtualProtect(", "spider_state_apply_edits("):
        assert forbidden not in p and forbidden not in h


def test_v37_signal_links_are_bounded_structural_candidates():
    p=(ROOT/"savestate_venom_plan.h").read_text()
    m=(ROOT/"savestate_capture.h").read_text()
    assert "spider_animation_word(image+actor.off+0xdeu)" in p
    assert "count>(end-start-skip-2u)/2u" in p
    assert "linked>=SPIDER_PHASE_NODES" in p
    assert "r->eligible=r->node_type==1u || r->node_type==7u" in p
    assert "SAVESTATE-OP15-SIGNAL:" in m and "structural candidates only" in m


def test_v38_venom_interpreter_observer_preserves_original_call():
    h=(ROOT/"fps_venom_script_trace.h").read_text()
    m=(ROOT/"fps_timing_trace.h").read_text()
    assert "0x4eb5efu" in h and "0x4e9b00u" in h
    assert "fps_timing_sig(site-16u,context,sizeof(context))" in h
    assert "fps_timing_sig(0x4e9b00u,entry,sizeof(entry))" in h
    assert h.count("fps_venom_original(obj,edx);")==1
    assert "actor!=head" in h and "spider_state_le32(body)!=0x53c6b8u" in h
    assert "a.resource==b.resource && a.node==b.node" in h
    assert "a.event!=b.event" in h and "fps_venom_calls%120u==0u" in h
    assert "FPS_VENOM_REPORT_MAX 256u" in h and "FPS_VENOM_CALL_MAX 30000u" in h
    assert "GetCurrentThreadId()==fps_venom_thread" in h
    assert "memcpy((void*)site,context+16,5)" in h
    assert "fps_venom_onflip(flip,now.context==0x12u" in m
    assert "fps_venom_active=0;" in m
    for forbidden in ("WriteProcessMemory(", "SpiderFrameLimiter_", "Sleep("):
        assert forbidden not in h


def test_v39_delay_gate_and_player_snapshot_are_diagnostic_only():
    h=(ROOT/"fps_venom_script_trace.h").read_text()
    g=(ROOT/"venom_delay_gate.h").read_text()
    assert "g.elapsed=elapsed+delta;" in g
    assert "g.ready=g.immediate || g.elapsed>=delay;" in g
    assert "g.overshoot=g.elapsed-delay;" in g
    assert "gate_ok=after_ok && a.delay_valid && !a.skip_request" in h
    assert "a.cursor!=b.cursor && gate.overshoot" in h
    assert "FPS-VENOM-GATE:" in h and "first gate only" in h
    assert "if(after_ok)fps_venom_player_line(" in h
    assert "spider_state_le32(body)!=0x53c464u" in h
    assert "FPS-VENOM-PLAYER:" in h
    assert h.count("fps_venom_original(obj,edx);")==1


def test_v40_player_cutscene_observer_is_independent_and_bounded():
    h=(ROOT/"fps_player_script_trace.h").read_text()
    m=(ROOT/"fps_timing_trace.h").read_text()
    p=(ROOT/"player_script_model.h").read_text()
    assert "0x4bd572u" in h and "0x4bc300u" in h
    assert "fps_timing_sig(site-16u,context,sizeof(context))" in h
    assert h.count("fps_player_original(obj,edx);")==1
    assert "actor!=root" in h and "spider_state_le32(body)!=0x53c464u" in h
    assert "spider_player_command_words(s.op)==s.words" in h
    assert "s.words-3u" in h
    assert "v.complete=remaining<delta;" in p
    assert "FPS-PLAYER-ROUTE:" in h and "first gate/head only" in h
    assert "fps_player_onflip(flip,now.context==0x12u" in m
    assert "FPS_PLAYER_REPORT_MAX 256u" in h and "FPS_PLAYER_CALL_MAX 30000u" in h
    assert "memcpy((void*)site,context+16,5)" in h
    for forbidden in ("WriteProcessMemory(", "SpiderFrameLimiter_", "Sleep("):
        assert forbidden not in h


def test_v41_distance_is_a_bounded_private_numeric_observation():
    h=(ROOT/"fps_player_script_trace.h").read_text()
    p=(ROOT/"player_script_model.h").read_text()
    assert "d=spider_player_signed32(target)-spider_player_signed32(pos[i]);" in p
    assert "q=d>=0?d/4096:-((-d+4095)/4096);" in p
    assert "if(sum>0x7fffffffu)return 0;" in p
    assert "r.inside=r.squared<4096u;" in p
    assert "a.tick-fps_player_previous_route.tick<=6u" in h
    assert "if(!eligible)fps_player_reset_route();" in h
    assert "FPS-PLAYER-DISTANCE:" in h and "numeric continuity only" in h
    assert h.count("fps_player_original(obj,edx);")==1


def test_v42_motion_trace_is_bounded_and_does_not_call_physics():
    h=(ROOT/"fps_player_script_trace.h").read_text()
    assert "FPS_PLAYER_MOTION_MAX 256u" in h
    assert "s.cursor>=4022u && s.cursor<=4058u" in h
    assert "fps_player_motion_reports<FPS_PLAYER_MOTION_MAX" in h
    assert "fps_timing_read(actor+0xb74u,b,sizeof(b))" in h
    assert "fps_timing_read(actor+0xc18u,c,sizeof(c))" in h
    assert "fps_timing_read(actor+0xe1cu,motion,sizeof(motion))" in h
    assert "s.contact_b=spider_state_le32(b)!=0u" in h
    assert "s.contact_c=spider_state_le32(c)!=0u" in h
    assert "fps_player_motion_line(&a,&b,after_ok);" in h
    assert "pre-input state, no collision function called" in h
    assert h.count("fps_player_original(obj,edx);")==1


def test_v43_heading_experiment_is_opt_in_and_scene_local():
    h=(ROOT/"fps_player_heading_trace.h").read_text()
    p=(ROOT/"fps_player_script_trace.h").read_text()
    core=(ROOT/"spiderman2k1fix.c").read_text()
    ini=(ROOT/"ini_validation.h").read_text()
    assert "0x4b7168u" in h and "0x4c6970u" in h
    assert h.count("fps_heading_original(obj,edx,")==1
    assert "fps_timing_sig(site-16u,ctx,sizeof(ctx))" in h
    assert "fps_timing_sig(0x4c6970u,entry,sizeof(entry))" in h
    assert "b.cursor==4030u" in p and "b.arg[0]==9u" in p
    model=(ROOT/"player_heading_model.h").read_text()
    assert "spider_heading_reference(s->anim,s->movement)" in h
    assert "(movement[0]==0u || movement[0]==2080u)" in model
    assert "movement[1]==0u && movement[2]==81856u" in model
    assert "fps_heading_last_call+1u==fps_player_calls" in h
    assert "cam+0x23au" in h and "vt==0x53b4bcu" in h
    assert 'GetPrivateProfileIntA("Debug","CatchVenomHeadingTrial",0,ini)==1' in core
    assert 'GetPrivateProfileIntA("Debug","CatchVenomHeadingTrial",0,ini)==1 && fps==30' in core
    assert '"CatchVenomHeadingTrial"' in ini
    assert "CatchVenomHeadingTrial=" not in (ROOT/"ChatGPT/tests/fixtures/SpiderMan2k1Fix.generated-example.ini").read_text()
    for forbidden in ("WriteProcessMemory(", "SpiderFrameLimiter_", "Sleep("):
        assert forbidden not in h


def test_v45_air_trial_is_paired_and_carries_only_existing_anchor():
    h=(ROOT/"fps_player_air_heading.h").read_text()
    p=(ROOT/"fps_player_script_trace.h").read_text()
    ground=(ROOT/"fps_player_heading_trace.h").read_text()
    assert "0x4b71edu" in h and "0x4b75bdu" in h
    assert "fps_player_air_window" in h and "fps_heading_anchor.locked" in h
    assert "mode!=2u && mode!=4u" in h
    assert "b.cursor==4038u || b.cursor==4046u" in p
    assert "spider_heading_air_continuous(" in h
    assert "fps_heading_air_failed=1" in h
    assert "fps_heading_original(obj,edx," in h
    assert "pushfl" in h and "pushal" in h and "popal" in h and "popfl" in h
    assert "movl %eax,(%esp)" in h
    assert "memcpy((void*)facing,face_ctx+16,5)" in h
    assert "memcpy((void*)vector,vec_ctx+16,8)" in h
    assert "fps_timing_heading_trial=0;" in ground



def test_v46_signal_links_are_bounded_structural_observation():
    h=(ROOT/"fps_venom_script_trace.h").read_text()
    p=(ROOT/"savestate_venom_plan.h").read_text()
    fn=h.split("static void fps_venom_signal_links(",1)[1].split("static void __attribute__((fastcall)) fps_venom_hook",1)[0]
    assert "fps_venom_link_attempts>=4u" in fn
    assert "memcmp(copy,again,sizeof(copy))" in fn
    assert "memcmp(trg,check,sizeof(trg))" in fn
    assert "spider_signal_relocated_view(copy,sizeof(copy),resource,&view)" in fn
    assert "targets[2]={4u,191u}" in fn
    assert "j<SPIDER_SIGNAL_SOURCE_MAX" in fn
    assert "link is not proof of signal production" in fn
    assert "offset<=v.offsets[i-1u]" in p
    assert h.count("fps_venom_original(obj,edx);")==1
    for forbidden in ("VirtualProtect(", "WriteProcessMemory(", "fps_venom_original(", "Sleep("):
        assert forbidden not in fn


def test_v47_pending_signal_trace_preserves_dispatch():
    h=(ROOT/"fps_venom_signal_trace.h").read_text()
    assert "0x4de806u" in h and "0x4e0210u" in h
    assert h.count("fps_signal_original(commands,node,kind);")==1
    assert "GetCurrentThreadId()==fps_timing_thread" in h
    assert "fps_signal_reports<FPS_SIGNAL_MAX" in h
    assert "commands!=resource+point->command_offset" in h
    assert "fps_signal_point_matches(" in h
    assert "fps_venom_sample(" in h and "fps_player_sample(" in h
    assert "fps_timing_sig(site-16u,ctx,sizeof(ctx))" in h
    assert "fps_timing_sig(0x4e0210u,entry,sizeof(entry))" in h
    assert "memcpy((void*)site,ctx+16,5)" in h
    assert "source dispatch, not enqueue provenance" in h
    for forbidden in ("WriteProcessMemory(", "Sleep(", "SpiderFrameLimiter_"):
        assert forbidden not in h


def test_v48_trigger_wait_uses_existing_body_timing_observer():
    h=(ROOT/"fps_trigger_wait_trace.h").read_text()
    p=(ROOT/"fps_object_timing_trace.h").read_text()
    assert "site==2u && vt==0x53b2e8u && !gate && !race" in p
    assert "fps_trigger_wait_observe(obj,after_tick,after_stamp,delta,init)" in p
    assert "fps_trigger_wait_reports>=FPS_TRIGGER_WAIT_MAX" in h
    assert "point->opcode_offset" in h and "0x4280u" in h and "0x4100u" in h
    assert "fps_trigger_wait_u32(body+0x230u)" in h
    assert "fps_trigger_wait_u32(body+0x238u)" in h
    assert "fps_trigger_wait_u32(body+0x24cu)" in h
    assert "before native class update" in h
    for forbidden in ("VirtualProtect(", "WriteProcessMemory(", "Sleep(", "fps_obj_original("):
        assert forbidden not in h


def test_v49_common_update_queue_and_render_census():
    h=(ROOT/"fps_logic_loop_trace.h").read_text()
    timing=(ROOT/"fps_timing_trace.h").read_text()
    for addr in ("0x455a8bu","0x45551du","0x455aa1u","0x455400u",
                 "0x4de7f0u","0x4555a0u"):
        assert addr in h
    assert "fps_logic_onflip(now.context==0x12u && now.resource" in timing
    assert "l5a1_t" not in h
    assert "fps_timing_sig(sites[i]-16u,ctx[i],sizeof(ctx[i]))" in h
    assert "fps_timing_sig(entries[i],entry[i],sizeof(entry[i]))" in h
    assert "memcpy((void*)sites[i],ctx[i]+16,5)" in h
    assert "records[32]" in h and "i<16u" in h
    assert "records[2u*i+1u]" in h
    assert "a.frame-fps_logic_prev.frame!=1u || delta>6u" in h
    assert "a.resource!=fps_logic_prev.resource" in h
    assert "fps_logic_windows<FPS_LOGIC_MAX_WINDOWS" in h
    assert "w->ticks/2u" in h and "w->ticks/3u" in h
    assert h.count("fps_logic_queue_original();")==1
    assert h.count("fps_logic_render_original();")==1
    for forbidden in ("WriteProcessMemory(", "Sleep(", "SpiderFrameLimiter_"):
        assert forbidden not in h


def test_builtin_common_wait_correction_disjoint_from_heading():
    h=(ROOT/"fps_script_wait_trial.h").read_text()
    t=(ROOT/"fps_timing_trace.h").read_text()
    obj=(ROOT/"fps_object_timing_trace.h").read_text()
    m=(ROOT/"spiderman2k1fix.c").read_text()
    assert '"ScriptWaitCadenceTrial"' not in m
    assert '(unsigned)fps,log_line);' in m
    assert "int script_trial=spider_effect_wait_requested(fps_cap);" in t
    assert "fps_timing_script_cap=fps_cap;" in t
    assert m.index('number>=0 && number<=240') < m.index('SpiderFPSTiming_Init(') < m.index('SpiderFrameLimiter_Init(&g_frame_limiter,(unsigned)fps);')
    assert "spider_wait_trial_plan_for_cap(duration,fps_timing_script_cap,&plan)" in h
    assert "fps_timing_heading_trial=enabled && heading_trial && !script_trial" in t
    assert "fps_script_trial_onflip(flip,now.context==0x12u" in t
    assert "site==2u && obj && !fps_obj_busy && fps_script_trial_active" in obj
    assert "fps_script_trial_adjust(obj);" in obj
    assert "fps_timing_reports<FPS_TIMING_LIMIT" in obj
    assert "l5a1_t" not in h
    assert "spider_wait_single_node(" in h and "current!=duration" in h
    assert "ip!=pair[0]+command+4u" in h
    assert "memcpy((void*)field,&plan.adjusted,4);" in h
    assert "field=actor+0x230u" in h
    assert "mbi.Protect!=PAGE_READWRITE" in h
    for forbidden in ("VirtualProtect(", "WriteProcessMemory(", "Sleep(", "SendInput(", "SpiderFrameLimiter_"):
        assert forbidden not in h


def test_v51_script_coverage_preserves_wait_policy():
    h=(ROOT/"fps_script_wait_trial.h").read_text()
    t=(ROOT/"fps_timing_trace.h").read_text()
    assert "fps_script_coverage_boundary(flip,0,now.name,now.resource)" in t
    assert "resource!=c->resource || strcmp(name,c->name)" in h
    assert "++fps_script_coverage_epoch" in h
    assert "flip-c->last_report>=120L" in h
    for category in ("initial","environment","state","table","layout","recheck","adjusted","short_adjusted","detail_omitted"):
        assert "++fps_script_coverage."+category in h
    assert h.count("memcpy((void*)field,&plan.adjusted,4);")==1
    assert "spider_wait_trial_plan(duration,&plan)" in h
    assert "spider_wait_trial_balanced(" not in h


def test_v52_control_waits_are_observed_without_writes():
    h=(ROOT/"fps_script_wait_trial.h").read_text()
    t=(ROOT/"fps_timing_trace.h").read_text()
    assert "if(!eligible || fps_timing_heading_trial || (!fps_script_trial_collect && !fps_timing_script_trial))" in h
    assert "if(!fps_timing_script_trial || !eligible)" not in h
    assert "if((!enabled && !script_trial) || !logger)return;" in t
    guard=h.index("if(!fps_timing_script_trial){")
    store=h.index("memcpy((void*)field,&plan.adjusted,4);")
    control=h[guard:store]
    assert "FPS-SCRIPT-OBSERVE: id=" in control
    assert "++fps_script_coverage.observed;" in control
    assert "++fps_script_coverage.short_observed;" in control
    assert "return;" in control and "memcpy(" not in control
    assert "observed=%u short_observed=%u mode=%s" in h
    assert "fps_timing_script_trial?\"adjust\":\"observe\"" in h
    assert h.count("memcpy((void*)field,&plan.adjusted,4);")==1
    assert "spider_wait_trial_balanced(" not in h

def test_wait_trial_independent_of_logging_and_report_cap():
    m=(ROOT/"spiderman2k1fix.c").read_text()
    t=(ROOT/"fps_timing_trace.h").read_text()
    h=(ROOT/"fps_script_wait_trial.h").read_text()
    o=(ROOT/"fps_object_timing_trace.h").read_text()
    assert "debug_log_enabled && GetPrivateProfileIntA(\"Debug\",\"FPSTimingTrace\",0,ini)==1" in m
    assert "if(fps_timing_enabled || fps_timing_script_trial)" in m
    assert "if((!fps_timing_enabled || fps_timing_reports>=FPS_TIMING_LIMIT) && !fps_timing_script_trial)return;" in t
    functional=t.split("/* Functional-only path:",1)[1].split("now.ms=GetTickCount()",1)[0]
    assert "fps_script_trial_onflip(" in functional and "fps_obj_install()" in functional
    assert "return;" in functional and "fps_venom_onflip(" not in functional
    assert "(fps_timing_script_trial || (fps_timing_enabled && fps_timing_reports<FPS_TIMING_LIMIT))" in o
    assert "fps_script_trial_collect=0;" in t
    assert "if(!fps_timing_script_trial)fps_script_trial_active=0;" in t
    assert "fps_timing_script_trial=0;fps_script_trial_active=0;" in t
    assert "memcpy((void*)field,&plan.adjusted,4);\n    if(!fps_script_trial_collect)return;" in h
    assert h.count("memcpy((void*)field,&plan.adjusted,4);")==1
