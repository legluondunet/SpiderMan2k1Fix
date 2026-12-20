# Bank Approach: rooftop glass synchronization (#152)

The maintainer observed that the original glass breaks before Spider-Man's
web animation at 30 FPS, but the same cutscene is correct at 20 FPS.
The existing class-203 terminal-wait correction does not cover this object.

Offline analysis used the user-supplied original PE32 (SHA-256
`0a11a49f3f63d4bb15650f322d654553fc47234b01885b852a058ff074689dea`)
and CRC-verified resources from the original PKR archive:

| Resource | Nodes | Player script node | Glass actor node |
|---|---:|---:|---:|
| L1A2_T.trg | 181 | 53 | 74 |
| L1A2a_T.trg | 172 | 51 | 71 |

Both glass nodes contain the same 50-byte object record (FNV-1a
`cc85ae90`); the record itself is not distributed. The player script
uses synthetic button action 17 (native alternate web input, bit 0x80
at 0x5058af..0x5058bf). A separate class-402 actor waits, plays a sound
and dispatches opcode 0x4301. The native opcode handler at 0x469aea
calls the face-shatter routine at 0x48cff0; the two sequences are not
synchronized by a web projectile collision in this script.

## Exact timing mechanism

The native wait opcode initializes the object's update countdown at
+0x230 to 50. For chapter/act 0x0102 and class 402, the PC executable
already has a special case (0x406208..0x406226): for this literal wait,
it initializes the auxiliary tick countdown (+0x2b0) to 2*50+40 = 140.
The class-402 update at 0x4691e5..0x4691f6 decrements the former by one
per update, irrespective of the native delta. The elapsed helper
0x404d6e..0x404da7 subtracts the actual tick delta from the latter and
clears BOTH when either expires. The command interpreter dispatches on
the next update. Thus the intended elapsed guard can be prematurely
terminated at 30Hz. Constant-delta model, relative to initialization:

| Configured rate | Delta (60Hz ticks) | Modeled shatter tick |
|---|---:|---:|
| 20 FPS native | 3 | 141 |
| 30 FPS native | 2 | 102 |
| 30 FPS experiment | 2 | 140 |

These are modeled values, not yet measured scene durations.

## Trial

At configured 30 FPS, intercept only the authenticated class-402
command-list CALL at 0x469201. After the original call initializes the
specific live glass wait (original resource table/offset/count/node
fingerprint, class, vtable, actor and cursor, exact native countdowns,
no auxiliary movement, no skip or modal gates, same game thread),
replace only the fresh 50-update value with 140. This lets the
original 140-tick auxiliary countdown govern at ordinary native deltas.
The auxiliary elapsed counter, shatter function, scripts, timers,
input, and FPS cap are untouched. The other class-402 actors and the
existing Venom correction are not modified. No retained actor pointers
or per-frame repeated initial adjustment. No new INI option.

At other configured caps this hook is read-only, and only installed
when timing diagnostics are enabled. At 30 it does not depend on
logging. The diagnostic reports `FPS-BANK-GLASS: wait-init` and
`shatter-dispatch` with native tick/flip, node and countdowns. A refused
signature or state leaves the native behavior intact.

Field validation pending: return to Bank Approach at 30 FPS, observe
the complete rooftop sequence, including sound, web and window; repeat
at 20 with tracing for comparison, then 30 with Log=0. Check the
transition to Hostage Situation, and later replay Catch Venom as a
non-regression check. No generalized global timing change is proposed
before field validation.
