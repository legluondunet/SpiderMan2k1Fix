# 60 FPS presentation pacing trace (PR #216)

Keep the validated `relativenpc` interpolation and the existing 30 Hz fixed-logic pilot unchanged. This diagnostic records CPU-side QPC boundaries; it cannot measure physical display scanout or prove that successful Blts are distinct captured images.

Set [Display] FPSLimit=60 and [Debug] Log=1, FPSTimingTrace=1 as for the prior pilot. Use the same game install, level, camera path, display refresh and recording configuration. In Wine, run two independent sessions (save each log before the next):

- `SPIDERMAN2K1FIX_INTERP_MODE=relativenpc SPIDERMAN2K1FIX_PACING_TRACE=full` retains existing logging.
- `SPIDERMAN2K1FIX_INTERP_MODE=relativenpc SPIDERMAN2K1FIX_PACING_TRACE=1` skips only high-volume `WORLD-DEPTH: DRAW` and `FPS-WORLD-POSE:` log writes; other counters, errors, and render decisions are unchanged. Message formatting and diagnostic sampling remain, so this is a targeted I/O comparison, not a fully uninstrumented build.

No setting changes the frame limiter, simulation, interpolation, or DirectDraw call ordering. The mode is off without the environment variable and is available only at the 60 FPS limit with logging enabled.

Every 120 consecutive successful foreground gameplay presentation intervals, `FPS-PACING-WINDOW` reports:
- Mean/max entry-to-entry, primary Blt submission-to-submission and completion-to-completion intervals.
- Histograms (ms: <12.5, 12.5–<15.5, 15.5–<17.8, 17.8–<25, 25–<33, >=33).
- Mean/max time between Flip hooks (native logic/render and other work, **not** GPU render time), pre-wait hook work, limiter wait, post-wait/pre-Blt work, Blt including retry, and post-Blt hook work.
- No-wait count (<0.1 ms) and pre-wait work over one 60 FPS interval; diagnostic clues, not proof of dropped frames.
- Frame ID and phase durations for the largest submission interval. Context/failed-Blts/missing observations discard unfinished windows; successful long intervals are retained. The one window-report write occurs after the end timestamp and its overhead may appear in the next between-hooks interval.

Compare equal replay sections. A large between-hook time points to game/fix processing (including logging); long wait points to scheduling; long Blt indicates a CPU-side presentation stall. Even stable CPU submission cadence cannot exclude GPU/compositor/capture duplication. Compare recording disabled/enabled in separate controlled runs if required.

Portable mocked regression:
```bash
cc -std=c11 -O2 -Wall -Wextra -Werror -I ChatGPT/tests/pacing_mock ChatGPT/tests/test_fps_pacing.c -o /tmp/test_fps_pacing
/tmp/test_fps_pacing
```

## Build 502 field comparison

Full: 5,760 intervals, 58.583 submission FPS, 77 intervals >=33 ms, max 34.908 ms; quiet: 5,640 intervals, 58.739 FPS, 78 intervals >=33 ms, max 37.282 ms. Log bytes 2,381,967 -> 480,008. The worst intervals were mostly between Flip hooks (32–36 ms), with negligible limiter wait and primary Blt. High-volume log I/O is not the main cause of these stalls under the tested conditions.

## Build 503: decompose between-hook time

Disassembly of the supplied SHA-verified retail image confirms a conditional gameplay-loop wait: if the native counter at 0x6B4CA0 has not advanced since the loop started, 0x455B59 calls 0x4E5D60 with one tick. The callee polls until the counter advances. This is separate from the fix's QPC limiter. The exact 19-byte call context and 32-byte entry match the supplied executable. Added a guarded pass-through observer on just that CALL, not on all native wait callers. **No bypass or timer change.**

