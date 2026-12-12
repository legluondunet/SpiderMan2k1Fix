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
