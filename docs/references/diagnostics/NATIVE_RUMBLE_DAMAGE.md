# Accepted player damage: optional SDL3 supplement (Test C)

Test B / unified build 526: maintainer physically felt vibration on jumps
and Spider Radar activation, but not when Skull enemies hit Spider-Man.
The log contains 11 successful SDL3 starts and 11 successful stops, no
reported SDL output failures. Original event trace reached its 160-event
budget (59 requests, 59 native-starts, 30 native-stops, 12 cancels).
Two request sites dominated: 0x4B15FF and 0x4C25A6.

Static analysis, authenticated PC executable:
- Constructor writes the player vtable address 0x53C464 at 0x4BA2A9.
  Slot +0x0C at 0x53C470 points to thiscall receiver 0x4BD890.
- The receiver checks native immunity/state flags, then subtracts damage
  from signed 16-bit health at +0xE2 (0x4BDA7A); shield overflow can also
  reduce health at 0x4BDA12. It has no direct call to 0x4794D0. The native
  handler can reject damage and can return accepted without reducing HP.
- Existing player-heading observer confirms the live player root pointer
  global at 0x6A9038. Verify this exact owner, vtable, mapped memory, and
  unchanged routine slot before observing health pre/post call.

The first-pass feature is opt-in. Enable the existing rumble bridge and
SPIDERMAN2K1FIX_RUMBLE_DAMAGE=1. The wrapper forwards the original
thiscall and result without changing health, damage, events or game timers.
Only genuine accepted health decrease, enabled native vibration gate,
and no native request during the damage receiver may enqueue a separate
180ms SDL3 pulse at the existing provisional 20% each motor. Native
events in progress or newly arriving take priority. Owner/focus/menu
boundaries discard the pending pulse; existing finite leases are used.
Shield-only contacts and rejected/invulnerable attacks do not buzz in
this pilot. It is an optional additional feedback effect, not a claim
that the PC port originally assigned one to every hit.

Independent RUMBLE-DAMAGE diagnostics (96 lines) capture accepted status,
health before/after, in-callback original request count and whether a
supplement was queued, even after the original request trace budget
is exhausted. Test specifically with stationary HP-reducing Skull hits,
then jump and radar again. Physical validation needed.