Existing update and render-build hook boundaries now measure spans only when pacing tracing is enabled. `FPS-PACING-STAGES` partitions the between-hooks time into native update/diagnostic wrapper, render-build/restore wrapper, conditional native wait, and residual other work (e.g. actual downstream draw submission, scheduling, and diagnostics). Scopes crossing a Flip contribute only their intersection with the measured between-hooks interval; overlapping/invalid samples are not attributed. Slow samples use submission gaps >=25 ms. Compare worst-stage values and slow-stage averages; `native_wait_hook=1` confirms the wait observer armed. This is CPU wall time, not measured GPU execution. All presentation, simulation, and interpolation behavior remains unchanged.

For build 503, use quiet mode and the same 60 FPS/relativenpc bank test without capture. Reuse the same INI. Report the full log.


## Build 504: opt-in native gameplay wait replacement

Build 503: 5,760 measured submission intervals, 123 >=25 ms (92 >=33 ms), and all 123 slow intervals coincided with the native wait. On these slow intervals the mean native wait was 24.03 ms versus 2.81 ms overall; render-build mean was 7.19 ms versus 7.13 ms overall. This supports a targeted trial, not a change to the original timer or fixed-step simulation.

With `SPIDERMAN2K1FIX_NATIVE_WAIT_TRIAL=1` and pacing tracing enabled, bypass the single verified gameplay-loop wait call only on the owning thread in stable fixed-logic 60 FPS gameplay with a live foreground limiter and a recent successful Flip. The original function is still invoked for all ineligible calls and other native callers are untouched. The trial is off by default. `native_wait_trial` reports opt-in; `native_wait_bypassed` counts skipped native waits per window, while `native_wait_calls` counts all observed calls. The simulated cadence and render interpolation code are otherwise unchanged.

Repeat the same bank gameplay for about one minute without capture, using FPSLimit=60, Log=1 and FPSTimingTrace=1:
```bash
WINEDEBUG=-all SPIDERMAN2K1FIX_INTERP_MODE=relativenpc SPIDERMAN2K1FIX_PACING_TRACE=1 SPIDERMAN2K1FIX_NATIVE_WAIT_TRIAL=1 wine SpiderMan2k1Fix.exe
```
Compare submission interval histograms and native wait counts, check gameplay speed, player/NPC animation and decor stability. Also check pause/menu transitions. Do not enable by default until the in-game test is validated.


## Build 505: validated 60 FPS path is independent of diagnostics

Build 504 was field-validated: 7,800 measured intervals, 59.990 CPU submission FPS,
7,796 intervals in the 15.5–17.8 ms bucket, zero >=25 ms, maximum 21.917 ms.
All 4,312 observed native one-tick waits were replaced. 3,901 simulation updates
over 7,800 opportunities; no missed steps, queue failures or render restore mismatches.
User validated gameplay.

At FPSLimit=60 the same authenticated fixed-step and relative NPC interpolation
path is now armed without FPSTimingTrace, with `relativenpc` the default and the
native wait replacement enabled automatically. Diagnostic report limits no longer
turn off the functional simulation or renderer. In non-traced mode the native wait
gate keeps only the last successful foreground Flip timestamp and thread; it does
not collect per-stage timestamps, histograms or window reports. All previous
eligibility, original-call fallbacks and 30/20 FPS policies remain in force.
For diagnostic A/B comparisons only, Log=1 and
`SPIDERMAN2K1FIX_NATIVE_WAIT_TRIAL=0` retain the original one-tick wait.
Pacing stage reports now call the policy field `native_wait_enabled`.

Regression test normal play with FPSLimit=60, Log=0, FPSTimingTrace=0, no
environment mode overrides:
```bash
WINEDEBUG=-all wine SpiderMan2k1Fix.exe
```
For a journal without enabling the legacy timing diagnostics, use Log=1,
FPSTimingTrace=0 and:
```bash
WINEDEBUG=-all SPIDERMAN2K1FIX_PACING_TRACE=1 wine SpiderMan2k1Fix.exe
```
Repeat at 30 FPS with no overrides; verify original cadence, pause/menu and
transitions. Field validation of this default-on build is still required.
