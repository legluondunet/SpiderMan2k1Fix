# Instant save state research — first arena capture (#192)

Retail source of truth: original PE32, 1,507,328 bytes, SHA-256
0a11a49f3f63d4bb15650f322d654553fc47234b01885b852a058ff074689dea.
Inspected with objdump -d -Mintel, not merely reconstructed source.

| Retail address | Observation |
| --- | --- |
| 0x46CCC2–0x46CCD0 | Allocates configured arena through 0x505470 and stores pointer at 0x6150DC. |
| 0x54F034 | Initial configured size 0x6E0000 (7,208,960 bytes). |
| 0x443C2E–0x443C4A | Four bounds at 0x60D214; first 64 bytes then remaining arena. |
| 0x457E00 | Initializes allocator; free heads 0x60D118/1C, usage 0x60D204/208. |
| 0x457C90 | Ordered free list coalescing; packed upper-28-bit size, next at +4, header 0x20. |
| 0x457EE0 | Allocation sequence counter at 0x60D22C, assigned ID at header +8. |
| 0x4581A0 / 0x458210 | Aligned allocation and deletion; adjustment byte at returned pointer -1. |
| 0x455390 | Zero-initialized object allocation through native allocator. |
| 0x4437E0 | Walks nine object list roots and destroys nonprotected objects; two additional list roots passed to 0x443AA0. |
| 0x443AD0 | Cleanup also touches audio/graphics/trigger lifecycle; not just arena. |
| 0x455FE0 | Native mode 6 rebuilds player/camera and executes restart. Does not recreate live pursuit. |

V6 replaces the abandoned checkpoint inventory with an opt-in private RAM
capture, using the existing #195 debug trace and retail SHA gate.
F3 copies the authenticated arena into a separate process-heap buffer and
captures allocator metadata, object-list roots and TRG metadata. Reject
invalid bounds, unstable metadata and invalid free lists; keep previous
snapshot on failure. F4 compares metadata only. F7/F8 retained. No writes
to native data, SPIDRMAN.DAT, or files. No claim that matching metadata
guarantees a coherent snapshot or that a heap hash proves semantic validity.
The copy can perturb frame timing and is not an atomic simulation snapshot.

## Remaining restoration work

* Find safe simulation boundary distinct from presentation and confirm no
  concurrent native allocation/asset mutation. Need global simulation state,
  pending trigger commands, RNG, clocks and command blocks.
* Identify external references and resource ownership: ordinary malloc,
  DirectDraw/Direct3D surfaces, sound buffers, active voices, file handles,
  cached resource descriptors and patch-owned state. Arena copies alone
  cannot recreate freed resources; restoring pointers after Game Over is unsafe.
* Develop selective serialization or an explicit resource reconciliation
  transaction. Test on synthetic state first, then safe same-world restore,
  then normal retry and Game Over. Preserve original progress saves.
* Do not release F4 as a restore shortcut until verified. No new gameplay
  test requested for this capture-only milestone.

Native checkpoint 68 was observed to spawn near the apartment, without
Venom. That path is excluded as a substitute for instant saves.


## V7: bounded global state capture (2026-12-04)

V6 field log confirms four captures of 7,208,960 bytes and three
successful comparisons; allocator ID changed in all three. No comparison
crossing a Game Over was performed. Re-inspected the original executable
with objdump, verified SHA-256 above.

* 0x4DE840: clears 256 DWORDs at 0x6B4214, destroys command-point
  linked list at 0x6B4708, clears 16 eight-byte pending entries at
  0x6B4688. 0x4DE94B and 0x4DE953 write index and command pointer.
* 0x4DE978: initializes restart index at 0x55804C.
* 0x4E5D80 and 0x4E5DA0: three RNG state DWORDs at 0x6B4B90,
  0x6B4B94 and 0x6B4C7C.
* 0x4E5CF0..0x4E5D5F: timer callback updates 0x6B4CA0/A4/A8
  and brackets work with byte at 0x6B4CB8. Samples before/after are
  observational only, not a synchronization mechanism.
* 0x455A66 samples clock before buffer prep 0x455A6C and
  simulation update CALL 0x455A8B; 0x455AA1 renders. This is a
  candidate native simulation boundary, not yet an installed hook.

V7 adds 1,172 bytes of privately copied global values alongside the arena,
with double sampling of non-clock globals, independent integrity hash,
and clock observations around the copy. A changed global refuses the
capture and preserves the previous slot. F4 compares those values
without restoring anything. Observed generation changes on a
level-name or TRG-pointer transition (including unloaded state), even
outside eligible gameplay. Same generation does not establish
resource identity: reuse between samples can be missed. No data-file
writes or raw snapshot export. Do not equate double sampling with
atomicity. External resource lifecycle, synchronization and verified
restoration still outstanding. No additional gameplay test requested
solely for V7.


## V8: capture at native update boundary

Verified original bytes directly from the supplied SHA-matching PE32:
0x455A8B E8 70 F9 FF FF calls 0x455400 before the mode check and
rendering. 0x443B05 E8 D6 FC FF FF calls 0x4437E0 before trigger
cleanup 0x443B0A. Both functions take no stack arguments and callers
do not consume return registers. Both 32-byte contexts checked.
Existing quick_exit_f12 hook at 0x455BF9 is distinct and untouched.

F3/F4 edges are sampled at eligible Flip and queued for the next native
update entry, with same-thread, resource, mode, pause, gates, level,
cleanup epoch and 250 ms freshness checks. Simultaneous edges ignored.
The original update and cleanup each execute exactly once. Native cleanup
increments an independent DLL epoch before destroying object lists.
The captured epoch is compared separately from the V7 observed TRG epoch.
This is a guard for the observed cleanup path, not a proof of lifetime
for every asset or resource. No game state write, no actual restore.
Only the two authenticated CALL instructions are changed. Timer
concurrency remains unresolved; before/after clock samples are not a lock.

Validation: verify F3 succeeds, F4 in same world and F4 after normal retry
without a fresh F3. No need to reach the apartment. Capture still private
RAM only. If any boundary guard refuses, investigate the log rather than
weakening the guard. Keep PR draft until field validation.


## V9: allocation inventory and differential restore preparation

V8 field evidence, log 20261204-220136: capture at 1680 succeeded
and same-world compares at 1725 and 1741 passed both integrity checks,
but root equality changed at 1741. Retry compare at 2033 reused arena
and TRG addresses despite changed native cleanup and observed epochs.

Rechecked supplied PE SHA-256 and allocator instructions:
0x457EE0–0x457EFC increments the nonzero 31-bit allocation sequence;
0x457F03 rounds size to four bytes; 0x457F97–0x457FA5 writes ID and
heap nibble; 0x457FA7–0x457FBF accounts for payload+32-byte header.
0x458000–0x458020 does so on whole-block consumption.
0x4580BF–0x45810A shrinks and returns the tail to the free list;
0x45822B–0x45825F subtracts header and payload on free. Free list
membership, not arbitrary stale header bytes, determines free blocks.

V9 walks a private arena image from each native heap start to its end,
verifies free-list membership, block sizes, allocated IDs, parent heap
and exact native Used totals. It logs aggregate inventory only.
F4 takes a second temporary copy, validates both inventories, compares
same-offset allocations with matching ID/size, counts changed payloads,
removed/added blocks and resized/reused locations. No raw bytes or
pointer values logged. Diff skipped across either world epoch or
changed bounds; no claim that same ID proves resource lifetime.
Capture retained for diagnosis if physical walk fails. Synthetic C
tests exercise valid partitions, changed payload, reused ID, removal,
addition, bad accounting, wrong heap, zero ID and unaligned size.

This is a dry-run inventory, not a restore implementation. Unresolved:
typed external resource references, allocation recreation policy,
timer exclusion and coherent simulation-global coverage. Do not copy
unknown payloads back into the live game. No extra gameplay test
required solely for the V9 milestone.


## V10: first private restore transaction, not live quickload

V9 CI passed (both Windows and unified runs). Rechecked original PE
SHA-256 and disassembly: retail multimedia callback at 0x511130 uses
a separate double accumulator at 0xADB440, increment at 0xADB4D0,
elapsed value in timer info +0xC, and repeatedly calls native tick
0x4E5CF0 from 0x5111A1 until the integer accumulator is reached.
Native pause flag 0xADB4D8 is sampled at callback entry. Native
0x455A66 samples 0x6B4CA0 into ESI, 0x455B4E–0x455B5E compares and
can wait for a tick. 0x4E5D53 may invoke audio-related 0x4E5C10,
which can itself call 0x479EE0 or 0x479940. Resetting the tick alone
would therefore be incorrect. No timer changes in V10.

A first transactional restore exercise is applied exclusively to
the temporary private F4 arena copy. Resolve the aligned CPlayer
allocation using the adjustment byte and physical header; require
same arena, root offset, allocation ID, size, vtable and type, with
the V9 cross-epoch exclusion still in place. Five scalar field
ranges, based on reconstructed ob.cpp/spidey.cpp layout checks
and retail field accesses, are copied: position, angles,
velocity/acceleration, health, webbing/reserve. Retail 0x4BAFE0–
0x4BB098 and 0x4BB0A0–0x4BB136 confirm health and webbing/reserve
access; they also show coupled timer/flags/sound work. These are
candidate fields for a private proof of concept, NOT a sufficient
player restore schema. No live data write, no actual movement or
health change, no F4 quickload. All bounds, expected bytes and
overlaps checked before copying; expected bytes serve as undo record.
Private synthetic tests exercise success, unchanged unrelated bytes,
overlap, out-of-bounds, stale bytes, ID reuse, changed class and bad
alignment. Native timer synchronization, external resource ownership,
full actor/mission state and actual live restore still outstanding.

F4 trial log reports only counts, no private pointer values. Do not
request another field test until there is a specific decision it can
resolve. Keep the existing draft PR unmerged.


## V11: opt-in native timer callback exclusion, capture only

V10 unified workflow 47436107221 completed successfully, including
the native Windows synthetic job. An independent Windows workflow
was not returned by the later commit-run lookup.

Actual supplied retail PE SHA-256 verified locally:
0a11a49f3f63d4bb15650f322d654553fc47234b01885b852a058ff074689dea.
Disassembly and raw-byte scan show exactly one immediate occurrence of
0x511130 in .text at 0x51109A. 0x511094 assigns that address to
0xADB4A8, 0x5110CC calls the verified WINMM timeSetEvent import at
0x53B1D8, then stores its ID at 0xADB498. 0x511130 uses stdcall five
arguments (RET 0x14). It advances timer-info +0xC, the double phase at
0xADB440 and increment at 0xADB4D0; 0xADB4D8 is native pause. The only
direct CALL to 0x4E5CF0 found in the disassembly is 0x5111A1 inside
that callback (this does not rule out indirect calls). At 0x515BA4,
the native timer initializes before 0x515BAD initializes DirectDraw.
The ordinary core init at first DirectDrawCreateEx is therefore too
late to safely replace a registered callback.

V11 is a deliberate opt-in exception to the inert unified DLL attach
policy: the verified launcher supplies a child-only environment marker
only when [Debug] Log=1, FPSTimingTrace=1, SaveStateTimerGate=1. The
new INI setting defaults to 0; it is not inserted into user INIs.
The launcher restores its original environment on success/failure.
The minimal attach handler checks three exact 32-byte signatures and
zero native timer ID and callback pointer. It changes only the
four-byte immediate operand before registration; it performs no
file I/O, logging, loading libraries, spawning threads or waits.
Legacy mode and ordinary default startup are unchanged. The native
callback is not replaced after registration. This early path has not
yet been field-tested; the normal static import keeps fix.dll loaded
for the process lifetime.

The gate uses interlocked CAS: nonnegative state counts active
callbacks; -1 exclusively owns a private-copy operation. Callback
entry while exclusive omits that timer notification, explicitly
pausing native time for that notification. No waiting, no catch-up
replay, no timer-counter writes. Outside capture every accepted
callback invokes original exactly once. Acquisition fails immediately
if a callback is active. Only the bounded copy and double metadata
read are performed inside the lease; allocation, logging, hashing,
inventory and private-restore transactions are outside it.
If enabled but registration or lease is unavailable, the capture
is refused instead of falling back silently. Clock image now also
includes raw accumulator, interval, timer info and native pause flag.
Under lease, differing complete clock samples refuse the copy.
Cumulative omitted callback count is logged; capture operations may
therefore perturb timing and must not be used as evidence for the
30 FPS timing defect. No claim that all external workers are excluded.

The exact portable lease implementation and pthread stress test were
compiled locally with GCC -std=c99 -O2 -Wall -Wextra -Werror -pthread.
Sequential tests and 300,000 callback / 100,000 exclusive attempts
passed. Added CI portable test and static integration contracts.
Real Windows/Wine early-attach and capture validation still pending.
No live restore, no persistent snapshots, no changed timer values.
F4 remains the V10 private trial; no field test requested until the
single V11 build is checked. Full restoration still requires
resource lifetime, typed object state, camera/scripts and clock
reconciliation. Do not equate timer exclusion with a complete save state.


## V12: clarify timer opt-in and recognize INI option

V11 Wine 11.19 field log 20261205-084644 (runtime 2.0.0-79cb6de,
30 FPS) confirmed native boundary installed, F3 at request Flip 2244
with 7,208,960 bytes, 1115 allocated blocks and 4,753,004 allocated
bytes; F4 at 2304 same epoch, integrity good, 1087 retained,
29 changed payload, 17 resized/reused, 11 removed, 54 added.
Private CPlayer transaction passed, 5 ranges, 2 changed. Both copies
report lease=0 and zero callbacks entered; no timer startup status.
This establishes inventory and private transaction, not live restore
or timer exclusion. The log does not establish why opt-in was absent.
Source review found SaveStateTimerGate missing from the INI whitelist
(unknown keys normally kept on disk); do not claim that omission
caused the disabled lease. V12 recognizes the existing manual
boolean and logs launcher effective opt-in plus runtime INI intent,
early attach intent, installation and readiness. Any runtime opt-in
without an early lease now refuses a copy rather than silently
falling back; no late patch. No change to native callback hook,
timing values, or actual game data. One diagnostic build only;
same short field test with [Debug] Log=1, FPSTimingTrace=1,
SaveStateTimerGate=1 in root INI beside launcher. If needed collect
launcher log as well. F4 remains private.


## V13: typed three-actor private trial and relative tick stamps

V12 Wine field test (20261205-100734) validated timer lease on all five
copies, equal clock samples, 0–2 reported ms copy interval, one omitted
callback, three successful player-only private transactions. Rechecked
the actual supplied PE SHA and disassembly, not only reconstructed
sources: player allocation 0x442131 size 0xEFC, vtable assignment
0x4BA2A9; camera 0x442185 size 0x2F4, vtable 0x4161EB, type 99
0x416211 and CameraList attachment 0x416258; Venom allocation
0x4E7DB0 size 0x468, vtable 0x4E969E, type 313 and BaddyList
attachment 0x4E973B–0x4E9748. Linked-list layout next +0x20 and
previous +0x34 at 0x460260. Reconstructed camera.h corroborates
tripod +0xFC and mode +0x2A0. CBody::EveryFrame at 0x460ED0 reads
current third tick minus last stamp +0x7C; bit 4 at +0x46 controls
initialization. No whole-clock rewind planned in this trial.

V13 discovers exactly one camera and Venom by walking the appropriate
validated native lists in private copies, checking bounds, heap identity,
type, vtable, backlinks, max 256 hops and uniqueness. Requires camera
tracking player and unchanged camera mode; same block identity for
all three actors; initialized actors with stamp ages 0–6. Plans
15 scalar edits across the three actors, including three rebased
last-update stamps (saved relative age under current third clock).
Uses the V10 transaction preflight with bounded edit count and applies
only to temporary private F4 image, never live objects. Timer lease
must have been requested and both complete clock brackets equal.
If grouped trial refuses, prior player-only trial remains available.
Synthetic tests cover success, unrelated bytes unchanged, cyclic list,
reused ID, changed camera target/mode, init flag, stale stamp and
unsigned tick wrap. No external reference values, scripts, AI state,
collision or pose buffers, time accumulators, allocator or audio
resources restored. Camera and Venom identification, relative time
and transaction composition are preparation only, NOT sufficient
for real Catch Venom restoration. No new gameplay test requested
solely for the milestone; keep draft PR unmerged.


## V14: Venom-specific scripted command queue and countdown trial

V13 unified and Windows x86 workflows completed successfully
(47509436364, 47509436338); grouped actor discovery has not yet been
field-tested. Re-examined the supplied 1,507,328-byte PE with objdump
and verified SHA-256 0a11a49f3f63d4bb15650f322d654553fc47234b01885b852a058ff074689dea.
The original L5A1_T.trg is 13,434 bytes, SHA-256
148728a450eda9b95212c8842a13f3ad156eeadab5e0bd0b73e0d3c40f2445f5.

