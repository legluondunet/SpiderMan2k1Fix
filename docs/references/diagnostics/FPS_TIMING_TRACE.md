# FPS timing reconnaissance (#152)

## Authenticated retail executable

Local user-provided 1507328-byte PE32 SHA-256 0a11a49f3f63d4bb15650f322d654553fc47234b01885b852a058ff074689dea, image base 0x400000. No executable bytes shipped, except short signature checks.

Native level table at 0x54a518, 34 records (stride 20), name pointer +4:
- Race to the Bugle: l2a1_t (record 0x54a568).
- Scale the Girders: l3a4_t (0x54a5cc).
- Catch Venom: l5a1_t (0x54a608).
- Spidey vs. Mysterio!: l7a5_t (0x54a734).

0x455e62 copies a table name into 0x68285c. Native 0x4de770 derives chapter/act ID from that name (e.g. 0x0501). 0x44211f calls level resource loading with that name; 0x4dec2b stores the resource pointer in 0x6b4668. This does not independently establish a completed level load or exact cutscene phase. CBody_EveryFrame at 0x460ed0 uses difference between 0x6b4ca8 and object +0x7c; initializes delta to 2 on flag 4 and caps elapsed delta at 6. 0x4e5cf7 increments 0x6b4ca0; 0x4e5d0b increments 0x6b4ca4 conditionally; 0x4e5d3d increments 0x6b4ca8 only if 0x5fae98 and 0x60cfb0 are zero. Do not copy the spidey-tools busy-wait workaround; compare measured rates first.

## Diagnostic build

Edit existing INI sections:
```ini
[Display]
FPSLimit=30
[Debug]
Log=1
FPSTimingTrace=1
```

Normal FPS cap and all current gameplay unchanged. Read-only, signature-checked sampling at Flip, same thread, up to 512 reports. Name is a request label; resource=1 is a nonnull pointer, never dereferenced; context bits 1 menu, 2 world renderer, 4 FMV, 8 Pause, 16 foreground. Gates are raw native values. Each stable window reports Flip count, elapsed milliseconds and three native counter deltas. Transitions reset the measurement window. These are observations, not guaranteed simulation steps, and wall time can include focus/OS stalls. No phase classifier, no automatic cap, no underlying bug fix yet.

Start in normal gameplay, try the named levels if unlocked, include pause/retry/return-to-menu if convenient. Send the log; report exact failed event if reproduced. Compare 20/24 FPS only after identifying the affected sequence and initial baseline.


## V3: authenticated per-object observation (experimental)

Maintainer preflight: original SHA-256 confirmed; all five CALL sites and 32-byte surrounding signatures match. Retail EveryFrame uses ECX as this, returns with plain RET, reads timer twice; callers do not consume volatile registers or flags. V3 uses the same FPSTimingTrace=1 and Log=1 settings. It redirects only the five verified native CALL instructions at a Flip boundary, and invokes the original native routine exactly once on every path. No timing, AI, object-field or limiter writes; disabled by default. Observation is restricted to Catch Venom, live resource and gates, same-thread, foreground world context from adjacent Flip observations; context changes and >250 ms gaps discard partial samples. The previous Flip context is a proxy, not a complete script-phase classifier. Gate/init excluded from hist; race counts observed timer changes across a native call. Vtable values are opaque class labels (class=0 totals by site); object addresses are never logged or retained. Histogram bins: 0,1,2,3,4,5,6,negative,>6. stamp_mismatch excludes observed timer changes, acc_mismatch compares elapsed accumulation; neither alone establishes a defect. Limits: 100000 calls per window, 32 site/class buckets (overflow counted), 128 object windows; cap leaves original-call forwarding in place. Hook overhead may affect cadence: compare V2 and V3. No auto cap or simulation correction. Runtime validation pending.


## V4: manual keyboard milestones

With Log=1 and FPSTimingTrace=1, use F7 when the scene should release Spider-Man and F8 when actual control returns. No controller mapping changes. Foreground Catch Venom world only; requires release before a fresh press and resets on leaving eligible context. Maximum 64 markers. F7/F8 are sampled at Flip, not intercepted or synthesized; original key processing remains unchanged. FPS-MARK records local time, Flip, clocks, candidate native script manager fields, mode and raw native Space action state. FPS-MARK-WINDOW and FPS-MARK-OBJECT snapshot the current partial window without affecting normal aggregates; do not sum them with FPS-OBJECT. Script flags are not independently validated as player-control state for this level. If control never returns, no F8 needed. No new INI options or simulation changes.


## V5: native checkpoint reconnaissance (#192)

No actual save/load yet. Research in spidey-decomp trig.cpp/trig.h identifies candidate restart index 0x55804C, TRG resource 0x6B4668, node pointer table 0x6B466C, count 0x6B4670; type 8 restart nodes. Front_SaveGameState records a restart-point name, not a full scene snapshot. Trig_ExecuteRestart (candidate 0x4DEA20) repositions player and executes restart commands; never call it directly before verifying lifecycle and original retail code. F3 in foreground Catch Venom with existing trace enabled captures current candidate restart metadata, raw player position (candidate MechList +8), bounded type-8 inventory. F4 compares captured metadata against current native state after a regular retry; neither key restores or changes game state. No new INI options. All reads fail closed, no game calls, no writes, no external memory dump, no object addresses printed. Resource/table/player address equality is not proof of identity. Candidate addresses and node layout require field/retail validation. F7/F8 unchanged; use F3 near apartment before scripted scene, F7/F8 as before, optional F4 after normal retry. If a useful native restart point exists, inspect authenticated reload path before implementing shortcut; full persistent instant saves remain separate goal.


## Built-in 30 FPS terminal-wait correction

Following the paired V52 field validation and the maintainer's successful complete Catch Venom playthrough with Log=0, the previously opt-in correction is automatically enabled for configured FPSLimit=30. The exact native eligibility checks and validated wait model are unchanged. Other configured caps retain native wait behavior. The old ScriptWaitCadenceTrial setting is retired; existing INIs containing it are migrated by the normal backup/repair path, preserving valid settings. No diagnostic logging is required. Native Windows and cross-level non-regression remain to be tested. Historical V52 OFF/ON reports and research instructions describe the earlier experimental build, not a current public toggle.
