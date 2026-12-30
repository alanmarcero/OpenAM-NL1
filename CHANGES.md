# OpenAM-NL1 changes

## 1.5.2
- Added top-level `MIDI Learn` / `MIDI Unlearn` items to every parameter right-click menu, an in-editor MIDI Learn status and confirmation banner (Esc or click to cancel), friendly parameter names in the hover info bar while learning, and Channel Mode Message (CC 120-127) guards during MIDI Learn.

## 1.5.1
- Fixed the front-panel `MORPH` LED failing to repaint when `BTN_MORPH_SET` or `BTN_SHIFT` latch states toggled on or off without a simultaneous firmware `ledMask` change.

## 1.5.0
- Reduced 24-voice dual-board CPU load by batching 4-sample `DSP56002` blocks inside a shared `CHAIN` x86_64 JIT image, unpacking `X0`/`X1`/`Y0` and `R3`/`R6` into dedicated registers with constant-base modulo AGU updates and direct internal X-RAM addressing, fusing `CMP`/`MAC` + branchless `Tcc` flag pairs, inlining `MC68331` EA/ALU helpers with O(1) sub-step cooperative-scheduler idle fast-forwarding, and running sub-256-sample dual-board blocks sequentially on a warm core without spin-wait or kernel wakeup overhead.

## 1.4.12
- Added a clean-room x86_64 native basic-block JIT compiler for the 512-word internal `DSP56002` P-RAM (with POSIX W^X / macOS `MAP_JIT` executable page support and computed-goto fallback), branchless modulo AGU updates (`(Rn)+`, `(Rn)-`, `(Rn)+-Nn`), backward `Tcc` and `U`/`E` CCR liveness analysis, unaliased reconstruction filter state in `renderAudio()`, and event-driven `DualBoardPool` inter-block worker parking without 4 ms busy-spinning, cutting 24-voice real-time CPU demand by over 3x with bit-exact audio output and zero added plugin latency.

## 1.4.11
- Switched Windows builds to `ClangCL` (`/O2 /clang:-O3`), added direct ROM/RAM fast-memory paths and `DSP56002` instruction decode caching (`preserve_most` cold helpers, fast `DO` loop checks, bit-reversed AGU lookup), parallelized active dual-board blocks via `DualBoardPool`, and eliminated per-block audio-thread allocations and UI lock contention.

## 1.4.10
- Displayed the plugin version in the bottom-right corner of the hover info bar, clear of hover text and the corner resize grip.

## 1.4.9
- Raised default polyphony to 24 voices by stacking two 12-voice expansion boards with least-busy/round-robin note routing, per-channel Note Off tracking, Mono/Legato/Unison routing to the primary board, identical single-voice loudness, and idle gating on the secondary board.
- Excluded `python`, `python3*`, and `pythonw` helper processes from writing `LastSessionState`.
- Added Windows CI verification that the packaged `Contents/x86_64-win/*.vst3` binary exists and is non-empty before validation and archiving.

## 1.4.8
- Balanced automation change gestures across panel knobs, released active mouse notes when dragging off the keybed, and guarded QWERTY shortcuts during text entry and overlays.
- Direct value entry pre-fills and parses formatted parameter text, popup menus anchor to their target controls, and resetting to default clears active MIDI CC overrides.
- Fixed Extended Settings `Interface & HW` ROM status text layout and stopped browser audition notes when closing overlays.

## 1.4.7
- Selecting Lock / MIDI CC from the ANALOG unison menu opens the submenu at the ANALOG button instead of at the pointer.

## 1.4.6
- Right-click and Alt-click on a toolbar button or the master volume do nothing. Before, they ran the button, moved the volume to the pointer or reset it to 0 dB.

## 1.4.5
- Program Change values 99 to 108 reach the firmware and select Percussion Kits P0 to P9. The plugin clamped them to 98, so they all selected ROM 99.
- Exp .syx saves the 40 User programs as program dumps that load back into the User bank (40 messages, 5,560 bytes). It saved one 4,102-byte message of raw EEPROM data, which importers do not read as programs. The raw EEPROM .bin backup is still available.
- On a first start without a saved session, the LED shows program 41, the program the toolbar names. It showed 40 for about the first second. Opening the first instance and loading a ROM now take up to 0.2 s longer.
- The Semitones knob reads -60 to +60 st, the range in the manual (it read -24 to +24 st). The pitch it plays does not change.
- Right-click and Alt-click on 12V EXP open its parameter menu, as on the other buttons.
- The OSC 1+2 and ARP DOWN labels no longer run into the ECHO / RND / UP-DN bracket.
- Knob and button menus open at the clicked control instead of at the panel edge. The ANALOG unison menu has a Lock / MIDI CC item with Lock, CC Assignment and Value for the model, body and vintage parameters, as on the other controls.
- The Copy A/B button is wide enough for its "A>B" label in the Windows font.
- Output Trim changes ramp over 20 ms instead of stepping at the block edge.
- The plugin reports a 511 s tail (it reported 4 s), which covers the longest amp release through the Post-FX rack, so offline bounces keep the whole tail.
- The plugin has one stereo output. The Slot B, C and D outputs were always silent, because the instrument has only the L and R outputs. Sessions saved with v1.4.4 load with the same parameter values.
- The SoftClip limiter passes audio below 0.70 of its ceiling unchanged, and the LIM button stays lit only while the limiter is on.
- Switch parameters, such as Analog Unison and 12-Voice Expansion, restore as fully on or off when a session loads.
- Extended Settings no longer shows controls that OpenAM-NL1 does not read, or the Load Scala, Load Keyboard Map, Load AnaMark and Reset to 12-TET buttons, which did nothing.
- Standalone crash recovery checks the settings file the app writes, and validators and test hosts no longer write the last-session file.
- The README names the CLAP format in the format list, the build defaults and the outputs.