Native CVenom behavior at 0x4E9B00 is more informative than the partial
reconstruction in venom.cpp:
* 0x4E9B23–31 adds CBody delta (+0x80) to elapsed (+0x350).
* 0x4E9BCB reads +0x354; 0x4E9BE5–0x4E9C2F fetches 16-bit
  delay/opcode through +0x358 (script cursor), compares elapsed, resets
  elapsed and advances cursor. 0x4E9C3C sets +0x364 from a script word.
* 0x4E99A5–0x4E99DD follows/frees command blocks from +0x35C:
  opcode at +0, DWORD count at +4, next pointer in last DWORD.
  0x4581A0 returns aligned allocations; 0x458210 deletes them.
* 0x4E9C71–0x4E9CC6 creates 20-byte opcode-8 command, length 5,
  node argument +8 and relative remaining time +0xC. Dispatch table
  at 0x4EB464 sends opcode 8 to 0x4EA67A: subtracts current object
  delta, sets +0x360 from node argument, frees command if expired.
  0x4EC88A uses that node with Trig_GetPosition.
* 0x60F768 is NOT established as the pursuit loss timer: 0x4EA4C0
  and 0x407875 set 300, 0x463D40–0x463DD7 uses it for color modulation
  and decreases by two. Do not restore it as a mission deadline.

V14 extends the PRIVATE grouped plan only when both TRG allocations
match, the 13,434-byte resource extent is identical, node count is
344, script cursor is same/aligned/in bounds, phase bytes, state/
substate and target/restart node fields match. Bounded queue walker
validates real allocated blocks, no cycles, max 64 commands, 3–64
DWORDs each, valid native dispatch IDs and exact length for opcode 8.
Matching topology requires identical allocation IDs, sizes, offsets,
opcode and count. Only elapsed and opcode-8 relative duration are
added to grouped edits; any other command payload change refuses
mission extension. No pointer copy, no command reconstruction.
Plan count rolls back on refusal and V13 private trial still runs.
Result codes in SAVESTATE-VENOM-SCRIPT: 0=accepted, 1=actor,
2=resource, 3=phase, 4=invalid chain, 5=changed topology,
6=unsupported payload change, 7=capacity. A successful result is
not proof of full AI consistency. Test fixtures cover positive
transaction, resource/cursor change, cycle, invalid length, reused
ID, node change, negative duration and capacity rollback.

No live restore or new setting; no need to test yet solely for this
intermediate work. Unresolved are changed script phases, command
recreation, complete animation/collision states, other resource
lifetimes and mission-specific globals. Keep draft PR unmerged.


## V15: pointer-free timed-command reconstruction preview

V14 unified and Windows x86 CI passed (47510357907, 47510357906).
Reverified original PE and L5A1_T.trg SHA-256 locally.
Re-read dispatch table at 0x4EB464 and the native constructors:
2=5 DWORDs (0x4E9F3B), 5=7 (0x4EA381), 6=5 (0x4EA40F),
8=5 (0x4E9CAE), 10=6 (0x4E9FFD), 11=6 (0x4EA130),
12=5 (0x4EA2B8), 13=3 (0x4E9DEA), 14=3 (0x4E9E5D),
15=3 (0x4E9D1B). The 13/14 length uses EBP=3 in interpreter.
Default dispatch IDs 3,4,7,9 are refused. Exact known lengths now
checked. Opcode 6 handler 0x4EA5E5 subtracts current CBody delta from
remaining +0xC, uses +8 as animation selector, and releases on expiry.
Its constructor sign-extends 16-bit script arguments, adds current
object delta to duration. Opcode 8 similarly controls target node.
V14 same-phase timer plan now supports both, with conservative
nonnegative argument and duration bounds. Opcode 12 handler at
0x4EA9FC depends on actor's +0x390 path buffer and +0x394 index;
it is not independently reconstructible just from five DWORDs.

V15 encodes a validated saved queue into ordered scalar records
(opcode, argument, remaining), only when every command is 6 or 8.
A separate detached preview reconstructs the five-DWORD records,
with one-based slot indices replacing native links, and verifies
the entire sequence. Empty queue supported. No native addresses or
old allocation IDs enter the logical records. Other opcodes cause
an explicit unsupported result, never a partial serialization.
No actual native allocations, game writes, or persistence. This is
a private prototype of reconstruction independent of old links.
Both saved and current private images are inspected after V9
same-epoch diff, before grouped actor checks. Log
SAVESTATE-VENOM-QUEUE includes counts, opcode bitmasks, detached
rebuild result and status (0=accepted, 1=actor, 2=chain,
3=unsupported, 4=argument, 5=preview verification).
Even if V13 group refuses, the queue evidence is available.
Synthetic tests cover two commands, an empty current queue,
logical reconstruction of saved order, corrupt link, unknown
semantics, invalid argument and exact-size rejection. A native
allocator adapter and coherent mission restoration remain undone.

Next: validate consolidated V15 in a short existing-level field test
after CI. V13/V14 have not yet been field-tested; these observations
are needed before selecting additional command schemas or attempting
native reconstruction. Do not request reaching the apartment yet.


## V16: path-backed command subset observed in V15 field test

V15 field log 20261207-173051: 2 F3 captures, 3 successful private
three-actor transactions, all five leased copies stable. All three
phase extensions refused (result 3); actual single-command queues
were opcode 11 and 12, not 6 or 8. Reverified supplied PE and TRG
SHA-256. Dispatch table at 0x4EB464 identifies handlers 11=0x4EAF0D,
12=0x4EA9FC. Constructor 0x4EA130 creates opcode 11 with X/Z fixed
point coordinates at +8/+C and completion flag +0x10. It starts
animation 7 and uses a path of 32/48/64 samples (0x4EA0A2..E8).
Handler tests animation/frame, advances index by object delta,
copies XYZ, releases path at end and marks completion until
animation ends (0x4EB031..0x4EB0DA).
Opcode 12 constructor 0x4EA2B8 uses two TRG node IDs and a 48
sample path. Handler advances index, releases path at completion
(0x4EAB18), then uses separate actor-owned helper +0x398 in its
zero-index branch (0x4EAD63). Shared path constructor 0x4ECD80
stores count +0x38C, allocates count*12 bytes at +0x390,
writes fixed-point XYZ records, resets index +0x394.

V16 adds independent single-command detached preview for active
paths (and opcode 11 completed animation phase without a path).
Requires supported count/index, native allocation extent and
distinct owner/resource/command allocation, no helper object,
validated TRG extent and in-bounds aligned script cursor. Encodes
script offset instead of pointer, elapsed, enabled, animation/frame,
command scalars and trajectory samples; rebuilds detached command
and path arrays, verifies them; no game calls or writes. For opcode
11 completed phase stale count/index normalized in detached copy
only. Reject opcode 12 zero-index/helper phase, multiple commands,
unknown semantics. Existing V15 6/8 path stays unchanged.
SAVESTATE-VENOM-PATH reports both images including cursor offsets,
animation/frame, count/index, helper presence and rebuild outcome.
Status 0 accepted, 1 actor, 2 chain, 3 not single, 4 other opcode,
5 phase/resource, 6 arguments, 7 secondary dependency, 8 buffer,
9 preview. Synthetic tests include active 11, completed 11, active
12, corrupt index/pointer/cursor, helper and bad node. Cross-phase
restoration still not implemented; script offset and trajectory
are necessary but insufficient without animation and helper state.
No real quickload, no new settings. Do not merge draft PR.


## V17: opcode-12 post-path helper dependency inventory

V16 both CI workflows passed (47880764680, 47880764705), not yet
field-tested. Reverified original PE and TRG hashes using sha256sum
on maintainer's files, disassembled 0x4EA9FC..0x4EAF0D,
0x4F6F00..0x4F754A, 0x4F8E20..0x4F90ED, 0x4088A0,
0x412350 and 0x40DA90. At path completion, 0x4EACF9 allocates
0x190 bytes and calls 0x4F6F00, stores helper at Venom+0x398,
starts animation 15. Helper class vtable 0x53C784; constructor
creates child size 0x78/vtable 0x53C758 at +0x17C. Child has
1..40 points (count +0x3C), array +0x40 stride16, records +0x64
stride28 with individually owned effect pointer +0x14 (size 0x68,
vtable 0x53B39C), strip +0x68 size 0x58/vtable 0x53B420 with 2x
point count and its own stride16 array. Constructor consumes RNG
and inserts effects/strip into global lists; destructor frees
strip, each effect, record array and base points (0x4F9060).
0x4F7270 computes position using span +0x108, origin +0x10C and
direction +0x170. 0x4F7310 updates phase +0x180 by step +0x184
times elapsed third tick, then updates stamp +0x7C; phase starts
0x800 and completion checked at 0x1000 by 0x4F72F0.

V17 checks only single opcode 12 post-path phase, node arguments,
distinct typed aligned allocations, bounds/extent, point count,
strip shape, effect vtables, TRG signature and relative clock age.
Extracts pointer-free subset of helper scalar fields and both
point arrays; no complete effect/segment serializer, native
allocation, list reconstruction or geometry application. Rebases
stamp in detached arithmetic under stable leased clock samples.
Conservative rejection of phase outside 0x800..0x1000, age >6,
missing/aliased graph blocks; not proof of graph lifetime outside
private image. SAVESTATE-VENOM-HELPER codes: 0 accepted, 1 actor,
2 command, 3 phase, 4 object, 5 graph, 6 clock. Report includes
phase, age, point count, allocation count (including actor,
command, TRG), stamp preview. Tests positive synthetic graph,
stale stamp, count overflow, alias, bad class/strip and active
path refusal. No live restore, no default change. Next consolidate
V16/V17 field evidence with short Catch Venom F3/F4 test after CI;
no claim that helper phase will be encountered on every run.


## V18: detached animation accumulator model

V17 CI passed (47887535615, 47887535604); no new runtime log
provided yet. Verified original PE SHA256 and L5A1_T.trg again
locally. Disassembled 0x460C10–0x460E7D and 0x4EAF0D–0x4EB0DE.
Animation setup selects resource using actor byte +0x1F and the
68-byte-stride table rooted at 0x6B245C; checks animation index
against the resource count and reads length from entry+8.
The native update at 0x460DA0 uses signed frame +0x128,
fraction +0x146 (16.16), speed +0x14C, delta +0x80 (substitute 2
if zero), direction byte +0x141 (1 forward, FF reverse, others
no increment), mode +0x140 (0 clamp, 1 wrap once), end +0x144,
cached length +0x148 and completion +0x142. It preserves fractional
remainder even when clamping to the end. Opcode 11 handler checks
animation 7 and completion byte; frame and animation alone do not
suffice to represent its progression.

V18 adds a detached scalar representation and single-update
reference model restricted to valid nonnegative frames/speed,
rate <=0x100000, delta <=6, length <=32767, known mode/direction.
Rejects any result still out of bounds after the native single
wrap. No live edits, no native calls or resource pointer replay.
Reports the saved/current scalar snapshots and one modeled update
(SAVESTATE-VENOM-ANIM). This is an offline model based on cached
length, NOT authentication of the external animation resource,
actual next-frame observation, complete pose state or cross-phase
restore. Status: 0 modeled, 1 actor absent/invalid, 2 shape outside
supported subset, 3 unsupported resulting frame.
Synthetic fixtures cover capture, subframe carry, default delta,
clamp/finish, both loop directions, stopped animation, invalid
inputs and rejection without modifying output. Keep V13–V17 trials
unchanged. Consolidate next field test in one build; no additional
user test required for V17 separately. No actual quickload yet.


## V19: detached cross-phase subset plan

V18 both CI runs passed (48060678658, 48060678674); no post-V15
field log available. Reverified supplied PE and TRG SHA256 locally.
Confirmed TRG loader 0x4DEC8D records node count at 0x6B4670,
0x4DECB6 records table at 0x6B466C, and 0x4DECBE..0x4DECD6
adds resource base to each node offset in place. Original file
has signature _TRG, version 0x00010002, 344 entries, first offset
1388, last 13432 and end marker 255. V19 checks relocated table
bounds, strict ordering and end marker; compares normalized
relative offsets and remaining resource bytes. This is equality
of two captured runtime resources, not full authentication of
all resource mutations against the CD. Same actor allocation
and arena bounds required for the phase trial.
Confirmed script delay read 0x4E9BEB, sentinel -1 and unsigned
elapsed comparison 0x4E9BEE..0x4E9BF9, elapsed reset and opcode
read 0x4E9BFF..0x4E9C1B. V19 reports bounded cursor-relative
offset and the phase differences that previously caused a
generic V14 refusal. No claim of instruction-boundary validation.

Compose V15 typed timed queues / V16 path-backed single commands
with V18 animation scalars into detached source and destination
bundles. Build a fresh detached replacement plan from the source
bundle, with original animation accumulator (not next frame),
logical command links, path samples and relative script cursor.
Require both subsets to be understood; refuse helper-backed
phases (V17 is inventory only), bad resource, unsupported
commands/animation. No native allocator/list/pose/global
restoration or actual quickload. Phase state/substate and flags
are recorded scalar values, not replayed into native object.
SAVESTATE-VENOM-PHASE result 0 detached subset accepted, 1 actor,
2 resource, 3 cursor, 4 chain, 5 dependency, 6 animation,
7 reconstruction. Difference mask: 01 cursor, 02 enable,
04 flags 34C/34D, 08 state/substate, 10 target/restart,
20 count/opcode mask, 40 path/helper presence, 80 elapsed.
Mask is not exhaustive equality of all payloads. Kinds 1 timed
(including empty), 2 path. Synthetic tests simulate opcode 11
saved / opcode 12 current, current empty queue, relocated table,
malformed resource/cursor, helper and animation rejection,
unchanged input image. The original V14 actual private edits
remain phase limited. No new settings; one consolidated field
test for V16–V19 needed before further reconstruction work.


## V20: bounded helper geometry record and actor preflight

Windows V19 field log 20261209-074524: F4 1527 helper 38 points
to active path; 1539 helper 38 to 40 points (47 to 49 allocations);
1760 accepted empty queue cross-phase; 1833 phase actor guard refusal.
Group actor trial rejected three comparisons. V20 keeps the existing
acceptance decisions unchanged, adds a versioned little-endian
detached geometry record, exact size validation, encode/decode/re-encode
byte equality, clock age check, and explicit unresolved effect slots.
Record length 60+48*n (1884 bytes at 38, 1980 at 40). This is only
the existing V17 scalar/point subset, not complete native helper state,
not a persistent save format. No matrices, segment record payloads,
effects, global lists, native allocation or pose reconstruction.
V19 still refuses helper phases. New preflight log reports saved/current
class presence masks, allocation identity, initialization, stale stamps,
alias, camera target/mode, bounds, player plan result. Bits 1/2/4:
player/camera/Venom. Diagnostic only; does not weaken existing guards.
Synthetic tests cover 38/40 counts, valid 1-point native graph capture,
invalid count, length, age, unchanged output on invalid decode, actor
identity change. No performance changes or actual quickload.


## V21: detached per-segment oscillator and effect scalars

V20 unified CI succeeded (48255526022); no V20 runtime log yet.
Reverified retail SHA-256 using the supplied PE. Inspected constructor
0x4F8E20–0x4F9039, segment update 0x4F90F0–0x4F9729, effect
constructor/destructor 0x40DA90–0x40DBCE, setters 0x408C70–0x408D4A.
Segment record (28 bytes): base XYZ +0..8 set at 0x4F9121; amplitude
+0xC, rate +0xD, phase WORD +0xE initialized by constructor; signed
offset +0x10 and interpolation fraction +0x11 used at 0x4F95F1
and 0x4F964B. Effect pointer +0x14 not retained. 0x4F9634 writes
effect position +0x10..18, 0x408CC0 sets color +0x40, dimensions
+0x54/+0x56 initialized in constructor/setter. Destructor checks
ownership byte +0x44 and resource pointer +0x48; V21 records
ownership/presence booleans only, not pointer or texture identity.
Per-segment wave uses (rate*third_tick+phase)&0xFFF at
0x4F9439..0x4F9451. Rebase phase modulo 4096 to preserve angle
under destination tick, including unsigned wrap; validate the next
six equal tick increments. Other wave mode uses global tick directly
(0x4F94D2) and is not modeled. Capture wave vector/enable as scalars.
Detached record array; no native effect reconstruction, global list
membership, texture/resource authentication, RNG, full helper pose,
or live restore. V19 refusal of helper-backed phases unchanged.
V20 geometry wire format unchanged (additional segment scalars not
part of VHG1). Synthetic tests cover actual graph extraction,
40/38 slots, wraparound and unchanged output on invalid input.
New log SAVESTATE-VENOM-SEGMENTS. No performance changes.


