# Native text-entry research (#193)

## Retail PC binary evidence (2026-12-12)

Maintainer supplied SpideyPC.exe, 1,507,328 bytes, SHA-256 0a11a49f3f63d4bb15650f322d654553fc47234b01885b852a058ff074689dea. Static GNU objdump disassembly of the supplied file; no game execution or modifications.

- Shell_InputName at 0x48DC10 ends before the next function at 0x48E4B0. The terminal success path through 0x48E47C..0x48E4A4 was outside the initial report window; extend it accordingly.
- Full .text linear disassembly yields four direct CALL instructions targeting 0x48DC10: 0x49E5B3 and 0x49E609 in Shell_Cheats (native validation via 0x47C440), and 0x4A02B5 and 0x4A04E0 in save-related paths. Both save calls use buffer 0x682897 and are followed by SSaveGame checks and native save-record handling. No evidence yet about indirect calls.
- Shared editor copies the original nine-byte buffer, pads to eight positions with dots, and sets byte eight to NUL. The keyboard loop scans 256 indices via 0x50A650, then 0x501550 at the authenticated call 0x48E048. A single-character label A-Z or 0-9 is appended only below length eight (0x48E05E..0x48E094). Multi-character labels BACK and SPACE (strings verified at 0x554CF8 and 0x554CF0) have separate deletion/append paths, with bounds checks. Native sounds remain part of the edit path.
- Confirm candidate mask 0x10010 at 0x48E111 reaches native validation, including an empty-name guard and existing rude-word handling. Accepted text is terminated at the first padding dot or the existing eighth-character terminator, returning 1. Cancel candidate mask 0x20220 at 0x48E301 restores the original nine bytes and returns 0. An early-abort branch returns -1. Do not equate masks with specific controller buttons without further verification.
- No caret navigation identified in this editor. No dormant console character selector has been established. The Dreamcast interaction is still unverified.

## Implementation direction

One shared controller text-entry integration for the existing native editor. Authenticate exact entry ownership and edit/update boundaries before consuming controller edges. Retain native validation, length checks, sounds, cancellation and save/cheat handling. Never infer ownership from the shared background texture or globally inject character keys. No runtime hook or gameplay change in this PR. Tests of the offline inspector do not constitute gameplay validation.


## Second static pass: scoped input integration (2026-12-12)

Rechecked the supplied retail executable SHA-256 and disassembled the complete editor and its reader functions with GNU objdump. The editor loop has no directional-selection branch or character-grid draw identified. This does not establish that no unused console-related resources survive elsewhere in the PC game.

| Exact call in editor | Original target | Semantics |
| --- | --- | --- |
| 0x48E032 | 0x50A650 | Fresh keyboard query (scan, 1); iterates 0..255 once per editor loop. |
| 0x48E048 | 0x501550 | Resolves scan to current native key label. |
| 0x48E111 | 0x50C180 | Confirm mask 0x10010: Enter (0x1C) or mapped native joystick action 0x10. |
| 0x48E301 | 0x50C180 | Cancel mask 0x20220: Escape (0x01), native joystick button-1 query and mapped native joystick action 0x20. |

0x50A650 with fresh=1 returns true iff the native keyboard latch equals FF. 0x505720 is called immediately before editor input processing. The original 256-entry pointer table at 0x562FF4 has exactly one entry for each A-Z, 0-9, BACK (0x0E) and SPACE (0x39). Existing AZERTY remapping changes the live letter positions, so a future controller integration must resolve against the effective mapping rather than assume original QWERTY.

Candidate design (not implemented): scope controller actions to the authenticated editor call sites, preserving original calls and native insertion/deletion/validation. Select a character through one editor-local fresh-key result, not a global SendInput event or native latch write; resolve effective label, require a fresh neutral-armed controller edge, consume at most once per complete editor scan, give physical keyboard precedence and clear pending actions on exit, focus loss or ownership change. Confirm/cancel must remain separate from inserting a character. Verify caller lifetime, render order and control-flow/error exits before any runtime integration. The existing generic SDL3 menu route must not dispatch its Enter/Escape in parallel while the editor owns input.

No runtime changes or Dreamcast UI fidelity claim. Original table report is offline evidence only.


## Isolated controller selector policy

