# SDL3 native-event rumble pilot (opt-in)

Test A, unified build 525, Windows Xbox-compatible VID:PID 045E:028E:
67 high-level event requests and 67 native-start observations before the
160-event trace budget was exhausted. 14 adapter stops, 12 cancels.
Native event flag remained on; the DI game device pointer disappeared
when our SDL3 input owner suspended it (state 0x5 -> 0x1).
Force-feedback capability and effect-object bits were never set.
Native requests and deadline progression were observed at 60 FPS.

Test B uses the native player-zero request (before any legacy DI dependency),
cancel, and player-zero native adapter stops. The gameplay-thread Flip reads
the original player-zero deadline and event gate, never modifies them,
and only renews a finite 150ms SDL output lease every 70ms while the event
is active. The exact universal input owner is the only target; ownership
change, menu/pause, focus loss, modal entry, unplug and native cancellation
discard the pending event and explicitly stop the prior owner if connected.
A stalled game cannot keep renewing the finite lease.

Current output strength is a provisional 20% of both SDL motors, motivated
by the original PC adapter's 2000/10000 force magnitude. A periodic
DirectInput force and dual-motor amplitude are not physically equivalent;
the strength is therefore not a claim of Dreamcast/PS1 fidelity. No trigger
patterns or timing modifications are introduced. Feedback in cutscenes
is not enabled in the first gameplay-only pilot.

Enable with SPIDERMAN2K1FIX_RUMBLE_BRIDGE=1. Use [Debug] Log=1 for the
bounded SDL3-RUMBLE START/STOP/failed API diagnostics. The original passive
trace remains separately opt-in via SPIDERMAN2K1FIX_RUMBLE_TRACE=1.
Default output remains unchanged, independent of Log.

Test: ordinary attacks, take damage, landing/impact; pause/resume during
an active effect, return to menu, focus loss and if possible unplug.
Report whether vibrations are physically felt and whether they stop
properly. The output API success alone is not proof of physical movement.

Portable rumble policy and confirmed retail call-signature tests passed
locally; field validation pending.