## V22: wait command shape and shared effect resource identity

V21 field log 20261211-030152: both 38-segment helper scalar
previews accepted (wave=1, no owned/missing textures), group private
actor plans 3/3 accepted. F4 1116 current mask 0x4040 = 6+14,
order not established by mask. Original PE SHA256 verified locally.
Disassembly 0x4E9E1C..0x4E9E84: command 14 allocates 12 bytes,
header opcode/length plus link; sets actor +0x218 bit 0x100 and calls
0x471EA0 with argument 0x80F1 and actor position. 0x4EA573 waits
while that bit is set, then unlinks and frees command. V22 logical
queue supports the exact 3-word record, including mixed 6/14 and
captured wait bit; no external completion replay, so cross-phase
acceptance still explicitly refuses opcode14. First/last opcode and
wait count/flag logged. No change to old private actor edits.
Web effect ctor 0x4F8F77 pushes 4 to setter 0x408CF0. Setter bounds
index 0..28 and loads table 0x56EA64[index], writes +0x48/+0x4C;
render 0x40DE02 consumes +0x4C. Destructor frees +0x48 only if
ownership byte +0x44 set. V22 includes opaque slot4 value (0x56EA74)
in before/after metadata comparison under existing capture guard.
Classifies only non-owned effects with both pointers equal to the
nonzero captured slot. No pointer dereference, no texture content or
lifetime authentication, no old address reuse. Animated/changed frame
pointer is intentionally unresolved. New texture identity counts log
and tests for mismatch and owned resources. No actual restore, FPS
change or new INI. CI and runtime validation pending.


## V23: opcode 14 visual-transition completion model

Both V22 CI runs passed (48703623333, 48703623307). No V22
field log yet. Reverified supplied retail PE SHA256 and disassembled
0x4E9E1C..0x4E9EA6, 0x4EA573..0x4EA5E5, 0x471EA0..0x471FFA,
0x4EC554..0x4EC825, 0x460BC0..0x460BFE. Correction to earlier
external-owner hypothesis: opcode14 sets bit 0x100 at +0x218 and
launches a positional sound (0x80F1 through 0x471EA0). Its handler
waits for the bit to clear, and CVenom's own visual transition code
clears it at 0x4EC664..0x4EC66D; no audio completion test at that site.
In Catch Venom constructor also sets bit 0x1000 at 0x4E9E9D.
The fade branch tests incompatible bit 0x80, adds object delta to
hold +0x45C, if <50 increases shade +0x3AC by 2*delta (max255);
otherwise reduces brightness +0x454 by 4*delta, clamps at zero,
then decreases shade by 2*delta. Strict negative shade result
(JNS 0x4EC651) clears wait bit, shade, hold and byte +0x33D;
also updates render flags, native color and actor flags. V23 only
models the three counters and wait bit, bounded delta 1..6,
nonnegative brightness/shade <=255, initial hold <=512, and no
simultaneous bit 0x80. It predicts one scalar step and a constant
delta completion projection (not a measured next frame or guaranteed
time). Native changes to rendering, actor flags, other AI, sound,
global state and command removal are not reconstructed. V19
cross-phase refusal for opcode14 remains intact. Added synthetic
tests for transition threshold, saturation, strict-negative clear
including exactly-zero case, mixed queue capture and rejection.
New SAVESTATE-VENOM-FADE diagnostic. No FPS change, live restore
or persistent file. Consolidate V22/V23 field test.


## V24: composed detached Venom plan

V23 field evidence 20261211-032840: 38/38 shared slot4 effects,
mixed queue 6 then 14 in both snapshots, two accepted fade counter
models, two accepted V19 path-to-path plans. V24 composes the prior
typed models in a separate read-only trial without changing V19.
Both images must have matching actor allocation, arena and normalized
TRG resource, with stable captured clocks. Kinds 1 timed, 2 path,
3 helper (single opcode12, geometry roundtrip, rebased segments,
all effects classified slot4 and equal nonzero captured table value),
4 fade (single wait command within supported queue and consistent
wait bit/counters). Unsupported concurrent fade bits refused.
Output includes saved phase, saved animation, logical command
links, path or helper subset or fade counters. Current image is
also checked. No native references replayed; blockers are union
of source/current requirements. Mandatory masks 01 world/actors,
02 animation pose, 04 native command allocation/unlink, 08 script
instruction boundary. Additional 10 helper native matrices/lists,
20 texture lifetime/content, 40 global wave, 80 native fade flags
and audio. These categories are known incomplete areas, not an
exhaustive native dependency proof. Status 0 composed subset only;
1 actor, 2 resource, 3 phase, 4 animation, 5 queue, 6 helper,
7 helper geometry/segment/texture validation, 8 fade. Output
unchanged on refusal. Synthetic tests include path-to-fade,
fade-to-path and helper scalar composition/texture rejection.
No live restore, persistent file, or FPS changes.


## V25: private allocation lifecycle rehearsal

V24 both CI passed (48706700347, 48706700296); no V24 field
test yet. Expose both detached V24 composites for a separate
private ownership/size manifest: command records, path array,
helper, web, point array, record array, per-point effect, strip,
strip point array. Retained actor and TRG excluded. Borrowed
resource slot4 is never counted or retired as an allocation.
Parent-first staging and reverse retirement are abstract
bookkeeping, not native constructor/destructor order. Validate
logical command links and requested object sizes. 38/40 helper
cases request 45/47 blocks (excluding actor and TRG), 7468/7828
payload bytes; peak staged coexistence 15296 bytes excluding
allocator overhead. Rehearse every staged allocation failure
with zero remaining staged slots and unchanged old graph;
success stages new graph before retiring old private graph.
SAVESTATE-VENOM-LIFECYCLE reports counts, requested bytes,
peak, rollback cases and mandatory blocker mask. No actual
allocator calls, native init, native unlink, resource lifetime
guarantee, live restore or FPS change. Synthetic tests include
38/40 both directions, path, fade queue, bad link, owned texture.
Combine V24/V25 field validation. Native list membership and
initialization are still unresolved.


### V25 field validation — 2026-12-11 03:46:25 (Linux/Wine)

Runtime log identifies fix build 8c02254, trace_version=25, original
retail SHA-256 verified, Wine 11.19, limiter target 30 FPS. Seven
captures and seven comparisons report valid arena integrity.
Five composites accepted, all five lifecycle rehearsals succeeded:

| Flip | Saved/current kind | Current → staged blocks | Rollback cases |
| --- | --- | --- | --- |
| 1464 | path/path | 2 → 2 | 2 |
| 1513 | helper/helper (38 points) | 45 → 45 | 45 |
| 1555 | path/path | 1 → 2 | 2 |
| 1651 | path/path | 2 → 2 | 2 |
| 1740 | helper/path (40 points saved) | 2 → 47 | 47 |

98 simulated failure positions passed in aggregate; peak private
payload coexistence observed 14936 bytes at flip 1513. At flip 1740,
40/40 saved effects matched shared slot4; geometry and segment
previews passed. Both mandatory blocker masks 0F and 7F remain.
Two composites correctly refused at flips 1853 and 1932 (status 5
on both snapshots): single opcode15, mask 0x8000, animation 8,
script cursor offset 1990; private animation and phase-limited
actor models still accepted. Do not equate this with validated
opcode15 command semantics or native restore readiness.
Observed stable gameplay windows: 120 Flips in 3995–4001 ms.
No native allocation, native list edits or live restore validated.

Next: authenticate opcode15 construction, update, completion and
dependencies against the original retail PE before extending typed
command support; separately establish native list membership,
constructor/destructor side effects and resource lifetimes.
Do not enable F4 restore or merge the diagnostic PR yet.



## V26: opcode15 observation, not reconstruction

The original retail PE was not available in the current workspace.
Do not claim new disassembly verification. The existing V14 inventory
already records opcode15 as a three-word allocation (opcode, word
count, next link). The public spidey-decomp venom.cpp describes the
generic queue allocation and unlink, and Lookaround uses animation 8,
but it does not establish opcode15's handler or completion condition.
Animation 8 alone is insufficient to identify that command's behavior.

V26 adds a private observation of a single validated opcode15 record:
relative script cursor, elapsed, actor state/substate, flags +0x218,
animation/frame/completion and path/helper presence. Reuses the
existing validated resource, phase and animation readers; rejects
malformed records and cycles. Only runs at F4 when opcode15 appears
in the existing queue inventory. No native writes, calls, new hooks,
new options or FPS changes. Existing composite acceptance is unchanged.
Synthetic fixtures cover valid observation, invalid size/self-link,
non-opcode15, and composite refusal in either direction and both
snapshots with unchanged output. No live restore, no persistent file.
No additional field test required until a consolidated diagnostic build.
Further support requires authenticating the opcode15 handler against
the original PE, not inferring semantics from animation 8.



## V27: independent detached manifest validation

V26 both CI runs passed (48709024555, 48709024553); no new runtime
evidence. V27 checks the complete private ownership manifest before
staging or retirement: total size, command prefix and exact forward
links, known object kinds/sizes, unique expected helper hierarchy,
effect count and parent, shared slot4 only for effects, and point,
record and strip array dimensions. This checks our schema, not native
list membership or constructor order. Invalid graph staging leaves
the output pool unchanged. Partial pool checks reject non-binary
occupancy and size overflow; all staged allocation failure positions
also compare the complete old private pool with its reference image.
Synthetic fixtures exercise malformed sizes, links, owners, kinds,
texture slots, counts and occupancy. Existing V24 acceptance and
opcode15 refusal unchanged. No native writes, native calls, new
hooks or settings; no change to 30 FPS. No additional isolated field
test requested. Native list membership and resource ownership still
require separate evidence.



## V28: camera and baddy list membership inventory

V27 both CI runs passed (48709678053, 48709678078). V28 reuses
the previously authenticated CBody next +0x20 and previous +0x34
layout for captured roots[1] (camera) and roots[2] (baddy). Other
captured roots, including effects, are not assumed to be CBody
lists. The F4 report walks at most 256 items per list in each
private image, verifies physical allocation extent, backward links,
nonzero class and unique allocation offsets. Refuses comparisons
on malformed lists or shared allocations across these two lists.
Matches offset, allocation ID, size, class and type; counts retained,
removed, added and relative reordering among retained entries.
SAVESTATE-BODY-LISTS: validity masks (camera=1, baddy=2), alias
flags, compared flag, followed by six counts/flags per list:
saved,current,retained,removed,added,reordered. No addresses logged.
This is membership observation, not proof of object lifetime or
native insertion/removal order. Only on F4 before private edits;
repeated inventory walks can add diagnostic overhead. Synthetic
fixtures cover unchanged membership, allocation reuse, cross-list
alias, cycle, incorrect previous link, reorder and removal. No live
restore, new hooks, settings, or FPS changes. Opcode15 remains
unsupported. Next consolidated runtime test should include V26–V28.



## V29: detached same-membership topology rehearsal

V28 both CI runs passed (48711845048, 48711845083). V29 uses
the already captured camera and baddy inventories, maps matching
allocation identity/class/type to local one-based slots, then
rehearses unlink/reinsert operations in a private doubly linked
list until the saved order is reached. Each operation validates
the complete list: bounds, unique visits, reciprocal previous links,
head/tail and count. Final traversal must match the saved slot order.
Lists with added/removed/replaced members are explicitly blocked;
native construction, destruction and cross-list migration are not
modeled. Empty/unchanged lists require zero moves. Report
SAVESTATE-BODY-TOPOLOGY gives compared, success and membership
blocked masks (camera=1, baddy=2) and move counts. No native
addresses, writes, calls, new hooks, settings, FPS changes or live
restore. Synthetic tests include unchanged/reordered lists, missing
or reused members, malformed local links, and reversal of 256 slots.
V26–V29 should be validated together in the next field session.
Opcode15 and effect-list layouts remain unauthenticated here.


### V29 field validation — 2026-12-11 04:22:34 (Linux/Wine)

Log SpiderMan2k1Fix(20261211-042234).log identifies trace_version=29
(build display ae4b9a4), SHA-gated retail PE, Wine 11.19, limiter 30.
Nine F3 captures and nine F4 comparisons have integrity_ok=1, active
timer lease and equal sampled clocks. Copies 0–3 ms; other workers
not excluded. Ten steady 120-flip windows 3986–4009 ms.
All nine body inventories valid (saved/current masks 3, aliases 0).
Eight comparisons retain one camera and one baddy each, both topology
bits set, zero moves. At flip 2067 the baddy list still has one member
but retained=0, removed=1, added=1; camera retained, topology ok=1,
membership_blocked=2. Actor preflight found=7,7 identity=4 and
camera_mode_changed=1; composite result=1. Roots, observed/cleanup
epochs and TRG unchanged. This establishes an identity mismatch,
not its exact cause or constructor order. Native game-over follows
later, at flip 2183. Do not equate root equality with lifetime.

Composite/lifecycle accepted four pairs:
824 helper38 saved/path current: 2->45 blocks, 600->7468 bytes;
958 helper40 saved/path current: 1->47, 24->7828;
1028 helper40 both: 47->47, 7828->7828, peak 15656;
1515 path saved/helper40 current: 47->2, 7828->600.
All 141 staged failure positions rolled back in private bookkeeping.
All accepted plans retain blockers 0x7F. Four opcode15 comparisons
refused (1214,1341,1661,1788), one actor identity refusal (2067).
Six valid opcode15 observations: cursors 1990 and 2026, state
16384/substate 1, flags 0x8000, animation 8, no path/helper.
At cursor 1990 elapsed 163->261 and 460->514, frames 18->4 and
40->4. At cursor 2026 elapsed 45 and 257, frames 22 and 2.
No handler/completion semantics established by these observations.
V26–V29 validated within observed diagnostic scope; nonzero topology
moves remain synthetic-only. No live restore, persistent save, or
30 FPS script fix established. Next prioritize actor lifetime boundary,
native construction/destruction and camera mode dependencies; do not
relax identity guards or merge PR195. No additional isolated test
needed immediately.



## V30: actor identity component and camera dependency observation

The V29 field refusal at flip 2067 motivates this refinement.
On grouped preflight refusal with stable clock samples, distinguish
payload offset, physical header offset, allocation ID and allocation
size changes (actor masks player=1, camera=2, Venom=4). Report
camera +0xFC relation to independently resolved actors, not an
address (0 absent, 1 null, 2 player, 3 camera, 4 Venom, 5 other,
6 ambiguous); unknown targets are never dereferenced. Observe
the +0x2A0 word on both sides, without inferring its semantics.
SAVESTATE-ACTOR-LIFETIME supplements the existing preflight
line without additional arena scans or new hooks. No new proof
of native construction/destruction, no change to identity guards,
no native list writes, no live restore. Synthetic fixtures cover
all identity components, reused ID at same location, camera
mode difference, known/opaque/null/missing targets. No change
to FPS or settings. The previous field log cannot establish which
identity component changed; this needs a new observed refusal,
which can be grouped with subsequent work.



## V31: helper and graphical effect allocation identity inventory

V30 both CI runs passed (48713202757, 48713202667). Reuse the
already validated helper graph metadata from successful F4 helper
previews, with no additional native arena scans. Slots 0..2 are
actor, command, TRG; slots 3..8 helper, web, points, records,
strip, strip points; subsequent slots are individual effects.
Compare offset/ID/size in the same captured arena. Log matching
external dependency mask and matching/reused core-role masks,
effect counts retained/removed/added, same-header identity
mismatches, retained effects at changed record index, and
cross-role header reuse count. Refuse comparison unless both
helper previews succeeded and the inventory is unique and complete.
These are allocation candidates, not proof of native object lifetime
or list membership. No serialized pointers, native list edits,
texture retirement, native calls, FPS/settings changes or live restore.
Tests cover identical inventories, same-header ID changes, different
bounds, alias refusal, record index changes and cross-role reuse.
No isolated runtime test requested. Effect-list link layout remains
unverified; do not assume CBody offsets apply.



## V32: detached shared texture borrower accounting

Track occupied effect slots borrowing logical texture slot4 in
the existing private allocation pool. Reconcile the count with
the manifest on each stage and retirement. Every failed stage
must clear all new borrows while leaving the old pool unchanged.
Successful trial verifies simultaneous old+new borrow counts and
retirement of only the old local borrows. Slot4 is external and
never appears as an owned allocation, including when local counts
reach zero. A helper trial requires SPIDER_BLOCK_TEXTURE_LIFETIME
to remain set. New SAVESTATE-VENOM-RESOURCE-BORROWS reports old,
new, peak, after, rollback and lifetime blocker. This does not
inspect or modify a native reference counter, prove global resource
lifetime, enumerate other borrowers, or invoke a release. Tests
cover 38/40 both directions (78 peak), helper/path both directions,
zero-borrow phases, missing blocker, corrupted count and staging
failure after effect creation. V31 CI was still running when
this work began. No new arena scans, native calls, FPS/settings
changes or live restore. Real texture lifetime remains a blocker.



