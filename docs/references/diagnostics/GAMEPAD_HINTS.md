# Native tutorial controller hints

The SHA-verified retail image contains a nine-row script-trigger hint table
(0x558054, action masks 0x55809c). Its original trigger interpreter compares the
console-style message patterns, converts native action masks to the current
keyboard bindings, formats a persistent string at 0x6B3914 + 0x100 * row, then
calls the native timed notification constructor at 0x458850 from 0x4E1078.
One row is a continuation with no action; eight have one or two tokens.

Intercept only that CALL after exact call-context, constructor entry, table and
mask authentication. If the formatted pointer is an exact slot start and the
same SDL3 controller is the authenticated active gameplay owner, supply an
immutable process-lifetime string built from the native template and canonical
semantic controller mapping. No native key map, level script, timing, position,
font, text style, or background size override. Background width is still
computed by the original constructor using the replacement. Other messages and
keyboard-only sessions are unchanged. Existing on-screen messages retain the
device label chosen at creation; the next notification uses the current owner.

Family labels follow the existing controller guide's SDL3 semantic button labels.
Sony: CROSS/CIRCLE/SQUARE/TRIANGLE, L1/R1, R2; Xbox: A/B/X/Y, LB/RB, RT;
Nintendo: positional B/A/Y/X, L/R, ZR; unknown: descriptive positions.
Native action masks, including the native Jump mask in a separate midair
instruction, are preserved. No new artwork or icons.

Field tests: start with a selected DualShock and revisit the bank zipline prompt
(expected R1), punch/kick and web prompts. Verify unchanged native red background
and readability. Test Xbox RB and a keyboard-only session. Test both 30 and
60 FPS. With Log=1, SDL3-HINT lines identify translated slots and controller
families. The hook remains functional with Log=0.

Portable policy regression:
```bash
cc -std=c11 -O2 -Wall -Wextra -Werror ChatGPT/tests/test_gamepad_hints.c -o /tmp/test_gamepad_hints
/tmp/test_gamepad_hints
```
