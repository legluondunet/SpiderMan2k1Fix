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