## V33: combined private rehearsal and scalar undo verification

V32 both CI runs passed (48713784215, 48713784237). Rehearse every
prefix of validated scalar edits on the private F4 image, including
the complete prefix before publication; undo in reverse order and
verify the expected bytes after each interruption. Rehearse the full
forward operation and undo; compare full-image hashes before/after.
Only after success run the existing private grouped edit trial.
SAVESTATE-SCALAR-TRIAL records fields, changed fields, rollback cases,
forward and hash checks. SAVESTATE-UNIFIED combines independently
observed body topology (bit 1), detached composite (2), ownership/
borrow lifecycle (4), grouped scalar rehearsal (8), and same-phase
script edit (16). private_ready means the first four independent
trials passed; it is NOT an integrated live transaction, and same-
phase edits remain separately reported. Every result retains base
world, pose, queue and script-boundary blockers. No new hooks,
settings, native writes or FPS changes. Tests cover invalid scalar
plan refusal, byte-for-byte unchanged fixture, and partial evidence
or inconsistent lifecycle rejection. Future work requires actual
native dependency evidence, not removal of these guards.



## V34: batch effect allocation lookup

Avoid a complete allocator inventory and separate header search
for each independent segment effect. Resolve up to 64 requests
of equal minimum extent using one full inventory validation and
one sorted physical-header walk. Require every pointer to satisfy
the same alignment/adjustment/bounds/extent and allocated-header
checks as the individual resolver. Reject duplicate headers;
preserve caller order and leave output unchanged on any failure.
The helper uses this for its 1–40 effect records, still checking
vtable and cross-role aliases against the whole graph. At 40
effects the effect lookup portion needs two passes instead of
40 inventory and 40 header searches; total F4 time improvement
is not yet measured. No persistent cache, native pointers in
serialized output, new hooks, settings, FPS changes or live
restore. Synthetic tests compare batch and individual results,
unsorted input, duplicates, misalignment, invalid extent,
bad adjustment, malformed arena and untouched output on refusal.
V33 CI was still running when this change was prepared.



## V35: reuse validated helper state for diagnostics

V33 both CI runs passed (48714500796, 48714500804). Reuse the
successfully decoded private helper snapshot for geometry and segment
diagnostics (one decode attempt per side rather than three).
Return the validated logical state only on success; failed decode
cannot supply geometry or segment data. Keep allocation identity
comparison and all resource guards. The composite model deliberately
retains independent input validation. No cache across captures.
The helper-cost line records two decode attempts, valid flags and
wall-clock duration including diagnostic logging, excluding composite;
not a render FPS measurement. Tests compare results against the
previous independent wrappers, including unchanged output on failure.
V34 CI was still running when this change was prepared. No new
settings, hooks, live restoration or FPS change. Next field test
can cover V30–V35 together; further native reconstruction requires
authenticated executable evidence and lifecycle/resource semantics.


## Offline source research after V35

Both V34 workflows (48714676540, 48714676647) and both V35
workflows (48714842790, 48714842868) passed. This does not substitute
for field validation.