`text_selector.h` provides a provisional 6x6 A-Z/0-9 grid and three double-width bottom-row commands (SPACE, BACK, OK). It returns one semantic command per neutral-armed press, never stores or edits the text itself, and rejects conflicting inputs. Physical keyboard activity, lost eligibility and changes in the verified nonzero session token disarm input. No autorepeat or persistent pending command. Cross/A selects a cell, Circle/B cancels and Square/X deletes in the proposed adapter. The caller still needs to authenticate editor ownership, supply the session token, render the grid and arbitrate keyboard/controller inputs before delivering a single native editor command. The selector has no runtime call site yet. This provisional layout is not claimed to match Dreamcast. Host C regression tests cover all glyphs, directional bounds, editing commands and neutral/focus/owner guards.


## First runtime ownership diagnostic

With `[Debug] Log=1`, five source-verified CALL wrappers observe the four known editor callers and the original editor input update at 0x48DFE5. All original arguments, return values and native calls are preserved; no text buffer contents or characters are logged. The diagnostic reports entry type, first native update and exit result/update count for at most 32 outer sessions. It does not activate the selector, modify controller routing or change game timing. All five signatures must match before code changes; the original calls are restored if post-write verification fails. Log=0 does not install these wrappers.

Field test: enter SPECIAL > CHEATS, type a short string, cancel; enter again, submit a known code. At a normal save opportunity, open INPUT NAME, type a test name and cancel (or confirm a disposable new slot). Return to normal menus. Collect the game log and check TEXT-OWNER entry/update/exit pairs. No controller-only typing yet; this tests the lifetime evidence needed before wiring the selector. Native Windows and Wine field validation pending.


## First functional CHEATS-only trial

The four complete CHEATS sessions from maintainer log 20261212-083847 (Wine 11.19) verified the owner/update/exit trace (140 + 35 + 87 + 118 updates). Both CHEATS call sites ran. Save-name runtime coverage and controller input are still unverified.

The new experimental build extends the previous five wrappers to eight exact original CALLs (all signatures checked against the supplied SHA-pinned executable). With Log=1 only, the two verified CHEATS callers may receive controller commands. The SAVE callers still only trace ownership. The native keyboard reader and native mask helper are called first and their nonzero result is preserved. After each native input update a read-only 256-byte latch snapshot detects fresh physical keyboard edges; the effective 38-label map is derived from the live key-name pointers after keyboard-layout remapping. The selector and adapter deliver one command per neutral-armed press, never edit the game's buffer, never synthesize an OS key for text, and never write native latch bytes. The existing SDL3 generic menu route releases its own synthetic keys and defers to the editor only while that verified CHEATS call is on the game thread. Native joystick isolation, selected-device ownership and focus guards remain shared with the existing SDL3 adapter.

The provisional 6x6 A-Z/0-9 grid and SPACE/BACK/OK row are drawn via DirectDraw backbuffer GDI inside the existing 4:3 canvas, before F9 capture. This is a functional prototype, not a reconstruction of the Dreamcast art or native font. Commands require a successful grid draw on the corresponding Flip, a valid selected pad and foreground. A failed draw/map or missing pad leaves keyboard input available. Escape remains native. Directional navigation uses D-pad/left stick; South/Cross/A selects; East/Circle/B cancels; West/Square/X deletes. No auto-repeat. No new INI key.

Field test with Log=1: enter SPECIAL > CHEATS using the pad (or keyboard and then activate the pad); release all buttons; inspect grid position relative to native input and result text; enter a known code including a space (e.g. MME WEB), select OK, then cancel out of the follow-up editor. Test Back/Square and physical keyboard, including AZERTY M; hold a button and verify no duplicate character; check that a normal menu responds again after cancellation. Capture F9 PNG and game log. No claim of working rendering, gamepad delivery, native Windows, or save-name integration until tested. The diagnostic wrappers change the immediate caller seen by the lower-level Escape-reader trace; the native key reader still executes normally.


## Dreamcast-style native text rendering and directional repeat

Maintainer field test (20261212-094225, runtime e2b0390, Wine 11.19): seven character/edit deliveries and one accept, followed by the native return 1. The supplied screenshots show the PC prototype panel and the Dreamcast reference: A–M and N–Z on two rows, SPACE/BACKSPACE/FINISH in the middle, result above the letters, typed text below. The opaque GDI panel obscured original game content. The new trial replaces it entirely with the native font at the verified original FINISH draw CALL 0x48DE90 -> 0x458700. The native result-message draw (y=55) and entry draw (y=196) are unchanged; the native localized FINISH is drawn once at its original position. Native RGB is saved and restored through the original setter. No GDI panel, new font, texture asset, external window or text-buffer write. The added guide uses native text labels from the selected SDL3 pad, not yet the Dreamcast-style circular button icons. Positions and colors are estimated from the supplied screenshots and need visual comparison in game. The controller alphabet has 26 letters as on the Dreamcast reference; physical keyboard digits remain supported by the PC editor.

