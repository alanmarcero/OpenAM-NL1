# OpenAM-NL1

Hardware-level emulator of the 1995 Lead 1 virtual analog synthesizer, packaged as a VST3, AU, CLAP, LV2, and Standalone instrument. It executes a genuine Lead 1 v2.70 EPROM on an emulated Motorola MC68331 microcontroller at 16.777216 MHz, streaming real-time synthesis parameters over the HI08 host bus to dual stacked 12-Voice Expansion boards (24 voices total, 2x3 Motorola DSP56002 24-bit fixed-point DSPs, enabled by default) or 1x Motorola DSP56002 (4-Voice Stock) chained over SSI at 98,304 Hz.

Independent hardware preservation project: unaffiliated with or endorsed by any original hardware manufacturer.

![OpenAM-NL1 keyboard with the Program 41 demo in 12-Voice Expansion mode](docs/screenshots/preview.png)

[Install plugins with OpenVST Manager](https://github.com/alanmarcero/alan-m-OpenVSTManager-releases/releases/latest) | [All plugins at alanmarcero.com/plugins](https://alanmarcero.com/plugins)

## Bring your own ROM

No proprietary firmware or ROM files are included in this repository. Supply your own legally dumped 512 KB (`524,288`-byte) Lead 1 EPROM image (for example, a `27C4001` / `27C040` v2.70 dump).

| File | Description | Size |
|---|---|---|
| `*.bin`, `*.rom`, or `*.zip` | Lead 1 v2.70 EPROM (`27C4001` / `27C040`, or a `.zip` archive containing it) | 524,288 bytes (512 KB) |

On startup, OpenAM-NL1 searches for a valid 512 KB ROM in this order:

1. Last loaded ROM path saved in settings
2. `<cwd>/roms/`
3. `<plugin_or_executable>/roms/`, `<plugin_or_executable>/../roms/`, and `<plugin_or_executable>/../../roms/`
4. `<Documents>/OpenAM-NL1/roms/`
5. `<Downloads>` (files matching `*Lead*1*.*`)

You can also click **LOAD ROM** on the utility strip or drag and drop a `.bin`, `.rom`, or `.zip` file onto the plugin window.

## Emulated hardware architecture

| Subsystem | Emulated hardware | Implementation details |
|---|---|---|
| Control CPU | Motorola MC68331 (CPU32) @ 16.777216 MHz (`emu/Cpu68331.h/.cpp`) | Driven from 32.768 kHz crystal via SIM PLL (`SYNCR = 0x7F08`, x512); full 68000 + CPU32 extensions (`MULS.L`/`DIVS.L`, `EXTB.L`, 32-bit displacements, `MOVEC`, 4-word Format-0 exception frames, 7-level IPL). |
| Memory and timers | 512 KB EPROM, 256 KB Fast SRAM, SIM PIT @ 4096 Hz | EPROM at `0x000000..0x07FFFF` (bootloader, OS, factory patches, pitch/filter/morph tables); SRAM at `0x100000..0x13FFFF`; PIT at Level 1 Vector 12 (`PICR = 0x010C`, `PITR = 0x0002`). |
| MIDI and GPT I/O | QSM/SCI MIDI UART @ 31,250 bps, GPT Port GP + PWMB | Bidirectional MIDI In/Out and SysEx (`QILR/QIVR = 0x030E`, `SCCR0 = 0x11`); Port GP drives active-low DSP `/RESET`, I2C EEPROM lines, and strain-gauge Pitch Stick auto-zero feedback (`PWMB` targeting ADC `0x84`). |
| Non-volatile memory | 24C16 2 KB I2C EEPROM (`emu/I2cEeprom24C16.h`) | Bit-banged I2C on GPT Port GP. Blank EEPROMs are formatted automatically by the firmware on cold boot (`0xCB`/`0xCA` at `0x7FD..0x7FE`) and persisted in DAW plugin state. |
| Front panel and keybed | 29-ch ADC, 32-bit button matrix, LED/7-seg latches, 49-key scanner (`emu/NordLead1Board.h/.cpp`) | Pipelined 8-bit ADC (`0x20200A`/`0x202800`) scanning 26 pots, Pitch Stick, Mod Wheel, and Control Pedal; 29 tactile buttons (`0x202000..0x202006`); 48 LEDs and 2-digit 7-seg driven directly from MCU latch writes (`0x202008`/`0x20200C`); 49-key dual-contact velocity keybed scanned at 4096 Hz. |
| Synthesis DSP | 2x3 (24-voice dual expansion) or 1x (4-voice stock) Motorola DSP56002 @ 56.623104 MHz (`emu/Dsp56002.h/.cpp`) | 24-bit fixed-point DSPs clocked via PLL (`PCTL = 0x7F001A`, x27 from 2.097152 MHz `ECLK`), outputting 98,304 Hz stereo SSI audio. Full 56-bit `A`/`B` accumulators, fractional `MPY/MAC`, hardware `DIV`, modulo AGU, `DO`/`REP` loops, dual `X:Y` parallel moves, `MOVEM` self-modifying P-RAM, internal 256-word Sine ROM, and HI08 Host Boot Mode 2. |
| Hardware configurations | 24-Voice Dual Expansion (default) or 4-Voice Stock | Default expansion mode stacks 2x 12-Voice Expansion boards (24 voices total; each board chains 3x DSP56002 over SSI: `DSP2 [FINAL, 500w] -> DSP1 [CHAIN, 490w] -> DSP0 [CHAIN, 490w] -> DAC`), distributing polyphonic notes round-robin / least-busy and gating the secondary board at ~0% CPU while idle; 4-voice stock mode runs 1x DSP56002 (`DSP0 [FINAL, 500w] -> DAC`), switchable live from the utility strip. |
| Host audio output | 4-point cubic Hermite resampler + 5 Hz DC blocker + Analog Unison Ensemble | Converts the native 98,304 Hz 24-bit stream (removing the `0x000555` DAC anti-mute DC offset) to any DAW sample rate, with an optional 2..12-voice Analog Unison Ensemble stage. |

## Front panel and DAW integration

- The 1995 keyboard layout has blue modules on a dark panel, a red steel case, a wooden Pitch Stick, a stone mod wheel, and 49 velocity-sensitive keys. Play with the mouse, DAW MIDI, or QWERTY (`Z-M` / `Q-U`). Drag the stick sideways to bend pitch and release to return to center. Drag the wheel vertically or double-click it to reset.
- Click **Shift** above the wheel to latch it. Click the destination list beside it to cycle wheel routing. **Set** latches velocity morph while you turn knobs. **Clear** sends the existing Shift + Morph combination.
- Plugin-only controls (LOAD ROM, 12V/4V, LOAD .SYX, RESET, scope, meters, 75/100/125 zoom) sit on a thin strip under the case, off the red face.
- All 26 front-panel pots are DAW-automatable via APVTS, and the full 2 KB `24C16` EEPROM saves and restores inside DAW projects. Drop `.bin`, `.rom`, `.zip`, or `.syx` files directly onto the plugin window.

## Bundled presets

OpenAM-NL1 embeds **Alan M Bank A** (`presets/Alan_M_NL1_Bank_A.syx`), a read-only bank of 40 original patches authored by Alan Marcero and curated from his Lead 2X bank (non-Ring-Mod, non-distortion programs), paired with display names from `presets/Alan_M_NL1_Bank_A_names.txt`. When a user EPROM is loaded with no saved session to restore, startup defaults to factory `ROM 41` and seeds blank User EEPROM slots `01–40` with Alan M Bank A so every hardware slot is playable (existing user banks are never overwritten); selecting a bundled patch sends only that single 139-byte frame (`dev=0x0F`, Global MIDI Ch 16) into Slot A's edit buffer without overwriting User RAM `01–40`. See [presets/README.md](presets/README.md) for the SHA-256, patch list, and full-bank import notes.

## Hardware verification

| Subsystem / metric | Measured result |
|---|---|
| v2.70 EPROM cold boot sequence | `[  ]` -> `[2.7]` -> `[ E]` -> `[ 1]` (`PWMB = 0x80`, Pitch Calib Error = `0`) |
| MC68331 execution (14M+ boot instructions) | 0 illegal opcodes |
| 3x DSP56002 execution (477M+ instructions) | 0 unknown opcodes, exact HI08 boot (`490 / 490 / 500` words) |
| 24C16 I2C EEPROM auto-format | `EEPROM[0x7FD] = 0xCB`, `EEPROM[0x7FE] = 0xCA`, Slots A-D = MIDI Ch 1-4 |
| Hardware voice detection (`$3A3E`) | 24 voices (2x 12-Voice Expansion boards) / 4 voices (Stock) |
| 4-Voice Stock @ 48 kHz (1x DSP56002) | 28.6% single-core CPU (`3.50x` realtime), `0.20 s` fast-boot |
| 12-Voice Expansion @ 48 kHz (3x DSP56002) | 78.7% single-core CPU (`1.27x` realtime), `0.48 s` fast-boot |
| Panel I/O coverage | All 29 buttons, 48 LEDs, 26 pots, Pitch Stick, Mod Wheel, and 49-key keybed verified |

## Building from source

Requires CMake 3.22+ and a C11/C++17 compiler. Formats default to VST3, CLAP and Standalone, plus AU on macOS and LV2 on Linux (`-DOPENAM_BUILD_CLAP=OFF` skips CLAP). JUCE 8.0.9 is fetched from GitHub unless `-DNL1_JUCE_DIR=/path/to/JUCE` is set.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

On Windows with LLVM `clang-cl`, Ninja, and `xwin`:

```powershell
.\build.ps1
```

Outputs are written under `build/OpenAMNL1_artefacts/Release/` (`VST3/OpenAM-NL1.vst3`, `CLAP/OpenAM-NL1.clap`, `AU/OpenAM-NL1.component` on macOS, `LV2/OpenAM-NL1.lv2` on Linux, and `Standalone/OpenAM-NL1`).

### Running tests

```bash
./build/test_68331
./build/test_dsp56002
./build/test_presets
./build/test_dual_board
./build/test_nl1_hw roms/lead_1_v270.bin
```

- `test_68331` (no ROM required): checks MC68331 CPU32 arithmetic, `MULS.L`, `EXTB.L`, SR IPL handling, and 4-word Format-0 vectored interrupts / `RTE`.
- `test_dsp56002` (no ROM required): checks internal Sine ROM, HI08 Host Boot Mode 2, fractional `MPY`/`MAC`, SSI TX output, Dual `X:Y` parallel moves, and modulo AGU wraparound.
- `test_presets` (no ROM required): verifies `presets/Alan_M_NL1_Bank_A.syx` (5,560 bytes, 40 × 139-byte NL1 frames, `dev=0x0F`, 7-bit interior bytes, low-first nibble bounds) and its 40 matching patch names.
- `test_dual_board` (no ROM required): verifies 24-voice dual-board routing, per-channel note ownership, Mono/Legato routing to board 0, sustain hold, and idle secondary-board CPU gating.
- `test_nl1_hw` (requires user EPROM): boots v2.70 EPROM in both 12-voice expansion and 4-voice stock configurations, checking zero illegal opcodes, Pitch Stick calibration, A4 pitch, polyphonic synthesis, and real-time throughput.

## License

Emulator and plugin source code are licensed under the [MIT License](LICENSE). Bundled presets in `presets/` are original patches authored by Alan Marcero. Bundled UI fonts (`Archivo`, `Jost`, `JetBrains Mono`, `Michroma`) are licensed under the SIL Open Font License 1.1 (see `fonts/OFL-*.txt`).
