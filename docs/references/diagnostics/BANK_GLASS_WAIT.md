# Stationary dual-clock script waits (#152)

## Evidence and validated pilot

The original PC rooftop cutscene in Bank Approach breaks the glass
before Spider-Man's web animation at 30 FPS; native 20 FPS is correct.
The maintainer validated the scene-specific pilot (build 483) at 30 FPS:
the log recorded initialization at tick 11534, flip 2734, with frame
wait 50 and elapsed wait 140; dispatch at tick 11674, flip 2804.
That pilot is superseded, not stacked with the fix below.

Offline analysis used the user-supplied original PE32 (SHA-256
`0a11a49f3f63d4bb15650f322d654553fc47234b01885b852a058ff074689dea`)
and CRC-verified retail TRG resources. The two bank resource variants
use independent player and class-402 glass scripts. The glass breaks
on its own command, not on projectile collision. Class 402 appears in
62 of 68 TRG resources (1,108 class-402 object records); this inventory
does **not** mean all those objects exercise the faulty dual-clock path.

## Root cause and engine correction

The common opcode 0x4280 stores a script wait F in the actor's +0x230
field. In native code, the auxiliary timing path is reached by the
original chapter/act checks (0x0803 and 0x0102); it initializes +0x2b0
to 2*F ticks for stationary waits, or 2*F+40 in the native extended
class-402 branch. Motion uses a distinct +0x2b4 path.

At 0x4691ef class 402 unconditionally decrements the frame count once per
update. The stationary elapsed helper at 0x404d6e decrements the native
60Hz tick count and clears both counters when *either* expires. This
causes the frame count to win too early with a higher update frequency.

For a positive stationary dual-clock wait, the original 20 FPS reference
has an effective elapsed limit of min(A, 3*(F+1)), where A is its native
auxiliary duration and the initialization update already consumes ticks.
The timing is rounded to the next native update. Ordinary A=2*F waits
are already below this ceiling. Short extended waits may not be.

| Configured rate | 60Hz delta | Modeled dispatch tick (F=50, A=140) |
|---|---:|---:|
| Native 20 FPS | 3 | 141 |
| Native 30 FPS | 2 | 102 |
| Corrected 30 FPS | 2 | 140 |
| Native 60 FPS | 1 | 51 |
| Corrected 60 FPS | 1 | 140 |
| Corrected 120/240 FPS | 0 or 1 | 140 |

At a validated cap of 21..240 FPS, or FPSLimit=0 (uncapped), replace two complete native instructions
with CALL/NOP sequences (authenticated original signatures):
* 0x4691ef: hold the positive frame latch when class 402 has a positive
  stationary auxiliary clock and no motion timer. The already-existing
  elapsed helper clears both counters upon expiration. Zero-delta
  updates therefore cannot prematurely exhaust the frame latch. Ordinary
  frame-only waits, motion, other classes and nonpositive counters
  use the original decrement.
* 0x406220: at initialization of the native extended stationary wait,
  cap its existing auxiliary tick count at the original 20 FPS reference
  ceiling for positive valid operands, without changing the frame latch.
  No modification is needed at the ordinary 2*F store.

There is no scene, node, resource fingerprint or opcode-specific
shatter hook in the runtime. No game asset is modified or included.
The two patches install together during verified limiter setup, using
the exact validated FPSLimit value, independent of Log and without
per-update Win32 calls. Caps 1..20 retain the original instructions.
The uncapped option is included because it can exceed 20 FPS. The
existing class-203 Venom correction remains separate and uses its own
cap-aware model (the validated 30 FPS formula is preserved). The default FPSLimit stays 30; higher caps are not a claim
of general game compatibility. These changes do not correct unrelated
animation or script timing mechanisms.

Test coverage: all positive signed-16-bit waits for both native
duration formulas, rounding against 20 FPS, simulated 21..240 FPS,
zero and irregular deltas, validated cap policy,
stationary vs moving counters, and real compiled IA-32 routines on
runners supporting 32-bit execution. Six original instruction
signatures were matched against the supplied PE32. The installer
reports `FPS-EFFECT-WAIT: native stationary dual-clock correction installed (>20 FPS or uncapped)`
when logging is enabled; refusal leaves the native instructions in
place. The new source-level version still requires in-game validation:
Bank Approach, continuation to Hostage Situation, Catch Venom
non-regression, and the final act (0x0803), at 30 FPS; repeat with Log=0.
20 FPS is a native reference/control. Additional validation: 60 FPS
and optionally 120 FPS on the bank sequence, with and without Log.