The selector repeats only directional movement: immediate first step, 350 ms initial delay, then 85 ms between steps (quantized by editor sampling). No catch-up bursts after a slow frame, no auto-repeat for character insertion/deletion/accept/cancel. Horizontal rows wrap, vertical motion keeps the previous letter column when returning from the central actions. Clock wrap and neutral rearm are covered by isolated tests. A verified rendered native frame and selected SDL3 pad are required for delivery. Scope remains CHEATS only, Log=1. The save-name editor still only traces ownership. Field test: check visible message, native font, letter alignment, guide, repeated directions, release stops, and holding Cross/A inserts once; then submit MME WEB. F9 capture and log requested. No runtime validation of new layout yet.


## Navigation audio (2026-12-12)

Maintainer log 20261212-101250 (runtime 1be295b) reports all nine calls verified, seven character/edit deliveries, accept with native result 1, and subsequent cancel with native result 0. Maintainer reports the missing cursor sound and supplies Dreamcast video reference. Rechecked SHA-matched retail PC executable: the original main-menu selection change path at 0x494039 compares previous/current indices and invokes 0x471C50(0x29, 0x3FFF, 0) at 0x494046. Native editor insertion/edit at 0x48E0EF uses the same arguments. Reuse the existing PC sound, with original menu volume handling, once per actual directional selection change (including timed repeat); no sound on unchanged selection, reset, invalid input or text insertion. Exact native caller sequence and sound entry signatures are independently checked; mismatch disables only added audio. No audio assets imported from Dreamcast video. Per-session move-sound-calls counter counts requests, not proof of audible playback. In-game comparison with reference remains necessary. The visual layout and repeat timing are unchanged.


## Shared SAVE NAME trial (2026-12-12)

Maintainer confirmed that the navigation sound from build 8c46b1c is audible and matches the Dreamcast reference. Extend the existing controller editor to the two already signature-verified save callers (0x4A02B5 and 0x4A04E0), alongside the two CHEATS callers. No new hook or native save format/record changes. Retain the same native drawing call, letter selector, effective key mapping, audio feedback, neutral/repeat/focus guards and one-shot native input delivery. Digits remain available on the physical keyboard. With Log=1, test the actual SAVE/INPUT NAME screen, create a disposable new slot with a short name (avoid overwriting an existing save), verify that the saved name is displayed in the native load menu, and test cancellation without creating or replacing a save. Capture F9 and log. Both save callers still require runtime coverage; CHEATS regression and Windows testing remain pending. The feature remains experimental and requires Log=1.


## Successful cheat confirmation level (2026-12-12)

Maintainer requests stronger successful-cheat audio to match the supplied 38-second Dreamcast video (MME WEB; LEVEL SELECT visible around 33 s). Inspected video frames and decoded audio; the success effect starts near 32.9 s and decays for approximately 1.4 s. The video establishes the reference but is not a calibrated PC/DC gain comparison: no matching PC audio recording is supplied. SHA-verified retail PC disassembly shows the accepted-code branch at 0x49E5DD requests effect 0x1D, gain 0x2000, pan 0; rejected codes use 0x1B at 0x49E5F0 with the shared original gain. The native sound routine multiplies gain by global SFX level then shifts right by 14; 0x3FFF is the existing maximum request used for menu movement. Guarded trial changes only the successful-code call's gain to 0x3FFF (approximately 2x input gain, not a measured acoustic loudness ratio), retains one original playback and global SFX settings. Invalid codes, navigation, text insertion, save audio and music are unchanged. Applies with Log=1 in the current experimental build, for keyboard and controller. Requires comparative listening; no exact Dreamcast level claimed.


## Invalid cheat confirmation level

After comparative listening, the maintainer requested the same maximum native gain for rejection. Reverified original retail SHA-256 and disassembly: the rejection call at 0x49E5F0 has bytes E8 5B 36 FD FF and uses effect 0x1B. Both result calls now use a shared guarded wrapper, with effect-specific diagnostic messages. Gain 0x2000 becomes 0x3FFF for effects 0x1D and 0x1B at those two callers only; original shared gain instruction and all other callers are unchanged. Global SFX volume remains respected. New build requires Log=1 and field validation.

## Integration on current main (2026-12-17)