Source-guided candidates from spidey-decomp at pinned revision
[f8a0392](https://github.com/krystalgamer/spidey-decomp/tree/f8a039248908e085f8fba8106769aea7f8f9de67):
- [bit.cpp, CBit attach/delete](https://github.com/krystalgamer/spidey-decomp/blob/f8a039248908e085f8fba8106769aea7f8f9de67/bit.cpp#L1567-L1600)
  and [layout validation](https://github.com/krystalgamer/spidey-decomp/blob/f8a039248908e085f8fba8106769aea7f8f9de67/bit.cpp#L2274-L2289)
  suggest previous +4 and next +8, distinct from CBody links.
  CBit also increments/decrements a global count; constructors and
  destructors cannot be modeled as list operations alone.
- [CFlatBit / CFT4Bit layout](https://github.com/krystalgamer/spidey-decomp/blob/f8a039248908e085f8fba8106769aea7f8f9de67/bit.cpp#L2222-L2248)
  is consistent with the effect's observed size and offsets.
  [CFT4Bit destructor and SetAnim](https://github.com/krystalgamer/spidey-decomp/blob/f8a039248908e085f8fba8106769aea7f8f9de67/bit.cpp#L1717-L1767)
  suggest that the +44 flag controls destruction of an animation
  frame array, and +48/+4C reference animation/frame data,
  not a texture object directly. The shared slot4 is therefore
  better regarded as an opaque shared animation-resource candidate.
  Legacy field names in the diagnostic are raw labels, not
  verified semantics: +3A may be protection rather than visibility;
  +54/+56 may be animation speed/scale rather than dimensions.
  Preserve all existing guards and raw values.
- [CGPolyLine constructor/destructor](https://github.com/krystalgamer/spidey-decomp/blob/f8a039248908e085f8fba8106769aea7f8f9de67/bit2.cpp#L80-L136)
  and [layout](https://github.com/krystalgamer/spidey-decomp/blob/f8a039248908e085f8fba8106769aea7f8f9de67/bit2.cpp#L279-L292)
  fit the observed strip size 0x58, count +3C and array +40.
  The source suggests a separate graphics list and owned segment
  array. Exact retail class, list head and constructor/destructor
  paths still need verification.
- The source Venom constructor is incomplete and its Lookaround
  routine does not establish opcode15's command dispatch/completion.

No new retail PE was accessible in the working environment. These
are hypotheses, not a basis for live list traversal or restoration.

Added a targeted offline inspector, reusing the existing authenticated
PE parser. With GNU objdump or llvm-objdump installed:

```bash
python3 ChatGPT/tools/inspect_spidey_venom_lifecycle.py /path/to/SpideyPC.exe > venom-native.json
```

It authenticates the exact PE before disassembling a temporary copy,
collects bounded command/constructor/destructor windows and candidate
vtable entries, and does not launch the game, change the executable,
or claim verified opcode/lifetime semantics. A real original-file run
remains pending; CI uses synthetic parser/refusal tests only.
One original PE attachment (or this offline report) can replace
multiple diagnostic game sessions for the next static research step.


## V36: original retail executable re-authenticated — 2026-12-11

Maintainer supplied SpideyPC(4).exe, size 1507328, SHA-256
0a11a49f3f63d4bb15650f322d654553fc47234b01885b852a058ff074689dea.
Inspected offline with GNU objdump; not executed or distributed.
The offline inspector commit 0f153b7 passed both CI runs
(48715324251, 48715324403).

Opcode15: table 0x4EB464, opcode-2 index 13 -> 0x4EA459.
Constructor 0x4E9CCE..0x4E9D4B consumes a signed 16-bit script
argument, allocates 12 bytes, appends [15,3,next=0], disables
script byte +354, compares actor +12A with argument and if
different calls RunAnim with literal 8. Handler tests bit 0
of actor WORD +44, clears that bit, unlinks and frees command
(0x4EA4A2 -> 0x458210), sets +354 to 1, conditionally sets
0x60F768 to 300 when 0x60F77C is nonzero. The latter is a HUD
pulse counter (0x463D40..0x463DD7 reads it for color and subtracts
2). Without event bit, a nonzero +142 restarts current animation
number +12A (0x4EA4EA); animation completion alone never removes
opcode15. Producer and lifetime of the +44 event bit still need
authentication. No assumption that the earlier +218 flag 0x8000
is the completion condition. V36 records and models just one
handler decision, keeps typed queue refusal unchanged.

Graphics: constructor 0x40DA90..0x40DB1E establishes 0x53B39C,
increments global CBit count 0x56EB48, attaches to 0x56EA50
with previous +4 and next +8. Vtable first entry 0x40DB20
calls 0x40DB40; destructor unlinks same list, conditionally
frees +48 if +44 set, decrements global count; wrapper frees
object via 0x458210 when requested. Setter 0x408CF0 confirms
shared animation table at 0x56EA64 (slot4 0x56EA74), initializes
+48/+4C and frame fields. Original assertion at 0x5482A4 names
mDeleteAnimOnDestruction. Original assertion 0x54828C confirms
+3A protection (not visibility).

Strip vtable 0x53B420 first entry 0x412430 -> 0x412450,
frees array +40, unlinks list 0x56E9D8 via 0x408900, invokes
base count decrement 0x4089F0; wrapper releases object through
0x4553D0, not the flat-effect wrapper's release function.
0x4123FC..0x412406 attaches same list via 0x4088E0.
These confirm separate native lists and allocator paths.

Capture both roots, global count and HUD pulse values under the
existing metadata stability check. F4, if either helper preview
succeeds, inventory the two lists from private buffers using
bounded 256-member walks, previous-link validation, then batch
physical allocation validation, duplicate and cross-list checks.
Global count is only an upper bound since it covers other lists.
Compare helper effect and strip allocation identities with the
appropriate list. Unknown allocator/class or oversized lists are
refused; membership does not prove complete resource lifetime.
SAVESTATE-GRAPHICS-LISTS and SAVESTATE-OP15-HANDLER are observations.
No native list changes, constructor calls, resource release,
FPS/settings changes, or live restore. CI/field validation pending.


## V37: signal producer and resource link reconnaissance

V36 both CI runs passed (48715916883, 48715916885).
Re-read maintainer's authenticated 1507328-byte PE (SHA-256 as
above), with GNU objdump. Signal producer 0x4DFFB0 sets bit 0
of actor WORD +44 by comparing node index (WORD +DE) and
walking CBody next +20. 0x4DFFE0 consumes a counted WORD link
list, filters targets to node types 1 and 7, and broadcasts to
roots 0x56E990, 0x56E994, 0x60DAAC. The interpreter also
inlines the same operation at 0x4E1D18/39/5A. Direct calls
include 0x405EC5 (link signal) and 0x405F14/21/2E (direct
node signal); other gameplay callers exist. This authenticates
signal delivery but does not identify which call occurs during
the failing Catch Venom sequence, or establish FPS dependence.

Native link-pointer routine 0x4E3880 and ten DWORD targets at
0x4E3914 confirm count offsets by node type: 1 -> +6;
2/3/6/8/9/10/12/13/1000/1001 -> +2;
5/20/1002 -> +4. Other types remain opaque. V37 examines
the already normalized 344-node TRG copy for inbound structural
links to the actor's +DE node, validating each link list within
its own node extent and every index. Malformed/unknown nodes
are counted separately. Deduplicate multiple links from one
source, report first eight numeric source IDs and total.
No claim that these links execute a signal: the same graph may
carry pulses, activation, suspension or other operations.
Direct scripted signal calls may not have a corresponding
incoming link. Resource remains unmodified; no hook or FPS
change, no opcode15 acceptance, no live restoration.
The actual TRG file was not accessible as a separate attachment;
the next field run can derive candidates directly from the
existing captured resource without another file request.
Tests cover link offsets, duplicate links, truncated counts,
out-of-range indices and malformed normalized node table.


## V38: targeted native Venom interpreter call observer

Authenticated original executable: sole direct CALL 0x4EB5EF
to 0x4E9B00, preceding +34D gate and ECX=this setup; following
pop edi/esi/ebx and plain RET do not consume the return value.
Original interpreter has no stack arguments and plain RET
at 0x4EB325. Validate exact 32-byte caller context and 16-byte
callee entry before replacing only the CALL. Install once on
the game Flip thread, restore instruction bytes on flush
failure. Original called exactly once irrespective of observation.
Opt-in previous Flip context, current level/mode/gate checks,
current baddy head and class checks, bounded copied actor
and first command record. No native list walk or stored actor
address; post-call revalidate head/class/node/resource.
Log changes in cursor, head opcode, event bit, enabled flag,
state/substate, opcode15 animation completion flag, and one
heartbeat per 120 observed calls. Cap 256 reports/30000 calls.
Report previous Flip, native ticks and delta, elapsed, raw
animation/frame/done, before/after. Observes the head command
only (not a complete queue); a failed post-call sample is
marked invalid. Hook overhead and field evidence need testing.
No native field edits, no command injections, no FPS changes.
V37 CI may still be running; next consolidated field session
can cover V30–V38 with existing FPSTimingTrace=1, at 30 FPS.
Unlike earlier diagnostics, this records interpreter transitions
automatically without F3/F4 (which remain available for private
save-state comparison). No live restore or bug fix is claimed.


## V39: first delay gate and player route correlation

V38 both workflows passed (48716738161, 48716738373).
Rechecked the supplied exact retail PE with objdump.
At 0x4E9B23..0x4E9B31 the interpreter adds the actor's
delta +80 to elapsed +350. At 0x4E9BE5..0x4E9BFF it
sign-extends the delay word, accepts -1 unconditionally,
otherwise uses unsigned JA (delay > elapsed -> wait).
0x4E9C02 clears elapsed to zero rather than carrying excess
ticks forward. A delay of 3 with successive deltas 2,2
therefore first dispatches after 4 ticks; with delta 3
it dispatches after 3. This is a plausible cadence-dependent
difference, NOT proof of the specific player route defect.
The dispatcher can consume multiple zero/-1-delay instructions
and mutate queues; the model covers the first gate only.

V39 extends the existing V38 observer, no additional hook.
Read delay only when script enabled, cursor is within the
known bounded TRG, header magic/version/count match and
skip flag is readable. Compare before/after, reject invalid
delta/overflow and skip requests. Accumulate first-gate
readiness, unconditional dispatch, predicted positive excess
ticks on changed cursor, and cursor-change anomalies.
Totals reset on leaving eligible context; no claim to account
for every dispatched instruction. Emit FPS-VENOM-GATE next to
the existing transition/heartbeat line. FPS-VENOM-PLAYER
adds a post-call player position, delta, animation and raw
script manager state, sampled only when a valid report is
emitted. No persistent addresses, game-field edits or changes
to FPS; existing call observer and limits retained.
Portable tests exercise 2+2 vs 3, immediate sentinel, negative
word unsigned comparison, zero delay and overflow rejection.

The actual bug reported in issue #152 concerns Spider-Man's
scripted movement after the skyscraper chase, not proven
to be caused by opcode15. Need correlate both actors and
the user-observed release point (F7/F8) before proposing a
correction. Prior V29 log measured 120 Flips in approximately
4000 ms with 238–241 third-clock ticks; no widespread timer
rate deficit is established. No native restore yet.


## V40: player CutScene interpreter and route observation

V39 both workflows passed (48717295406, 48717295371).
Original uploaded PE rehashed locally: exact known 1507328-byte
SHA-256. GNU objdump confirms CPlayer CutScene initializer
0x4BC1A0 sets +1AC/+1B4, stores script +1B8; native
CutScene update 0x4BC300 called by sole direct CALL 0x4BD572
with ECX=this, no stack args, return unused (jump 0x4BD5F0).
Entry resets second global clock 0x6B4CA4 and increments
player elapsed +1B0 by object delta +80. Thus second-clock
resets during player cinematics are native behavior.
First dispatch gate 0x4BC460..0x4BC487 compares signed
delay word (unsigned comparison, -1 sentinel), clears elapsed
on dispatch, advances cursor, separate from Venom's gate.
Player queue +1BC has independent dispatch table 0x4BD44C.
Verified constructor lengths: 2/3/6/8 five words; 5 seven;
7/9 four; 15 three. Command 2 moves to X/Z target
(+8/+C), planar distance routine at 0x4BCFD7 with threshold
64; 0x4BD0B1/0x4BD0F0 write raw synthesized axes +E2D/E2E.
Command 5 uses XYZ, distance routine 0x4BD126, threshold 64.
No distance metric semantics assumed beyond these instructions.
Command 9 (CutSceneWait, 0x5568C0) constructor adds current
delta to requested wait; handler 0x4BCD68 subtracts delta,
expires only if signed negative, not when zero. Command 15
(CutSceneWaitForSignal, 0x5568EC) at 0x4BCB9A consumes
actor +44 bit0, otherwise may restart animation. Player script
context +1AC cleared at 0x4BD2CD when queue empty and +1B4
disabled (special 7-3 condition not relevant to Catch Venom).

New opt-in player observer validates caller/callee signatures,
preserves original once, only samples exact player root/class,
bounds, resource header and bounded queue-head data. Logs
script/context transitions and route at changed states or
30-call heartbeat, up to 256 reports/30000 calls. Raw queue
scalar args exclude link; no claim complete queue. Separate
from Venom observer; share Flip/tick correlation. First-gate
model reused only with valid enabled cursor/no skip; opcode9
model restricted to nonnegative countdown and <=6 delta.
Both before/after actor and resource are revalidated, not
proof of native allocation lifetime. No native field changes,
no gameplay fix or live restoration. Hook overhead and actual
player target/cursor sequence require one consolidated field
test. Portable tests cover countdown exact-zero, negative
expiration, delta bounds and command sizes. No new INI key.


## V41: authenticated player arrival distance and near-target retreat

V40 both CI runs passed (48717871272, 48717871270).
Original uploaded PE independently rehashed and disassembled.
Opcode2 handler 0x4BCFB8 passes target then player to 0x4E61A0;
opcode5 0x4BD0FD similarly calls 0x4E6150. Both subtract target
minus player, arithmetic-shift signed differences by 12, sum
squares (XZ or XYZ), call 0x46D430. For nonnegative signed sums
this calls sqrt (0x529A44, FSQRT at 0x529A6C) and converts to
integer with truncation (0x529C7C sets x87 rounding toward zero).
Arrival branches compare integer result <64 (0x4BCFDF/0x4BD12E).
Thus squared distance <4096 is equivalent for nonoverflowing
inputs. Private model preserves subtraction direction and negative
fraction rounding; rejects signed subtraction/squared-sum overflow
rather than reproducing the native exceptional handling.

V41 uses existing player samples only: no additional live memory
reads or hooks. Log squared distance and arrival condition at report
points, plus minimum across consecutive samples of the same numeric
route (resource, valid cursor, opcode, args, context, bounded tick
difference). Reset on ineligible context, refused sample or changed
route. Emit an extra report on first inside sample, route ending or
first retreat after approaching within 128 units without entering
the 64-unit radius. This 128-unit observation threshold is diagnostic,
not a native gameplay constant; a retreat is not evidence of collision
or an actual crossing. Equal numeric route does not prove command or
actor lifetime. V40 queue-head-only restriction remains, so movement
behind other commands is not fully observed.

Portable tests exercise 63/64 boundary, negative fractional
asymmetry, XZ/XYZ mapping, overflow refusal, minimum/reset/retreat.
No native data mutation, FPS change, live restoration, or bug fix.
Next: a consolidated 30 FPS run before further hooks or simulations.


## Consolidated V41 field analysis

Added `ChatGPT/tools/analyze_catch_venom_trace.py` (offline,
standard library only) with synthetic parser tests. It reports
eligible measured FPS, milestones, observer install/refusal and
report caps, actor-local transition and event-bit observations,
first-gate excess and numeric distance/retreat candidates.
Matches supplementary lines only by actor-local ID and Flip in a
single-startup log; duplicate, mismatched and refused samples are
excluded from joins. Older traces lack newer evidence by design.
No causal claim or assumption that an unreported event did not occur.

```bash
python3 ChatGPT/tools/analyze_catch_venom_trace.py "SpiderMan2k1Fix(...).log"
```

A single 30 FPS run through the problematic sequence with existing
Log=1, FPSTimingTrace=1 is the next useful experiment. F7/F8
milestones optional (especially if control never returns).
F3/F4 optional for additional save-state evidence, not required
for the automatic player/Venom timing observations. No extra
build or 20 FPS comparison is required until the 30 FPS trace
is reviewed. Stop adding observers until this evidence exists.


## V41 field validation — 2026-12-11 10:35:44 (Linux/Wine)

Maintainer log SpiderMan2k1Fix(20261211-103544).log: trace_version
41, display build f7cb4a9, Wine 11.19, original SHA-256 verified,
limiter 30. Both interpreter observers installed; 89 player and 139
Venom reports, all paired samples after_ok=1, no refusal or report
cap. 32 eligible 120-Flip windows, median measured 30.00 FPS;
31 windows 3900–4100 ms, one 28336 ms window ending flip 3926.
This is not a continuous 30 FPS run: confirmed X11 focus pause
at flip 3871, gamepad wake and 24361 ms inter-Flip gap at 3872;
third native counter advanced 1700 ticks across that 120-Flip
window, compared with about 240 normally. This suggests native
clock progression during the external-focus pause, not proof of
the chase defect. Do not mix this window into steady-rate claims.

Two observed player opcode2 head movements ended inside the
authenticated 64-unit radius: flip 1036 sq=1937 (44 units),
94 samples, and flip 4306 sq=3482 (59 units), 82 samples. Both
head op2->0 and script enabled 0->1; no retreat candidates in
the eight distance reports. Player context 1->0 at flips
1037 and 4485. Six Venom opcode15 head completions with event
1->0 and enabled 0->1 at flips 1348/2181/3020/3299/3449/4163,
node4, cursors 1990/2026/2086/2116/2134/2158. A separate event
1->0 at node191 flip4295 is not an opcode15 completion.
Neither missing arrival nor missing signal demonstrated for
these observed heads. Not a complete command-chain observation.

After second player context exit (4485), player interpreter
resumes at flip4700, cursor12500->12506, Venom node326.
Player later sampled stationary at (1277952,4497408,-7344128)
in raw fixed-point, waiting on delay880. Native Game Over
owner entered at flip4830, following native cleanup request2.
No F7/F8 milestones or F3/F4 samples. Cannot infer the player's
visible route, whether user control was actually regained, the
specific cause of the Game Over, or whether the reported wall
climb reproduced. Large first-gate excess values on zero-delay
dispatches after disabled waits are not lost-tick totals and
must not be treated as evidence for a timing patch.

V41 runtime observers validated for this session; no save-state
or gameplay correction validated. Analyzer commit 7ea3a50 passed
both workflows (48757807570,48757807585). Prioritize one continuous
30 FPS run without external focus pause, same V41 binary and
same configuration, with visible outcome noted. If defect
reproduces, compare same route with a 20 FPS diagnostic baseline;
no new diagnostic build needed now. No native timing change,
no live restore, no merge of draft PR195.


## V41 second field run — 2026-12-11 11:50:35 (Linux/Wine)

Same f7cb4a9 build, trace 41, authenticated original, 30 FPS
cap. 88 player / 125 Venom reports, all paired after_ok=1,
no report cap. 26 consecutive eligible 120-Flip windows
ending 1195..4195: 3980..4006 ms, median 30.00 FPS; third
clock 239 in first window, 240 in all subsequent windows.
There was a confirmed external focus pause during initial
level/movie transition (1030..1033), before sustained eligible
context begins at 1075. No later confirmed focus loss or long
gap during observed chase through native Game Over at 4228.
Therefore this is not a completely uninterrupted level load,
but unlike the first V41 run there is no mid-chase pause.

Both opcode2 target arrivals confirmed: flip 1185 sq1940,
94 samples; flip 3678 sq3601, 82 samples (floored native
distances 44 and 60); no retreat candidates. Six opcode15
completions at node4, same cursors 1990/2026/2086/2116/2134/
2158 as previous run, flips 1589/1866/2437/2696/2823/3540.
Final scripted movement is opcode3, not opcode2:
cursor 4022 delay110 -> 4030; delay123 -> 4038 with excess1;
delay20 -> 4046; delay40 -> 4058 with excess1.
At exit flip3857 context1->0, op3->0, animation52 frame7,
raw XYZ (75162497,3565056,18439639), versus previous run
flip4485 animation52 frame7, XYZ (75161101,3739444,18075716).
Player interpreter resumes 241 Flips later at4098, cursor
12500->12506, Venom node326. Previous run resumed after215
Flips. In both runs the subsequent player snapshot is at
identical XYZ (1277952,4497408,-7344128), script delay880,
then native mode request2 and Game Over exactly 130 Flips
after reentry (4228 and4830 respectively). Strong repeatable
terminal sequence; no proof of which gameplay condition
triggers it, no direct observation of wall/roof collision.
User did not provide visual outcome in either log.

Next discriminating experiment: same V41 and diagnostics,
manual [Display] FPSLimit=20 for one comparison run; avoid
focus loss where possible, note visible success/failure, use
30 again afterward. Compare matching script cursors, opcode3
commands, raw positions, animations, and context exit.
This is a diagnostic control only, not a proposed lower
presentation cap. No additional build or observer required
until the comparison. No gameplay fix or live restoration
enabled; keep draft PR195 unmerged.


## V41 comparison at 20 FPS — 2026-12-11 12:04:48 (Linux/Wine)

Same binary f7cb4a9/trace41, authenticated original, limiter20.
21 eligible 120-Flip windows, 5967..6005 ms, median 6001 ms
(19.997 FPS). Third clock 358 in first, 360 in remaining
windows. No logged focus pause during sustained chase.
74 player and 136 Venom paired reports; observer installs
succeeded. Both opcode2 arrivals passed: sq3970 (native
integer distance63), 61 samples, flip782; sq1297 (36),
58 samples, flip2692. No retreat candidates. Six main node4
opcode15 completions, same cursors as both 30 FPS runs, plus
node191 opcode15 at flip2729. No evidence of missed main signal.

Align player by actual cursor rather than absolute Flip:
* 4022->4030: identical raw position (74469376,4411392,14344192)
  at 20 (flip2730) and second 30 run (3734), same synthesized
  axes (0,127). Accumulated delay112 versus110; excess2 versus0.
* 4030->4038: 125 versus124 native ticks after previous
  dispatch. Raw XYZ 20=(74588032,4399104,19194000);
  30=(75256338,4403200,18654316). Both opcode3 action9 with
  remaining28 before dispatch. Animation21 in both.
* 4038->4046: 20=(74611042,3002304,20529726), anim224 frame9;
  30=(75166623,3565056,18439564), anim227 frame1.
* 4046->4058: 20=(74712642,3467137,27456221), anim275 frame31;
  30=(75166623,3565056,18439564), anim19 frame6. Same action7
  remaining21 before dispatch; axes after (129,0) in both.
* Final context1->0, cursor4058: 20 flip2814, raw XYZ
  (74537899,2420487,28594064), animation52 frame4;
  30 flip3857, (75162497,3565056,18439639), animation52 frame7.
  Z displacement between releases approximately 2479 units
  (fixed-point scale4096). Clear trajectory difference before
  manual control resumes; no direct roof/wall collision proof.

20 FPS also reaches terminal cursor12500->12506 at flip3190
(376 Flips after release) then native Game Over at3278,
88 Flips (~4.4 s) later. Identical stationary failure-sequence
position and delay880 as 30 FPS. Cannot label this a successful
20 FPS level completion or infer cause of later failure. Visual
outcome after release not supplied. The third-clock rate remains
near60 Hz at either cap, and first-gate overshoot was actually
larger at several 20 FPS dispatches. Do not patch delay carry
on this evidence alone.

Re-authenticated original PE and inspected opcode3 dispatch
0x4BCC2D..0x4BCD63. Record +8 is action index, +C remaining
signed countdown, +10 next link; subtract object delta,
expire on negative result, otherwise assert action bit and
dispatch via byte table 0x4BD49C and DWORD table 0x4BD484.
Actions 8..11 map to distinct synthesized directional axes
(8 Y=0x81,9 Y=0x7F,10 X=0x81,11 X=0x7F).
Action7 uses native action byte record, not a coordinate target.
0x4BD215..0x4BD274 reconciles held/edge flags and copies them
to the native input structure. Thus final sequence uses timed
input commands, not distance-based arrivals. Both runs show
same scripted action IDs and durations at matching cursors.
Next investigate native player movement/collision/animation
integration during action9 and subsequent action7, starting
at matching initial position at cursor4030. No automatic cap,
no gameplay patch or save-state restoration enabled.


## V42: localize the final timed-input movement divergence

Authenticated original PE rehashed locally (same SHA-256). Re-read
the two actual V41 logs (30 FPS 11:50:35 and 20 FPS 12:04:48).
Matching action9 countdown 28 and animation21 at cursor4030->4038,
but at cursor4038->4046 animation224 (20) versus227 (30). Neither
actor's delay gate alone accounts for this difference. The 20 FPS
run also ends in Game Over, so it remains a comparison, not a proven
successful level completion.

Native player update calls input synthesis 0x4BD510 at 0x4B1CF9;
the script hook observes BEFORE the subsequent movement-state
dispatch at 0x4B215D, via +E1C and tables 0x4B86EC/0x4B86CC.
The native input action is not the final physical movement.
0x4BD5F1..0x4BD636 can also scale the axes after script execution.
Two native branches can produce animation227 (0x4BFE5F and
0x4C0069), set movement mode +E1C=1 and zero movement +60/+64/+68.
The first starts at 0x4BFCE0, requires +64 <=0, +E1 bit0,
+C18 nonzero, native input byte +100 nonzero, signed contact
normal +C2A >3400, and a material flag test. The second at
0x4BFEC0 requires mode bit4, +E0 bit0, +B74 nonzero, signed
+B86 in [-2600,3400], a material flag test and a geometry query
returning -1. Both can place the player at a contact-dependent
position. Animation224 can be selected at 0x4B26FB after anim223
finishes, setting +E1C=2 and three motion parameters +E80/E84/E88.
Animation275 can be selected at 0x4B3CF4 after failed 0x4BFCE0 and
nonnegative +64, setting +E1C=0x400. Do not equate any single
animation number to a verified wall/roof collision. Other callers
may select the same animation, and the actual branch taken remains
unknown. Do not disable collision or force one animation.

V42 extends the already installed player observer only, with no
new hooks, game-field writes, input injection, FPS change, or live
restore. During the exact known script cursor interval 4022..4058,
log each successful pre-input sample (maximum 256 per process)
with raw mode, flags, contact candidate presence, signed-normal
raw words, orientation, movement/parameters, position, animation,
action/countdown and post-interpreter axes. Never dereference
contact or material pointers, never run geometry queries.
A failed optional read does not invalidate the original samples.
The two samples bracket the interpreter, not the outer AI;
motion between consecutive calls includes subsequent physics
and animation updates. The narrow interval and independent cap
avoid increasing the general observer report count. Tests check
scope and source invariants. Compare earliest divergent native
state using this trace before choosing a correction.


## V42 validation and offline motion comparison

Both V42 workflows passed (48780658778, 48780658709).
Rechecked native movement dispatch table 0x4B86EC/0x4B86CC
in the authenticated PE. Mode 2 enters 0x4B274D, calls
contact C routine 0x4BFCE0 at 0x4B2758; mode 4 enters
0x4B28D9 and, conditional on preceding checks, calls contact
B at 0x4B2918 and C at 0x4B2927. The C routine is also
called at 0x4B3CD8. A successful call can exit the current
state branch. The pre-input observed mode may be changed
before this dispatch; no proof of actual selected routine.

Previous 30 and 20 FPS traces at cursor4030->4038 show
animation21 frame14 vs13, countdown28 in both; next
4038->4046 sampled after 20 vs21 native ticks, animation
227 vs224. This narrows the observed divergence to roughly
one third of a second after the action transition, not a
claim that the underlying causes began there.

Added standalone standard-library motion comparator:
```bash
python3 ChatGPT/tools/compare_catch_venom_motion.py log30.log log20.log
```
Requires one V42 startup, one anchor 4022->4030, consecutive
samples and observed final context release; refuses missing
or ambiguous data. Lists state changes, partial B/C contact
prerequisites and exact matching relative ticks/cursors;
no interpolation, no assumed equivalence of physics steps.
Does not read material/input pointers or establish geometry
query results. The 20 FPS comparison is not proven successful.
Synthetic tests added; actual V42 motion logs not yet supplied.
No runtime change from V42. Start with ONE 30 FPS run on the
existing successful V42 artifact; no need to rebuild for
the offline tool. Do not prescribe 20 FPS as a fix.


## V42 field run at 30 FPS — 2026-12-11 12:38:28 (Linux/Wine)

Maintainer visually confirms during scripted room/window chase
Venom is visible but Spider-Man is missing from the expected
following shot. Venom exits through the window; Spider-Man
remains inside attached to the wall at script release. This
is a confirmed visual defect before return of manual control,
not merely a later Game Over.

Build ef1c065 trace42, exact original SHA verified, limiter30.
27 eligible 120-Flip windows, 3983..4080 ms, median4000 ms.
178 motion samples seq1..178, calls965..1142, all after_ok=1,
no motion cap; anchor seq55 flip4343 tick12852 (4022->4030)
and release seq178 flip4466 tick13099. No confirmed focus
pause. V42 records the following pre-input states:
- seq112 flip4400 tick12966 mode0x10 anim21 flags0003,
  B present normal Y=0, C absent; Z=18402464.
- seq117 flip4405 mode0x40 anim223 finished.
- seq118 flip4406 tick12979 mode2 anim224 frame1,
  XYZ=(75264234,4211200,18378034).
- seq121..125 flips4409..4413 mode2 anim224, flags0101,
  B and C both present normal Y=4095; movement Y=0;
  position fixed at (75336834,3827200,18331414) for five
  consecutive observations. Partial C prerequisites present,
  but native input/material checks and actual branch not known.
- seq126 flip4414 tick12994 mode4 flags0001 B present
  normal Y=0, C absent, movement=(-270,38400,-26310),
  orientation=(0,61440,0), XYZ=(75336564,3865600,18305104).
  All observed B prerequisites match the previously authenticated
  0x4BFEC0 routine; C prerequisites do not match at this sample.
- seq127 flip4415 tick12997 mode1 flags0002 both absent,
  anim227 frame1, movement=(0,0,0), orientation=(61440,0,45),
  XYZ=(75162130,3565056,18125630). This is consistent with
  B contact transition in the outer AI between samples,
  not proof of exact callsite, material or query result.
  The script dispatches 4038->4046 only after this observed
  change. Input action9 still asserted Y=127.
- seq127..148 flips4415..4436 same position and zero movement,
  animation227 then19; final action7 continues and action10
  changes axes to X=129. At release seq178, animation52 frame8,
  XYZ=(75158005,3565056,18125704). Script has completed but
  player has not left the room as visually confirmed.

Thus the wall attachment is associated with a physical
state transition during the scripted sequence, not a missing
script instruction or missing Venom signal. Candidate B is
particularly relevant at seq126, but other unobserved physics
branches remain possible. No blind contact suppression or
forced animation. Need same V42 motion trace at 20 FPS with
visual outcome (whether the window chase and release are
correct), matching by anchor and native relative tick. V41
20 FPS log showed continued Z displacement but lacks these
contact details and also ended Game Over. Same artifact;
no additional build required. Restore 30 FPS after diagnostic
comparison. No live restore or gameplay fix yet.


## V42 comparison and V43 opt-in heading experiment

V42 20 FPS log 20261211-124454: same build ef1c065, 31
eligible timing windows, median6000ms/120 Flips (20 FPS).
Two native Game Over owner entries (Flips1402 and4340);
the 120 consecutive valid motion samples belong to the
second attempt, no motion cap, anchor seq37 tick19615,
release seq120 tick19865. The visual outcome at 20 FPS
has not been supplied; do not claim successful level.
Both 30/20 motion samples share exact start XYZ
(74469376,4411392,14344192), identical input (0,127).
The important divergence precedes the wall attachment:
at relative tick88 in the 30 FPS log, mode0x10/anim21
movement=(2080,0,81856), at tick90 it changes to
(8352,0,81472), at tick108=(79072,0,21344), and by
tick114 the first observed B contact appears with
movement=(13,0,220). Input axes and sampled orientation
unchanged. At 20 FPS movement=(2080,0,81856) from the
stable run through tick123, no contact. At 20 tick144
mode4/contact0,0/anim224, next modes0x200/0x400
animations282/275; at 30 tick142 mode4/B present normalY0,
then tick145 mode1/anim227 zero movement. Thus the wall
attachment is a downstream symptom of an earlier turn
rather than the first measured divergence.

Original PE rehashed and inspected. At 0x4B7154..0x4B7168
in mode0x10 and nonzero input, +8E8==0 path, native combines
input angle +E32 with camera WORD +23A (root 0x56F3B8)
and passes this sum and script context byte to 0x4C6970.
Native callee masks heading to 12 bits, computes gradual
turn +DF0/+DF4/+DF8, and returns with RET8; no return value
used at this callsite. The corresponding downstream movement
calculation uses effective heading at 0x4B74D6 and the
native trig table 0x610C48/4A at 0x4B75DE..0x4B761E.
Camera-relative heading is a plausible cause of lateral
deviation, not yet proven: V42 does not sample the camera
heading or actual native argument.

V43 observes the exact caller with verified byte signatures
and preserved x86 ABI. Only while V42 observer has just
validated script cursor4030, context1, action9 and mode0x10
with axes0,127, confirm live player root, mode, axes,
resource, no skip, and bounded camera root/class.
Take a two-consecutive-sample anchor only when animation21
and movement exactly match the stable V42 reference
(2080,0,81856), local angle and camera angle unchanged.
Continuity requires consecutive player calls, same resource,
same camera root, tick gap<=6. Reset on mismatch or input
angle change. The default observer passes the original
heading unchanged. Optional manual [Debug]
CatchVenomHeadingTrial=1 with existing Log=1,
FPSTimingTrace=1 and configured [Display] FPSLimit=30
keeps the initial heading only when a camera-angle change
explains a changed native argument. No force if the
hypothesis is wrong; no game-field writes, camera edits,
collision bypass, teleport, timer or FPS change. Native
callee executes once. Report requested/local/camera/anchor/
applied, cap128. The optional key is accepted by INI
validation, not generated by default. This is a deliberately
narrow diagnostic trial, not a validated general correction.
If it does not activate or the route still diverges, retain
original behavior and review evidence rather than widening
the patch. No new save-state restoration; PR195 remains draft.


## V43 field trial and V44 activation correction

Maintainer log SpiderMan2k1Fix(20261211-131730).log, build
b799c1a, trace43, limiter30, CatchVenomHeadingTrial enabled.
Authenticated heading CALL installed; 61 heading reports,
all reference=0, locked=0, changed=0. Thus the intervention
never executed; unchanged visual outcome is not evidence
against a constant-heading intervention.

V43 stable running movement (0,0,81856), animation21, differs
from the V42 observed (2080,0,81856). The exact X=2080
requirement rejected all V43 samples. At flip4258 tick14271,
local=1024, camera=1029, requested=2053. At flip4259
tick14272 camera=1295 requested=2319, then at flip4276
tick14307 camera=2424 requested=3448; local remains1024.
Requested turn totals1395/4096 of a revolution (~122.6 deg).
The actual native argument confirms camera-relative steering
during the deviation. It does not yet prove the trial fixes
the entire chase. V43 again reaches anim227 frame1 and
zero movement, at seq128 tick14331, followed by context release seq178 tick14431.
The 178 motion samples include the same scripted interval.

V44 accepts either observed stable X component, 0 or2080,
with exact Y=0, Z=81856, anim21; two consecutive identical
heading observations still required. All scene/ABI/continuity
guards unchanged, trial remains default OFF, no additional
INI setting. Logs reference velocity alongside actual
heading. Synthetic regression replays the V43 anchor values,
camera change, disabled mode and reset; also refuses
acceleration, lateral or vertical movement. This corrects
activation, not a proven gameplay fix. No other change to
physics, timing, camera, collisions or live restore.
V43 CI passed 48786203499 and48786203504. V44 requires
CI and one field test using the same existing option.


## V44 field validation and V45 airborne continuation

Maintainer log SpiderMan2k1Fix(20261211-133248).log,
build f589eb1, trace44, limiter30, heading trial enabled.
Maintainer reports Spider-Man still not visible running
after Venom behind the windows. 61 ground heading reports,
51 locked, 20 changed, applied heading2053 throughout
camera rotation. Thus unlike V43 the experiment did run.
Ground run remained at (2080,0,81856), including seq116
tick9178 requested3523/applied2053. Seq117 tick9180
cursor4030->4038 XYZ=(74594160,4399104,19316736)
is close to V42 20 FPS corresponding dispatch
(74592736,4399104,19106976). V44 seq118 mode0x40
anim223, then seq119 tick9183 mode2 anim231, movement
(14976,-192000,80512), followed by lateral drift;
seq124 movement=(153480,-192000,-5040). Seq126 mode4
B contact normalY0; seq127 tick9200 mode1 anim227,
movement zero, XYZ=(75478207,2506205,20084971).
179 motion samples, context release seq179 tick9303.
No proof of restored visual sequence; do not merge.

Re-authenticated original PE SHA-256. Two separate native
angle consumers exist during the subsequent motion:
0x4B71DF..0x4B71ED passes local+camera to 0x4C6970
for modes matching 0x4E; argument context=0 at this site.
0x4B7596..0x4B75C5 (non-mode17-camera path, mode bits6,
+E8C=0) replaces the effective facing with local+camera
before trig-based XZ movement. It performs ADD EDI,EDX
and AND EDI,0xFFF at 0x4B75BD. Therefore locking only
the earlier ground facing call cannot protect this
independent airborne steering calculation. Animation231
vs224 is chosen by native RNG at 0x4B26E4 (0x4E5DA0
with bound2), not in itself proof of a timing defect.

V45 extends the existing opt-in heading experiment only:
both newly authenticated sites installed as a pair,
same held action9, context1, cursor4038/4046, live modes2/4,
same resource/camera and existing locked ground anchor,
same input angle and verified native sum. Bridge requires
1..3 consecutive-call difference and <=8 native ticks
from last ground hook, then <=1 call and <=6 ticks between
air observations (both sites may share a call). No new
anchor midair. Refusal preserves native heading and blocks
further air intervention until ground reset; failed paired
installation disables the experiment. No collision change,
camera memory writes, position writes, FPS or clock changes.
Vector stub executes displaced native arithmetic, preserves
all GPRs/flags except returned EDI; native following TEST
sets flags before branch. Facing uses original RET8 callee
once with original context. Portable tests cover anchor and
continuity; actual game test required after CI. Same INI
option, default OFF, PR195 draft. No assertion that this
addresses the earlier camera shot timing or whole chase.


## V45 field result: scripted exit playable at 30 FPS

Log SpiderMan2k1Fix(20261211-134914).log, build 0cb1051,
trace45, limiter30, opt-in trial enabled. Both CI runs
48793851822 and48793851781 passed. Maintainer reports possible
brief sight of Spider-Man running behind Venom (too far
behind to confirm), and definitively reports that Spider-Man
flies out following Venom and manual play can continue.
The movement does not look identical to 20 FPS. This is
a partial functional success, not full level validation.

178 consecutive motion samples; anchor seq55 tick9193,
release seq178 tick9439. Ground heading 61 reports, 19
changed; air paired sites installed, nine reports (all
facing, all changed), no vector-site execution observed in
this run. Do not attribute success specifically to the
vector intervention. Mode4/anim224 at seq127 then mode0x200
anim282 and mode0x400 anim275; no animation227 in the
sampled interval. Final mode0x10 anim52 frame5.

Matched script milestones (raw coordinates):
- 4030->4038 V45 (74597360,4399104,19332096), relative124.
- 4038->4046 V45 (74671458,2848704,20756736), relative144.
- 4046->4058 V45 (74776273,3354893,27336901), relative185.
- release V45 (74609963,2272486,28557550), relative246,
  orientation=(63457,65499,62007).
- release V42 20FPS (74520963,3415945,28591407), relative250,
  same orientation, animation52 frame3. Difference V45 minus
  V42 20FPS in world units: X +21.73, Y -279.16, Z -8.27.
  Not equivalent trajectories despite closely matching Z.
- release V41 20FPS (74537899,2420487,28594064);
  closer in Y, illustrating variance between 20 FPS runs.
  Do not prescribe matching a single reference's Y exactly.

Native Game Over owner reached at flip4268, 844 flips after
release3424 (~28.1 seconds at nominal30 FPS). Later scripted
cursor10136 observed rather than the earlier failing route
12500->12506. No claim of level completion or reason for
later death. Main blocking wall attachment appears resolved
in this run. Preserve V45 as known playable experimental
baseline; do not merge or broaden the hook yet. Next priority:
investigate relative player/Venom timing during earlier
window shot and variation between jump/landing states,
without requesting another identical run. Ground/air
heading counters and release milestone comparisons added
to offline comparator (V42-V45), no runtime changes.


## V45 follow-up: reproducible relative timing mismatch before final run

All eight existing V41-V45 motion/script logs with an unambiguous
4022->4030 player dispatch were compared offline. No new runtime
changes and no new field test requested. Native ticks nominally
60 Hz; align to the player's 4022->4030 dispatch rather than
absolute flip or clock. Signal observation is consumption of
node4 opcode15 (cursor2158, op15->0, event1->0, enabled0->1).
It is not the time or identity of the signal producer.

| log time | FPS | signal rel | player 4004->4016 rel | signal minus player wait end | node191 7626->7632 rel | node191 7632->7638 rel |
|---|---:|---:|---:|---:|---:|---:|
| 103544 | 30 | -398 | -276 | -122 | -134 | -34 |
| 115035 | 30 | -388 | -276 | -112 | -127 | -26 |
| 120448 | 20 | -280 | -288 | +8 | -7 | +93 |
| 123828 | 30 | -394 | -276 | -118 | -132 | -32 |
| 124454 | 20 | -285 | -288 | +3 | -12 | +90 |
| 131730 | 30 | -393 | -276 | -117 | -132 | -31 |
| 133248 | 30 | -397 | -277 | -120 | -135 | -35 |
| 134914 | 30 | -395 | -278 | -117 | -134 | -33 |

V42 20FPS: player delay400 dispatch begins at tick18925
(3996->4004) and ends19327, observed duration402; node4
consumes signal19330, just three ticks later. V45 30FPS:
same player gate starts8514 ends8915, duration401; node4
consumes signal8798, 117 ticks before end. The player's
400-tick gate is consistent, not ~120 ticks too slow.
At node191 dispatch7626->7632, both 20FPS logs observe
event0->0, opcode0->15 and enabled1->0; then one observed
interpreter call later opcode15 completes on event1->0.
All six 30FPS logs instead observe event1->0, opcode0->0,
enabled1->1: the signal is already present and the wait
is consumed during dispatch. The subsequent delay100
still behaves normally. The difference is already present
at node4 and propagates through node191; it is not explained
by the two-tick/three-tick quantization of the final run.
The V45 heading intervention compensates a consequence,
without removing this earlier relative phase offset.
Do not globally change clocks, insert a guessed delay,
or change opcode15 completion semantics.

Rechecked native signal broadcast routine 0x4DFFE0:
target node index +DE, event bit0 +44 on the baddy list
and two other lists; individual sender provenance still
unknown, including inlined broadcast paths. Next useful
evidence is the actual TRG node/command point that sends
the final signal to node4, with source timing/condition;
a later targeted observation may be needed. Existing
logs do not contain the producer identity, camera script
cursor, or enough data to establish why the signal is early.
No claim of a universal 2s error, only this reproduction.

Added standalone compare_catch_venom_sync.py with exact
milestone matching, original log line numbers, signed
modular relative ticks and duplicate/missing/invalid
sample refusal. Synthetic regression cases cover both
observed timing classes and counter wrap. V45 runtime
preserved as playable experimental baseline. CI for the
previous offline comparison commit passed (48796604632,
48796604549). New tool CI still to verify.


## V46: bounded incoming-link reconnaissance, V45 runtime trial preserved

Previous synchronization tool CI passed (48797412705 and
48797413194). Rehashed supplied PE (SHA256
0a11a49f3f63d4bb15650f322d654553fc47234b01885b852a058ff074689dea).
Native inlined linked signal path 0x4E1C11..0x4E1D71
uses the source node index at EBP+0xC to resolve the
link list, then ORs bit0 at the matching target body +44
at 0x4E1D18, 0x4E1D39, 0x4E1D5A. This is a separate
path from the previously described 0x4DFFE0 helper.
A link may be used for other trigger operations. Do not
infer which sender executed from the link table.

V46 uses the existing CVenom interpreter observer, no
additional native hook, to collect a bounded structural
incoming-link inventory for target nodes4 and191 at the
first valid observation. It validates heap-range and
resource globals, copies exactly 13434 bytes twice,
compares copies and resource globals, validates magic,
version, node count, all 344 monotonically increasing
relocated offsets and end marker, then reuses V37's
bounded link decoder. Logs counts and up to eight
candidate source indices/types/offsets per target;
maximum four copy attempts per process, no live
actor-field or TRG writes, no exported game resource.
A copy is not allocator ownership authentication or a
complete native sender trace. Unknown/malformed types
reported; direct signal opcodes need not use links.
The source file itself was not available in this session;
therefore actual source indices remain unknown until
field observation or access to the TRG. Existing V45
heading, physics and frame limiter unchanged. Tests
exercise a synthetic relocated table, valid incoming
link, malformed length, overflow, unaligned base,
duplicate offset and unchanged output on refusal.
New version46 only changes diagnostics; no new test
requested before CI. PR195 remains draft.


## V46 follow-up: offline original TRG reader

Both V46 workflows passed (48798567565, 48798567336).
Original PE rehashed locally and native loader
0x4DECBE..0x4DECD6 rechecked: it adds the resource base
to each original DWORD node offset. Direct CALL references
to the two signal helpers include 403249,405EC5,447024,
46B3DA,46B744 (linked), and 405F14,405F21,405F2E,
41C460,41C544,41D755 (direct node). This is a static
callsite inventory, not evidence of execution or an
exhaustive list of inlined writers. No new native hooks.

Added ChatGPT/tools/inspect_catch_venom_links.py:
accepts only the previously recorded original file size
and SHA256 (148728a450eda9b95212c8842a13f3ad156eeadab5e0bd0b73e0d3c40f2445f5),
validates the raw offset table and all node extents,
lists all decoded incoming links to nodes4/191,
reports malformed and unknown layouts separately.
No file writes, game execution, guessed instruction
decoding, or claim to identify the actual emitter.
Synthetic fixtures exercise malformed counts, invalid
targets, duplicate incoming links and table failures.
The original TRG itself was not found in conversation or
Library search; no actual incoming indices claimed.
Both motion/sync comparators now accept V46 trace schema.
V46 runtime preserved; new changes offline only.
Preferred next evidence: maintainer supplies original
L5A1_T.trg (13,434 bytes), instead of another full chase.
Alternative: V46 runtime link report during a normal
playthrough. Either provides candidates, not definitive
dynamic provenance.


## V47: original TRG verified; distinguish signals from kills

Maintainer supplied L5A1_T(1).trg extracted from data.pkr.
Actual bytes 13434, SHA256
148728a450eda9b95212c8842a13f3ad156eeadab5e0bd0b73e0d3c40f2445f5,
match recorded original. Rehashed SpideyPC(4).exe too
(0a11a49f3f63d4bb15650f322d654553fc47234b01885b852a058ff074689dea).
Decoded 342 of 344 structural node link layouts; types4
and255 not link-bearing in this decoder, no malformed.
Target4 incoming2,21,331; target191 incoming187,193,221,
237,242,331. Incoming links alone do not prove signals.
Native 0x4E029D..0x4E02BE dispatch via tables0x4E2D6C
and0x4E2BB0: opcode10 ->0x4E1C07 (SendSignal, string
0x558F84), opcode11 ->0x4E1ED8 (SendKill, 0x558EE4),
opcode3 ->0x4E1747 (SendPulse, 0x55904C), opcode134
->0x4E170C (SetInitialPulses,0x55908C).
Native type6 command allocation 0x4E3650..0x4E36B8
aligns end of links to DWORD, reads hash, and stores
pointer to following command words. Original simple lists:

| node | resource command offset | hash | operations | links |
|---|---:|---|---|---|
|21|2456|00000000|SendSignal|4|
|34|2676|6C28CB52|SetInitialPulses(1);SendPulse|21,46,52|
|39|2764|1B2FFBC4|SetInitialPulses(1);SendPulse|21,47,52|
|44|2888|854B6E67|SetInitialPulses(1);SendPulse|21,48,53,196,292,300,338,305|
|193|7848|00000000|SendSignal|191|
|237|9712|00000000|SendSignal|191|
|242|9792|00000000|SendSignal|191|
|290|11448|72E137EF|SetInitialPulses(1);SendPulse|21|
|291|11468|E25E2A7E|SetInitialPulses(1);SendPulse|21|
|331|13076|00000000|SendKill|191,4|

Node94 (type1, actor203) also links to21; its exact runtime
activation is not established. Node331 must NOT be treated
as a signal producer. Node2,187,221 are type1 structural
candidates, not decoded as SendSignal command lists.
Player final sequence resides entirely in node71
(offset3876..4060), 400-tick delay at4004, 110 at4022,
123 at4030. Venom node4 wait command15 at2154, delay120
at2158, and node191 initial delay10 at7626, command15
at7628. Hash identity and earlier sender provenance
still unproven; do not assume voice/audio completion.

Offline reader now classifies only exact complete simple
type6 sequences using aligned header, and comparators
accept V47. Previous offline reader CI passed
48799147669/48799147673. V47 additionally wraps the exact
pending queue CALL 0x4DE806 ->0x4E0210, caller pushes
(command pointer,node,kind=0), cleans 12 bytes, no return
value consumed. Byte signatures checked from original PE.
Opt-in existing FPS trace, same game thread, eligible
Catch Venom context, cap96, exact node/table pointer,
hash, type, link count, command offset and command words
checked before observing. Original dispatch once. Reports
pre/post Venom event and cursor (only if actor and
resource identity retained), player cursor/elapsed,
native tick and source node. No game data writes or
timing/heading changes, no new INI key. This observes
dispatch not the enqueue producer and may miss direct
or inlined signal paths. Do not equate missing logs to
nonexecution. V45 playable behavior retained. New build
and tests pending CI; one field log can now distinguish
the candidate dispatches without changing the chase.


## V47 field result and V48 wait-chain investigation

Log SpiderMan2k1Fix(20261211-145652).log, build17aa325,
trace47, configured30 FPS. Prior CI passed both runs
48806633329/48806633456. Authenticated pending CALL and
structural links observed (342 decoded, zero malformed).
14 source dispatch reports, no cap. Node21 actually
raises node4 event0->1 six times, at cursors1990,2026,
2086,2116,2134,2158. First five preceded in same tick
by source290,291,34,39,44 respectively. Sixth source21
at tick9904 has no same-tick observed predecessor from
those five; player cursor4004 elapsed281. Next native
Venom update consumes at9905. Player gate400 ends10024
(elapsed399+delta2), run begins10302; source193 raises
node191 event at10164, consumed at10166 before its
initial opcode15 can block. Native game-over later.
Final player release seq178 tick10548, XYZ
(74602791,2268303,28560738), no observed animation227
in the motion interval. Ground20 changed, air9 changed.
No new visual confirmation supplied. This establishes
dispatch/consumption, not the enqueue producer.

Rehashed supplied original TRG and PE (recorded hashes).
Unique structural backward path from type1 actor94 to
type6 node70 (links include player node71 and actor76):
70 -> 76 -> 87 -> 78 -> 95 -> 98 -> 106 -> 102 -> 107
-> 108 -> 115 -> 118 -> 120 -> 123 -> 137 -> 140 -> 138
-> 136 -> 139 -> 141 -> 143 -> 150 -> 160 -> 152 -> 155
-> 157 -> 161 -> 166 -> 175 -> 168 -> 171 -> 173 -> 81
-> 89 -> 94 -> 21. All 34 intermediate nodes type1,
actor class203, end with words 4280, duration,4100.
Durations: 32,128,256,128, then 27 times4, then
128,32,128. Sum940 ticks. Other branch after94:
84 -> 339 -> 187 -> 192 -> 193 -> node191.
Actor203 constructor 0x407624 stores type203, class
vtable53B2E8; slot+8 = 0x407840. Native word4280
dispatch: 0x405866..0x40587E, byte table406BB8,
DWORD table406B50 index2 ->405F75, stores duration
at actor+230 (405FC3). Native update4078AB..4078D2
subtracts delta+80 or clears when remaining<delta,
then exits that processing path even when remaining
became0. A later update handles end marker4100 and
native completion/pulse path. Separate +238 frame
countdown decremented by one at4078D7..4078E8; do not
assume used in these waits. Quantization is cumulative.
Illustrative constant delta model with zero additional
updates per node: 940 vs1002 ticks (30 vs20); one:
1008 vs1104; two:1076 vs1206, difference130 ticks.
Measured first node71 3890->3894 to final Venom signal
consumption: clean 30 FPS logs 1076..1084 ticks
(V47 1081), 20 FPS 1209..1211. First30 log103544
excluded because confirmed focus interruption.
The two-update model is close; exact overhead and
source chain execution remain unproven. Do not insert
an arbitrary delay or alter all actor203 waits.

V48 adds source70 pending dispatch and reuses the
existing CBody_EveryFrame observer (site461111, class
53B2E8 previously observed in V47). After native
timing update, before class update, reads 38 exact
actor203 candidate nodes with guarded heap extent,
resource/table/terminal opcode checks and numeric
cursor, +230/+238 counters, active/event/latched/pulses
and +2B0/+2B4. No new native hooks, game data writes,
clock/physics changes or INI keys. Bounded512 reports,
first/zero-crossing/state/cursor/gap or 32-tick sample,
reset continuity at context transition or discarded
window; no cached actor pointers. Sampling cannot
prove every native branch; should distinguish per-node
waiting from inter-node dispatch overhead. Offline TRG
tool now reconstructs candidate chain and reports three
constant-delta models; comparators accept schema48.
Field validation and CI pending, preserve V45 baseline.


## V48 field validation: first completed Catch Venom at 30 FPS

Maintainer explicitly reports completing the level and progressing
to the next. Log SpiderMan2k1Fix(20261211-153210).log,
build616709b, trace48, configured30 FPS, Wine11.19.
V48 CI passed both runs48809598820/48809599092.
37 eligible 120-flip timing windows 3980..4008 ms,
median4000 ms. 178 consecutive motion reports,
release seq178 tick10870 flip3675, context1->0,
XYZ(74628969,2482235,28539577), anim52 frame3.
18 changed ground and 10 changed air heading reports.
Subsequent native signals237 and242 at12409/13367,
player final route arrives (sq2768) at13823,
terminal opcode255 and context1->0 at13825.
Native 3D cleanup request3, movie context0x16 at
flip5154, gameplay context0x12 resource present at
flip5330. Level name reported unknown by strict
name recognizer; do not infer exact next level from log.
No GameOver native entry observed. Preserve this
experimental V48 artifact16537020161 as the first
maintainer-confirmed full-level-success baseline.

138 FPS-TRIGGER-WAIT reports, all 38 expected nodes,
no cap. All 34 main-chain nodes observed in exact
structural order, each starts initialized with full
duration, ends active0 wait0. Source70 dispatch tick9149,
first actor76 at9151 (same tick as player3890->3894).
Actor94 first tick10098, last tick10227, same tick
as source21 dispatch event0->1 to Venom node4 cursor2158.
Consumed at10229. Player400-tick gate begins9947,
signal dispatch at elapsed280, ends10347.
Run begins10623. Relative consumption=-394 ticks.
The phase discrepancy remains despite successful play.

Observed main-chain duration from first actor76
sample to last actor94 sample: 1076 ticks, exactly
the illustrative 30FPS two-extra-update model.
Nominal wait sum940; observed per-node spans sum1009
(+69), 33 between-node gaps sum67. Per-node excess:
29 nodes +2, 3 nodes +3, 2 nodes +1 tick.
Between-node gaps: 14 of2, 10 of3, 9 of1 tick.
Example node98: tick9714 wait4 active1; tick9718
wait0 active1; tick9720 wait0 active0; next actor106
starts9721. Thus the counter reaches zero before
native completion, and the next node begins on a later
update. This confirms accumulated per-node overhead
at 30FPS; 20FPS comparison is still aggregate evidence,
not a measured per-node trace at20. Native countdown
and activation cadence, not a single bad 400-tick wait,
are the relevant mechanism. Do not equate exact model
match to proof of a universal scheduling correction.

Secondary branch84/339/187/192 observed in order:
10229..10327,10329..10347,10349..10480,10482..10488.
Source193 dispatched at10488 (player4016 elapsed141).
16 source dispatches overall, no cap. No runtime
changes in this documentation commit. Keep successful
heading trial intact while designing any separate
timing experiment. No repeat gameplay requested now.


## Root timing work: decouple logical cadence from render cadence

Maintainer explicitly rejects extending the scene-local heading
workaround to other levels. V48 is only the first playable baseline,
not a definitive repair. No runtime edits in this commit.

Reverified original PE SHA256 and original TRG hash. Native update
loop 0x4559D0 calls 0x455400 at 0x455A8B, then
0x459650 and 0x4555A0 (the latter includes camera update).
0x45545D..0x455471 increments frame counters once per
iteration. 0x4554A8..0x455501 updates eight object lists,
then 0x45551D drains the shared pending trigger queue at
0x4DE7F0. Thus timer deltas and dispatch cadence are
different concepts. Skipping entire gameplay updates or
draining the queue multiple times without auditing ownership
would affect unrelated actor and input/physics behavior.

Native 0x460ED0 initializes a new body's +80 delta to2,
even when later frame deltas are3. For the observed
terminal wait actor203, 0x4078AB..0x4078D2 decrements
remaining+230 and returns through 0x4079B6, including on
zero crossing. The next update sees zero, +238 zero,
and terminal marker4100 at +24C, clears active+20C at
0x4079A6. The FOLLOWING inactive update calls 0x404320
with arg0 from 0x4079B1; that function checks the
completion flag and latch+211, resolves links and calls
0x4DFD30 at 0x404379, then marks the actor for retirement.
This separates the zero-active and inactive observations;
pulse emission may occur in the latter update, and the
next actor is observed on a subsequent update. V48 data
supports these stages for the simple chain, not every
possible actor203 script. Class update also performs
event processing, particle/audio/other side effects.
Do NOT call it at an independent rate wholesale.

The earlier approximate 1076/1206-tick formula included
a final successor interval and assumed uniform initial
delta. Refined native model explicitly uses init delta2,
positive wait updates, zero-active, inactive/pulse and
successor scheduling; for these waits ideal first-to-last
pulse is1074 at constant2 and1203 at constant3.
Observed1076 in V48, including real clock jitter.
The 20FPS reference remains empirical: we have not
established the original design cadence or that every
level expects it. Do not hardcode a global +2s delay,
rewrite TRG nodes, or change all waits by a guessed factor.

Added offline analyze_trigger_cadence.py: audits actual
per-node observations against the native stages, rejects
discontinuous/reinitialized/unsupported traces, reports
counter/terminal/activation time separately. Generic
logical schedule has no level IDs or per-scene constants.
It models a chosen fixed cadence and maps logical
deadlines to render observations without cumulative
rounding. This is a hypothesis test, not a native
scheduler: it deliberately makes no calls into the game.
Tests cover initialization, wrap, malformed samples,
fixed cadence across render patterns and nonaccumulating
delivery delay. Native integration will require identifying
a safe shared scheduling boundary with event ordering,
clock pause/reset, input and physics preserved. The
reference cadence must be justified by measurements
before adopting it; a general runtime fix is not yet
implemented. V48 runtime remains untouched.


## Detached cadence core and native loop boundary audit

CI for a2bde24 passed both runs48816387705/48816387722.
Reopened V48 log and verified all138 wait reports, first
34 nodes in order. Independently checked every adjacent
reported pair against dt+old_delta-new_delta; no
countdown mismatches. Observed sum from init to
zero-active940, zero-active to inactive69, inactive to
next init67. Full duration1076. Rehashed original PE
and TRG; no new gameplay run needed.

Native main loop review: 455A8B calls455400 (input/
object updates, trigger queue drained once at45551D),
455A9C calls459650 (native clock-gated subsystem),
455AA1 calls4555A0. The latter is not pure rendering:
camera-list update460FC0 at4555FC and later actor
virtual methods including4557E0,4557EF,455893 and
4558A6. 455AE2 computes debug rate as60/player delta.
455B4E..455B61 only waits one first-clock tick if that
clock has not advanced; 4E5D60 is a native spin wait,
not a demonstrated 20Hz fixed game loop. Original
initial body delta2 is not evidence that all native
scripts assume 30Hz, either. Do not treat 20Hz
observed working reference as established design intent.
Simply skipping 455400 or repeating it independently
while preserving 4555A0 would change event/input/
camera ordering; do not install such a patch.

Queue at6B4688..6B4708 comprises sixteen 8-byte
records (not 32 records); dispatcher4DE7F0 advances
until first null command or end, then clears all slots.
Do not move or repeat that routine without establishing
native ownership and order. The proposed correction
must preserve causal event order, not add scene IDs.

Added pure C script_cadence_model.h: explicit caller
epoch, configurable quantum1..6 (not a selected runtime
policy), modular native counter, retained fractional
step, pause/resume rebase, discontinuity refusal (no
unbounded catchup), detached terminal-wait logical
deadlines. Test schedules the same 34 durations across
five render patterns and counter wrap; all give the same
reference logical completion1203 for quantum3, actual
delivery may lag by a frame. Also tests pause, stale
epoch, overflow and refusal. No hooks or native state
changes. This validates portable clock/deadline math
for future integration, not the actual native event
scheduler. Caller must provide lifecycle, once-only
delivery and audited integration. Need a measured or
documented reference for intended logical cadence, and
validate the safe shared scheduling boundary; no
scene-specific workaround added. V48 remains first
playable baseline, existing heading trial unchanged.


## V49: common native loop census, not a level workaround

Both CI workflows for fe38def passed (48817849926 and
48817849933). Original executable rehashed to recorded
SHA256; authenticated all three CALL contexts and target
entries directly from PE section mapping. Original TRG
contains 91 type1/class203 nodes, 77 ending in 4280,
positive duration,4100; a suffix is not proof of pure
timer semantics. The other 14 have different endings.
Even class203 native update has non-timer behavior
after 4079B6, including proximity and frame-modulo
effects at4079C1..407A32, so do not throttle the whole
class or run it repeatedly as a timer-only handler.
The original main loop waits at most one first-clock
tick if no advancement, not a proven fixed 20Hz policy.

V49 observes common native update455A8B->455400,
pending queue45551D->4DE7F0, and camera/render
455AA1->4555A0. All three are no-argument CALL sites;
original call runs once on every path, return value
not consumed. Preflight all original 32-byte contexts
and 16-byte entries before patching; same code page,
all rollback on failed cache flush. Coexists with
V47 internal queue command observer at4DE806.
Global FPSTimingTrace diagnostic, same game thread,
world/foreground/no gate; no level name or actor IDs.
Read native mode/resource/frame/tick; first update
establishes baseline, contiguous windows count 120
intervals. Discard on resource change, nonconsecutive
native frame, tick gap>6, gate or eligibility failure.
128 full reports max, no busy-wait or clock writes.
Counts common update calls, queue drain calls and
camera/render calls, frame-counter discrepancies,
pre/post occupied queue slots and holes, native
tick delta histogram; hypothetical 2/3-tick cadence
counts and remainders per window (not scheduler steps
executed). Queue contents not exported and pointers
not followed; count before/after cannot prove exact
number of executed commands or enqueue producers.
Observe only these three call sites, not every possible
route into native functions. No correction applied.

Purpose: verify shared loop timing on ordinary levels
and not only Catch Venom; compare native update/queue
cadence to render and independent reference time.
Existing scene-specific heading trial unchanged, keep
V48 playable baseline. V49 schema supported by
existing motion/sync comparators. New CI pending.
No selected 20Hz policy and no per-level delay patch.


## V49 field census and V50 common terminal-wait trial

V49 both CI workflows passed (48824084937,48824084979).
Log SpiderMan2k1Fix(20261211-163140).log build63f8b4e:
authenticated common observers at line1178. One complete
window line1776: 120 updates,242 ticks,120 queue drains,
120 camera/render calls, no missing/multiple calls or
frame errors, 13 occupied slots before drain,0 after.
Delta histogram 0,1,117,1,1,0,0. This supports one
logic/queue/render opportunity per native iteration
at 30FPS on the observed ordinary level, not proof of
intended original cadence. Rare menu navigation issue
#198 predates V49 and is separate; no SDL3 changes.

Reverified original PE SHA256 and original TRG. Class203
allocation size0x330 at4DF014 and constructor4DF038.
Native type1 node position layout: header links count
at+6, link words+8, scan after links until FF,
aligned position at (FF address+4)&~3 (4DEFC2..4DEFD4),
three DWORD positions then three WORD angles
(460330,4603A0); constructor stores command pointer
at407638. All77 observed terminal-wait suffix nodes
also match the exact single-command layout. The
original wait setter405FC3 is shared by other
opcodes/classes and has movement precomputation
on certain levels; do NOT patch it indiscriminately.
Native class203 terminal path4078AB..4079B6 verified.
Use existing site461111 observer before CBody time
update while native initialization bit4 is set.

V50 implements first **opt-in experimental** common
wait normalization, Debug ScriptWaitCadenceTrial=1,
only with Log=1, FPSTimingTrace=1, configured30FPS.
This flag takes precedence over CatchVenomHeadingTrial
to separate the experiment from the heading workaround.
No level IDs/names in the trial, only exact class,
first-update lifecycle, authentic native signatures,
world/mode/skip/gate checks, bounded relocated node
table and exact single literal 4280 wait +4100 end.
Reject movement, auxiliary timers, frame waits, pending
events, effect cadence, retirement and other commands.
Revalidate resource and initial wait then write only
actor+230 DWORD in verified writable region. Existing
native timing/class/queue calls retained; no new native
hook sites, no TRG or global clock/physics/input changes.
Install existing object observers in ordinary gameplay
when trial is enabled, diagnostics remain Catch Venom
scoped. Reporting capped independently of edits; whole
trial gated by existing timing diagnostic lifetime.
First actors initialized before eligibility are not
covered. No claim of all native wait variants supported.

Model: native positive updates N=1+ceil(max(D-2,0)/q).
Reference successor span=(N+2)*3 at empirical20Hz;
target wait at30 = reference span -4 ticks. Native
delta2 rounds to next even tick, so individual ideal
successor span is reference or reference+1. For the
34-node chain predicted reference total1206, trial1212
including final successor interval (pulse endpoints
1203 and1210). This is derived from the native common
primitive, not an arbitrary scene offset. It is not a
true independent scheduler: rounding and clock jitter
can still accumulate, only simple class203 waits are
eligible, original design cadence remains unknown.
Tests cover exact node parse, alignment, refusal, all
16-bit durations and observed chain model. V50 must be
field-validated; if the experiment fails, disable it
and keep V48 playable. Do not extend per-level
workarounds or merge this trial as a proven global fix.


## V50 configuration activation failure and correction

Both initial V50 CI runs passed (48829937536,48829937534).
Field log SpiderMan2k1Fix(20261211-165913).log,
build177d6b2, trace50. Lines7–13 show ScriptWaitCadenceTrial
was unknown to the INI validator and removed during repair;
33 known settings recovered. Lines55–56 show both heading
and cadence trials disabled. This session cannot evaluate
the V50 experiment. Maintainer did not report a visual result.
The defect is our missing validator registration, not a bad
user configuration or a failed timing hypothesis.
Register the option in hidden Debug Boolean keys (0/1).
Add compiled validation and repair regression tests,
including the exact combination of test settings; keep
factory configuration unchanged and default off.
No timing/SDL3/native hook changes in this follow-up.
A corrected build must be used and the removed option
re-added before the next field test.


## V50 corrected configuration: first native-heading successful scene

CI for 89adfc3 passed both runs48831382624 and48831382577.
Field log SpiderMan2k1Fix(20261211-174119).log build a628f2c,
trace50, Wine11.19, configured30FPS. Maintainer explicitly
reports losing the subsequent gameplay but that the scripted
sequence played as intended. This is the first reported
successful scene at30FPS without the scene-local heading
workaround, not a successful full level or global validation.

INI valid line7; native heading unchanged line46;
opt-in common cadence line47; authenticated signatures
line712. 63 adjustment records,63 distinct node IDs,
all34 main-chain nodes and all4 secondary-chain nodes
adjusted. No heading modifications logged. Common loop
observer preflight refused at line718; separate V49 census
not available in this run. Existing FPS timing windows
show stable ~30FPS (120 flips ~4s). Do not attribute
a successful V49 census to this session.

Main chain: nominal940, adjusted initial waits sum1070,
first observation node76 tick11519; final node94 inactive
tick12731, actual1212 ticks (per-node spans1154,
between-node gaps58). V48 measured1076; empirical
20Hz theoretical first-to-last pulse1203; residual+9
versus prior-127. The previous trial prediction1212
included final successor interval, so do not equate
it exactly to the observed first-to-last inactive span.
Native player route3890->3894 at11519 line1671;
player400 wait expires12720 line2055; source21 signals
node4 cursor2158 at12731 line2059, consumed12734
line2060 (14 ticks AFTER player wait end; V48 -118).
Player run begins12998 line2195. Secondary chain:
84 adjusted101,12734..12838;339 adjusted20,
12840..12862;187 adjusted131,12864..12998;
192 adjusted8,13000..13010. Venom node191 enters
opcode15 waiting at13008 line2212, then source193
raises event at13010 line2219 and native interpreter
consumes it at13011 line2222. This restores causal
ordering (event not already pending before wait), like
20FPS references. Relative to player run start: +13 ticks
versus earlier 30FPS negative offset; empirical20FPS
reference was slightly negative (-7/-12), so not an
exact phase match and not proof of all timing fixed.

178 consecutive motion reports. Native release at
seq178 tick13244 line2436, context1->0, position
(74545087,2377671,28590150), anim52 frame3,
orientation63457,65499,62007, mode10. Much closer to
V41 20FPS reference (74537899,2420487,28594064)
than scene-local V48 corrected release (74628969,
2482235,28539577). Native GameOver entered at line2658
after release. No proof of completed level or cause of
loss; maintainer only reports correct scripted sequence.
No additional gameplay test required solely to confirm
this milestone.

Preserve runtime 89adfc3 as promising timing-only baseline,
do not merge as production/default yet. Next: audit native
wait semantics across other resource nodes and levels,
quantify jitter/rounding and distinguish intentional
short waits from compensable dispatch overhead. Need
address independent common census refusal separately;
no per-level script or heading patches, no SDL3 change.
The current normalization is generic but limited to
authenticated single terminal waits, not a complete
render-independent scheduler.


## Post-V50 precision refinement (detached, no runtime changes)

Reopened field log turn614file0: 63 actual adjustment
records and 145 trigger observations. All 34 main-chain
nodes adjusted. Six odd reference spans in that chain
(32 twice,128 four times); all are rounded upward by
the current V50 plan. Even spans are exact. At constant
delta2 the modeled full successor span is1212 instead
of reference1206; pulse endpoint1210 instead of1203.
The measured first-to-last inactive span1212 includes
actual clock jitter and is not equivalent to the ideal
successor span. Field residual+9 versus ideal1203,
not entirely attributable to rounding.

Add detached spider_wait_trial_balanced() to existing
pure model: alternate up/down on odd reference spans
within a caller-authenticated linear causal chain. Carry
0/1 represents accumulated modeled rounding only, not
wall-clock drift. Each prefix stays within one tick of
reference; full successor span1206 for this sequence,
predicted final inactive1204 (reference1203). Never
shorten adjusted literal below original duration; retain
existing plan restrictions, refuse invalid carry and
preserve outputs on failure. C tests exercise all 16-bit
durations with both carry phases, independent interleaved
chains, exact prefix invariant and real chain durations.
No game state writes added; V50 runtime still uses
upward-rounded plan. A global carry, or one keyed only
by node ID, would contaminate unrelated scripts and
branch/reentry lifecycles. Native handoff provenance
must be established before enabling this refinement.
Do not change reference policy or broaden scope merely
to eliminate a small residual. Need confirm V50 behavior
on other levels and assess effects of short waits.
The V49 common-loop observer refusal at field line718
remains independent. No extra field test requested
for this detached experiment.


## Causal wait-chain audit after V50

CI for balanced model 59a7d15 passed both workflows
48840289721 and 48840289841. Rehashed original supplied
PE and L5A1_T.trg, matching recorded SHA256 values.
Native disassembly establishes a narrower synchronous
handoff candidate: inactive class203 update4079B1 calls
404320 with argument0; at404359..404379 the function
reads source node+DE, sets latch+211, resolves its
link list using4E3880, calls4DFD30. For type1 destination
4DFDA9 calls4DEE70 synchronously with destination node
ID. At4DF038 this function invokes class203 constructor
4075B0 and sets returned object's node+DE at4DF130.
For type6 destination the same pulse dispatcher instead
increments the command object pulse counter and enqueues
a command at4DFE26/31. Thus synchronous creation and
queued execution are distinct. A future observer could
associate the actual constructor result with a bounded
parent completion scope; node IDs and timestamps alone
are not sufficient. Other callers and direct signals
remain possible; no hook or carry transport implemented.

Rechecked complete original TRG: 77 exact single
literal terminal waits, 342 decoded link layouts,
two unknown (node0 type4 and final sentinel343).
Only eight static one-out/one-in candidate edges,
in seven maximal paths:
211->317->208;246->248;279->281;297->340;
319->320;334->335;339->187.
The 34-node main sequence does NOT qualify as a strict
one-successor chain. Many source nodes also target
other objects. A shared rounding carry could alter the
relative phase of their other branches. Static graph
uniqueness is insufficient even for the eight edges
because unknown layouts and direct native activation
are not accounted for. V50 remains unchanged; do not
enable balanced rounding from the static graph alone.

Added general offline audit_script_wait_graph.py:
bounded resource/table validation, exact literal
wait parser, duration histogram, structural candidate
paths and cycle exclusion, unknown/malformed disclosure.
Works without hardcoded level name or original resource
hash; reports hash for reproducibility. Tests cover
literal layouts, branching, joins, duplicates, cycles,
malformed links and invalid offsets. Results can guide
other-level coverage but do not authorize runtime edits.
No new gameplay test requested. Prioritize robust V50
behavior across levels over marginal precision gains.


## Full-graph cycle safety and short-duration audit

CI c381350: unified run48843759570 succeeded;
Windows run48843759498 failed in regression test,
job150190433532: 1209 passed,1 failed. The original
linear_candidates filtered edges before looking for
cycles; a cycle4->5->4 could survive as apparent
linear4->5 because incoming3->4 caused exclusion
of return edge. This is a real offline audit defect,
not a reason to weaken the assertion. Detect all
strongly connected components of the decoded graph
first, including self-loops and non-wait classes,
exclude cyclic nodes from candidate edges. Iterative
algorithm covers up to8192 nodes without recursion.
Test actual cycle expectation [4,5,6], mixed-class
cycles, long chain/ring, and seeded reachability oracle.
Unknown/malformed layouts remain disclosed, so absence
of a decoded cycle is not proof of actual native
causal independence.

Independent local audit of mounted original
L5A1_T(1).trg (SHA256 reverified against recorded
148728a450eda9b95212c8842a13f3ad156eeadab5e0bd0b73e0d3c40f2445f5)
found no cycles in decoded links, same77 literal waits,
same seven candidate paths. Duration inventory:
1:5,4:32,16:4,32:5,48:5,64:6,96:2,105:1,
115:2,128:7,256:6,356:1,656:1.
37/77 have duration<=4 ticks; native handoff dominates
their total span. V50 field log174119 contains63
adjustments including3 original1 (nodes182,183,315)
and31 original4. Original1 becomes5, theoretical
native successor span6->10 versus reference9.
Original4 becomes8, successor span8->12 matching
reference12. Do not equate changed literal with
fivefold slowdown of actual command. Do not exempt
short waits merely due to relative literal growth;
27 of them are on the formerly failing main chain.

Add per-duration model profile and very-short count
to generic audit, report adjusted literal, native,
reference and trial successor span and absolute
added ticks, rounding. Out-of-range adjusted
durations refused. Tests cover1,4,32,65535.
No native modifications, V50 preserved. For other
levels, audit the original TRG and compare runtime
eligibility/scene behavior; currently only one
original level resource available. Next useful
evidence is independent level coverage, not enabling
the detached balanced model prematurely.


## V51 multi-level coverage, V50 correction retained

Both CI runs for 6fb611a passed (48847565514 and
48847565522). New coverage counters per contiguous
eligible gameplay segment, counted after the class
vtable/init check; first refusal stage or actual edit,
short waits and detail omitted after the existing
256-record cap. Cumulative FPS-SCRIPT-COVERAGE
reports every120 flips or eligibility/resource/name
change, max128 summaries. Existing strict level
request label may be unknown; epochs are not unique
levels or objects, pause/focus can split a level.
Close coverage on global timing report cap; abrupt
exit/read failure may leave partial final segment.
Counters are calls, refusals do not mean failures.
Same eligibility and single native wait write as V50,
no balanced rounding activated, no new native hook
or game state modification. Comparator schema51
supported. Next useful field evidence: ordinary
gameplay in another level with same opt-in INI.
V51 CI pending; no claim of general validation.


## V52 passive terminal-wait control observations

V51 CI passed runs48851778136 and48851778118.
Field comparisons recorded in #152: Mysterio and Scale
the Girders had no reproducible visual defect with the
correction OFF at 30 FPS in the maintainer's tests.
These are limited non-regression observations, not proof
of correction of the two historical defects. Catch Venom
remains the demonstrated timing-sensitive case.

V51's OFF condition did not log per-node candidate
activations, preventing a direct comparison of repeat
intervals and causal sequence with ON. V52 arms the
existing common site2 observer in FPSTimingTrace control
runs, even if ScriptWaitCadenceTrial=0, except when the
legacy heading experiment is enabled. Same signature,
state, layout, model and final live recheck as V51; in
observe mode return before the sole native wait store.
No new hook sites, no new settings, no change to default
non-diagnostic gameplay, 30 FPS adjustment formula or
ON eligibility. Native waits remain unchanged in OFF;
this is not an uninstrumented performance baseline.

FPS-SCRIPT-OBSERVE logs the candidate node, original
literal, flip and epoch; a repeat interval is evidence
of activation cadence, not proof of actual laser or
completion timing or causal ownership. The model remains
a hypothetical 30Hz correction even when observing a
20 FPS reference. Same 256 detail/128 summary limits;
summary mode=observe or adjust, observed/short_observed
and adjusted/short_adjusted are mutually exclusive.
Initial = sum of first refusal counts + observed + adjusted.
No carry transport or rounding refinement enabled until
native causal ownership is established. V52 comparator
schema recognized; no new gameplay test requested now.
