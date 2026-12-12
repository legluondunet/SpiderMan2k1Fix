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