Rebased the shared text editor onto the validated audio integration #207. The two cheat result CALL wrappers are removed; the permanent audio patch owns both 75% gains via the original shared operand. Nine guarded editor CALLs remain. Controller text entry no longer depends on Log=1; log_line still respects the ordinary logging preference. Existing text-entry layout, repeat, navigation sound and controller routing are unchanged. Test CHEATS and SAVE NAME with both Log=0 and Log=1, including a disposable save and cancel, and check menu return and keyboard fallback. This development branch is not yet a release or a merge of #193.


## Windows end-of-level save route (2026-12-19)

Build 477, maintainer log 20261219-065036 (native Windows 11): both CHEATS callers delivered native actions; two SAVE NAME sessions at 0x4A02B5 entered and updated for 880 and 1211 iterations respectively, but neither resolved the character map nor delivered an action. The second session reported renderer2d=0, task=20, pause_ctx=0. The SDL3 text-owner route incorrectly required menu==1 even for an authenticated native editor in the 3D shell. Remove only this redundant 2D renderer condition; retain selected mapped controller, foreground/DI isolation, movie/pause guards, native editor ownership, map, visible grid and neutral checks. No new native hooks or save data modifications. Field test the same end-of-stage save with the controller and verify a disposable slot in LOAD GAME; regression-test CHEATS and physical keyboard. No field validation yet.

The same log shows resource=1 FPS sample median 5.08 (min 3.90) vs resource=0 median 29.43. Diagnose separately: with Log=1 compare the same 3D level/camera with both WorldPerspectiveDepthTrial and WorldCutoutTrial disabled, then isolate each if performance recovers. No change to validated rendering defaults in this commit.


## Windows render performance triage (2026-12-19)

Build 478 (660e830), native Windows 11 Ryzen 7 PRO 8840U / Radeon 780M: log 074134 confirms SAVE NAME native accept result 1 and CHEATS input; with depth and cutout trials disabled, median 7.88 FPS (12 gameplay samples, range 6.41–9.99). Maintainer reports continued slowdown with Log=0. Log 140051 with both trials disabled and SPIDERMAN2K1FIX_D3D_NATIVE_DEVICE=1 records 36 gameplay samples: median 30.00 FPS (29.77–30.12). Menu 640x480 upper-left and in-game menu interaction unavailable with bypass, as reported by maintainer. This implicates the hooked rendering path but does not yet isolate individual hooks or rule out differences in rasterization workload caused by the viewport bypass.

New opt-in [Debug] RenderPerfTrace=1, Log=1: sample one foreground 3D frame every 30 Flips. Wall-clock micro-timing groups early transition, legacy UI, canvas/provenance, world context, final dispatch, indexed, original DrawPrimitive/DrawIndexedPrimitive, driver SetRenderState and SetViewport. Raw draw/state/viewports are inclusive subsets and must not be added to the other phases. Frame duration includes other native processing and previous Flip; GPU asynchronous execution and profiler overhead are not separately measured. No rendering options or native hook addresses changed. Reset native device bypass in PowerShell, enable both world trials and compare the same level. Send RENDER-PERF and FPS-TIMING log for analysis. No native field validation yet.


## Windows hot-path optimization (2026-12-19)

Build 479 (997126d), maintainer log 141433: 17 sampled foreground 3D frames. Median frame 193.581 ms, 7105 draws, early 41.138 ms, legacy UI 1.462 ms, canvas 0.912 ms, queue context 41.234 ms, final dispatch 93.629 ms (inclusive raw draw 13.529 ms), native state 0.054 ms. 4 ordinary FPS samples median 5.46. Inspect the hot paths: the native transition predicate repeatedly calls geom_rva (GetModuleHandleA(NULL) plus PE header reads), world context calls ReadProcessMemory for queue record count, and HD shadow/cutout repeat ReadProcessMemory for count/material. Avoid the Windows API calls without weakening provenance: cache the SHA-verified main image bounds once; preflight the fixed original queue (base 0x73C7B8, 0x3c00 records of 240 bytes) in committed, unguarded writable MEM_IMAGE pages within the original base 0x400000 and image extent. Only record+0x04 material or record+0x0C count are read directly, after exact record alignment and capacity checks. Values remain live, no texture/state caching or native writes. If preflight fails, fall back to original checked reads; non-queue and positive shadow/alpha-state checks unchanged. Debug-only RenderFastPath=0 returns to the previous read path, default enabled independently of Log after SHA verification. Field test on Windows with both world fixes on and RenderPerfTrace=1, observe menu, cutout/depth/shadow visual regression, collect same-level samples. No performance gain asserted until measured.
