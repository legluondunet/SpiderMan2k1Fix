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


## Built-in terminal-wait correction above 20 FPS

Following the paired V52 field validation and the maintainer's successful complete Catch Venom playthrough with Log=0, the previously opt-in correction became automatically enabled at FPSLimit=30. This exact validated model is preserved at 30 FPS. The native eligibility checks are unchanged. The later cap-aware normalization is automatically enabled for validated FPSLimit 21..240 and 0 (uncapped); caps 1..20 retain native wait behavior. The old ScriptWaitCadenceTrial setting is retired; existing INIs containing it are migrated by the normal backup/repair path, preserving valid settings. No diagnostic logging is required. Native Windows and cross-level non-regression remain to be tested. Historical V52 OFF/ON reports and research instructions describe the earlier experimental build, not a current public toggle.


### Generalized cap model

The native first body update consumes two ticks regardless of cap (0x460EE0).
Subsequent class-203 wait updates consume the actual actor tick delta
(+0x80, clamped to six by the engine), then native terminal dispatch, pulse
and successor activation contribute the three observed update intervals.
The earlier correction used a fixed two-tick update interval at 30 FPS:
reference = 3*(3+ceil(max(D-2,0)/3)), adjusted = reference-4.

For an integer cap C above 20, use the same reference but write
adjusted = reference+2-floor(180/C). At regular cadence the minimum
three-update handoff duration is floor(180/C) native ticks; the phase-aware
model yields the reference or at most three ticks late. For 30 FPS this
is byte-for-byte the former plan; for 60 FPS the adjustment is reference-1.
At FPSLimit=0, use the conservative zero-handoff budget (reference+2)
because there is no configured cadence. The engine still owns actual
elapsed-tick subtraction and event delivery. Refuse values outside the
native 16-bit range; no extra writes, per-actor pointer state, or new
hooks. This is a cap-aware compensation, not a fully variable-FPS
deadline scheduler: actual stalls or unusually clustered updates can
change the native handoff time. The nominal log spans are not measured
event times. No promise of overall playability at higher FPS.

Test coverage: all literal durations at every integer cap 21..240 and
uncapped, exact equivalence with the validated 30 FPS plan, representative
phase residues and overflow/refusal bounds, and an independent discrete
tick simulation. In-game verification still needed: full Catch Venom
at 60 FPS, 30 FPS regression, optional 120 FPS and Log=0. The independent
class-402 stationary timing fix is unchanged.

## Mysterio second-phase laser timing

### Built-in scoped rotation normalization (60 FPS)

Build 509 was validated in-game by the maintainer. On the same raw difficulty, the 20 FPS baseline and uncorrected 60 FPS fixed logic have the same 60 Hz native timer but 20 vs. 30 Hz beam updates. Restricting the comparison to dual-beam attacks without contact returns, observed yaw travel was approximately 21.19 deg/s at 20 FPS, 31.46 deg/s at 60 FPS before the fix, and 22.65 deg/s at 60 FPS with the fix. The comparison includes only three fully comparable reference and corrected attacks; player position, attack variation and rounding can change the measured mean. All 599 observed sweep-task calls were covered, 571 coefficients adjusted, with zero timing fallbacks and zero same-tick duplicates. No loss of fluidity was reported.

The integer policy uses a three-native-tick reference, actual actor elapsed ticks, and a bounded fractional angular residue to choose a legal nonzero coefficient. Native completion, direction, collision, RNG and damage logic are preserved. The authenticated generic rotation call is narrowed to the exact task constructed by the second laser attack substate, verified against the live owner task chain. Ambiguous task identity, invalid timing and other actors/attacks fall back to the original call. Other rotation task instances and FPS caps have not been validated and are unchanged.

The correction is now built in at configured `FPSLimit=60`, including `Log=0`. It remains active beyond the observer's report cap. No INI setting or environment variable is required. The former `SPIDERMAN2K1FIX_MYSTERIO_ROTATION_TRIAL` flag is no longer needed. For explicit developer A/B comparisons only, set `SPIDERMAN2K1FIX_MYSTERIO_ROTATION_FIX=0` to restore the previous native sweep at 60 FPS. Default behavior is otherwise unchanged. The shared policy is independently unit-tested at every cap from 0 to 240 and with both logging and diagnostic flags on/off. Only the functional scope/constructor/rotation hooks are installed when the observer is off.

### Independent opt-in beam observer

Set `Log=1` and launch with `SPIDERMAN2K1FIX_MYSTERIO_TRACE=1`. No `FPSTimingTrace` setting is required. Compare `MYSTERIO-TRACE`, `MYSTERIO-BEAM`, and (when the correction is active) `MYSTERIO-ROTATION` records. Beam observers are installed only when requested. The attack observer records state, substate, stage, difficulty, native tick, object elapsed tick delta, cooldown and elapsed real time; two beam channels record actual update calls, contiguous observed intervals and cumulative yaw travel in 4096 units per turn. Counters are cumulative per observed attack. Contact attempts count native collision returns, not accepted health damage; beam updates are not new projectiles. Context loss, gaps, and partially observed attacks should not be treated as completed attacks. Report cap: 600 attack reports. The cap only stops reports and beam measurements, never the built-in correction. With the observer disabled at caps other than 60, the Mysterio hooks are not installed.
