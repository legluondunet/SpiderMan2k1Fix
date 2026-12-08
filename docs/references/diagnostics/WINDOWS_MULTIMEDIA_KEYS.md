# Windows multimedia keys (#196)

Reported: Fn+F6 volume down does not work with the game focused.

## Original retail executable analysis

SHA256 `0a11a49f3f63d4bb15650f322d654553fc47234b01885b852a058ff074689dea`, 1507328 bytes, image base 0x400000, inspected with objdump.

- Keyboard initializer 0x501590 creates GUID_SysKeyboard (0x53C9E8), stores device in 0x6B7A5C.
- Native caller 0x50A572..0x50A585 computes first argument as (~global 0x2E0988C) & 1. Startup 0x5159A9 clears EBX and 0x5159DA stores it into that global, hence argument 1 on normal startup.
- Keyboard initializer 0x5015D3..0x5015F4 computes flags through NEG/SBB/AND 0x0F/ADD 6. Argument 1 produces 0x15 (exclusive + foreground + NOWINKEY); argument 0 produces 0x06 (nonexclusive + foreground). Native SetCooperativeLevel call at 0x5015F1 uses device vtable +0x34.
- Registered native WndProc 0x5152B0 forwards WM_APPCOMMAND (0x319) via default path 0x5153C3..0x5153D4, DefWindowProcA import 0x53B174. No separate volume handler; native message routing for that message is already present.
- Microsoft DirectInput documentation explains that exclusive keyboard access suppresses keyboard messages: https://learn.microsoft.com/en-us/previous-versions/windows/desktop/ee416594(v=vs.85)
- Microsoft WM_APPCOMMAND documentation: https://learn.microsoft.com/en-us/windows/win32/inputdev/wm-appcommand

## Candidate fix

Replace the single AND-immediate byte at VA 0x5015E5 (RVA 0x1015E5), 0x0F -> 0x00, so either branch requests DISCL_FOREGROUND | DISCL_NONEXCLUSIVE. Guard with exact owner, caller and instruction signatures after executable SHA verification, and refuse if keyboard device has already been created. Keep original polling, format, acquisition, bindings, mouse, joystick and WndProc. No new INI. No disk executable changes. No synthetic system keys.

Log `KEYBOARD-COOP: ACTIVE` confirms code patch, not real multimedia behavior. Verify on Windows in menu and gameplay: decrease/increase/mute (including held repeats), keyboard controls, Alt+Tab pause/resume, Windows key and controller, log. Check Wine separately. If no volume improvement or duplicate action, keep issue open and inspect actual VK_VOLUME/WM_APPCOMMAND delivery. Do not merge before field validation.

Separate branch from save-state diagnostics #195.
