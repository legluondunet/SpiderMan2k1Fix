# Native vibration: diagnostic pilot

## Static retail evidence

Read-only disassembly of maintainer-provided SpideyPC.exe (SHA-256
`0a11a49f3f63d4bb15650f322d654553fc47234b01885b852a058ff074689dea`).
The executable has a vibration text entry and a DirectInput force-feedback
download error, so vibration is not a new game mechanic.

- 18 direct calls to the event dispatcher at VA 0x4794D0. It records a
  deadline at 0x6612B0 + controller index * 4, using the native counter
  0x6B4CA0, the low 16 bits of argument 2, and an additional 10 ticks.
  The other arguments are not yet fully characterized: the native adapter
  reduces a byte parameter and submits a five-byte command.
- Eight direct cancel calls to 0x479520. Native expiration at 0x4796A0
  checks the same counter, then asks the native adapter to stop the effect.
- 0x47968C calls 0x505970 after native controller/request checks. This
  adapter configures a periodic DirectInput effect (magnitude 2000, period
  5.0 seconds; the duration in DIEFFECT itself is infinite). The simulation
  deadline is therefore important; the periodic interval is not the event duration.
- The legacy DirectInput path requires the nonzero capability byte
  0x6B7928 and device pointer 0x6B7A2C; 0x6B7A68 holds the effect object.
  Native gameplay call sites commonly test the byte at 0x6828D3 first.
  This is an event gate, not evidence that the controller can actually vibrate.
- Neither the existing SDL3 probe nor the selected universal gameplay
  input bridge currently resolves SDL_RumbleGamepad.

## Test only, no motor output changes

With [Debug] Log=1, launch with SPIDERMAN2K1FIX_RUMBLE_TRACE=1.
Default path is unchanged, and the original calls are forwarded with their
original arguments and return values. All 30 call sites are exact-target
checked before changing any calls: 18 requests, 8 cancels, 1 adapter start,
3 adapter stops. State changes and events have bounded log budgets.

Play normal gameplay at 60 FPS with the selected controller: take damage,
perform attacks, try a fall or an environmental impact. If a motor actually
vibrates, note the approximate action and time. Then pause, resume, quit
and share the log. No cheat or particular level required. Repeat at 30 FPS
only if needed later to establish native tick cadence.

The state bitmask is 1=event-gate, 2=DI FF capable, 4=DI device, 8=DI effect.
The first diagnostic distinguishes a disabled event gate, native events
that do not reach the adapter, and attempted native output. It does not
claim physical rumble is available or prove an event's intended intensity.
A later patch should route the original event stream to the selected SDL3
pad, preserve game-defined timing and stop safely on pause/focus/owner loss.
No per-level additions or synthesis of unsupported events in this pilot.

No game assets included. Host syntax check and comparison of the 30 call
signatures against the SHA-verified binary passed; hardware testing pending.
