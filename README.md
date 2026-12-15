# OpenAM-NL1

A 1:1 hardware-level VST3 / Standalone emulator of the **1995 Clavia Nord Lead 1** virtual analog synthesizer (supporting both the **12-Voice Expansion Board** and **4-Voice Stock** hardware configurations).

Instead of modeling the synth's sound in high-level code, **OpenAM-NL1** executes the real **Clavia Nord Lead 1 v2.70 EPROM** on a clean-room **Motorola MC68331 (CPU32)** microcontroller at **16.777216 MHz**, which boots and streams real-time voice synthesis parameters over the HI08 host bus to **1× or 3× Motorola DSP56002** 24-bit fixed-point DSPs chained over SSI at the exact hardware crystal rate of **98,304 Hz**.

Unofficial: not made, endorsed, or supported by Clavia Digital Musical Instruments AB.

![OpenAM-NL1 hardware panel running Program 41 in 12-Voice Expansion mode](docs/screenshots/preview.png)

## Hardware Architecture Emulated

### Control Board (1:1 Emulated Silicon)
- **Motorola MC68331 (CPU32) @ 16.777216 MHz** (`emu/Cpu68331.h/.cpp`):
  - Driven from the `32.768 kHz` master crystal via SIM PLL (`SYNCR = 0x7F08`, ×512).
  - Full 68000 + CPU32 instruction set extensions (`MULS.L`/`DIVS.L`, `EXTB.L`, scaled indexed / full extension words, 32-bit displacements, `MOVEC`, 4-word CPU32 Format-0 exception stack frames, 7-level interrupt priority).
  - **512 KB EPROM** (`27C4001`/`27C040` at `0x000000..0x07FFFF`, containing the 68k bootloader, 93 KB OS image, factory ROM patches, 24,576-entry pitch table, 16,384-entry filter/rate table, and 32 KB Morph table) and **256 KB Fast SRAM** (`0x100000..0x13FFFF`).
  - **SIM Periodic Interrupt Timer (PIT)** @ **4096 Hz** (`PICR = 0x010C`, `PITR = 0x0002`, Level 1 Vector 12).
  - **QSM / SCI MIDI UART** @ **31,250 bps** (`QILR/QIVR = 0x030E`, `SCCR0 = 0x11`, Level 3 Vector 14) for full bidirectional MIDI In/Out and SysEx transfers.
  - **GPT Port GP + PWMB (`0xFFF906..0xFFF927`)**: controls active-low DSP `/RESET`, bit-banged I2C EEPROM lines (`SDA` bit 4, `SCL` bit 5), and the authentic strain-gauge **Wooden Pitch Stick** auto-zero feedback loop (`PWMB` trim targeting ADC `0x84`).
- **24C16 2 KB I2C EEPROM** (`emu/I2cEeprom24C16.h`):
  - Exact bit-banged I2C protocol on GPT Port GP. On first boot with a blank EEPROM, the real Clavia firmware automatically formats it (`0xCB`/`0xCA` signatures at `0x7FD..0x7FE`) and initializes Slot A–D MIDI channels and user patch memory. Persisted automatically inside DAW plugin state.
- **Front Panel & Keybed I/O (`emu/NordLead1Board.h/.cpp`)**:
  - **29-Channel Pipelined 8-bit ADC** (`0x20200A` MUX + `0x202800` read, 1-conversion S&H pipeline) scanning all 25 front-panel pots, the Wooden Pitch Stick, Stone Mod Wheel, and Control Pedal.
  - **32-Bit Active-Low Button Matrix** (`0x202000..0x202006`) wiring all 29 tactile panel switches directly into the firmware's scanner and debouncer.
  - **Multiplexed LED & 7-Segment Display Latches** (`0x202008` data + `0x20200C` column select): all 48 panel LEDs (`0x3E..0x1F`, active-high) and both ruby-red 7-segment display digits (`0x7F`/`0xBF`, active-low) are rendered directly from the MC68331's live hardware latch writes.
  - **49-Key Dual-Contact Velocity Keybed Scanner** (`0x203000` strobe latch + SIM Port F `0xFFFA19` return bus) with velocity-proportional upper/lower switch travel timing at 4096 Hz.

### DSP Synthesis Engine (1× or 3× Motorola DSP56002)
- **Motorola DSP56002 24-Bit Fixed-Point DSP** (`emu/Dsp56002.h/.cpp`):
  - Clocked from MC68331 `ECLK` (`2.097152 MHz`) via DSP PLL (`PCTL = 0x7F001A`, ×27 → **56.623104 MHz** / 28.31 MIPS), generating the exact **98,304.0 Hz** (`CRA = 0x006102`) stereo SSI audio stream (`24 × 4096 Hz`).
  - Bit-exact 56-bit signed `A`/`B` accumulators with hardware saturation limiting, fractional `MPY/MPYR/MAC/MACR`, hardware `DIV`, modulo AGU (`R0–R7/N0–N7/M0–M7`), nested `DO`/`REP` hardware loops, simultaneous parallel `X:`/`Y:`/`L:`/`R` and dual `X:Y` moves, `MOVEM` self-modifying P-RAM (used by the firmware to dynamically patch stereo/mono SSI output modes), internal 256-word Sine ROM (`Y:$0100..$01FF`), and HI08 Host Boot Mode 2 + Fast/Long Host Command interrupts (`$93..$9E`).
  - **12-Voice Expansion Mode**: **3× DSP56002** in hardware SSI daisy-chain (`DSP2 [FINAL, 500w, Master] → DSP1 [CHAIN, 490w] → DSP0 [CHAIN, 490w] → Stereo DAC`), automatically detected by the firmware at boot (`12` voices).
  - **4-Voice Stock Mode**: **1× DSP56002** (`DSP0 [FINAL, 500w] → Stereo DAC`), switchable live from the top bar (`4` voices, ~3.5× realtime / <29% single-core CPU).
  - **4-Point Cubic Hermite Resampler** + gentle 5 Hz DC blocker cleanly converting Clavia's native 98,304 Hz 24-bit stream (including its `0x000555` DAC anti-mute DC bias) to any host DAW sample rate.

### Measured Hardware Verification
| Subsystem / Metric | Measured Result |
|---|---|
| Real v2.70 EPROM Cold Boot Sequence | `[  ]` → `[2.7]` → `[ E]` → `[ 1]` (`PWMB = 0x80`, Pitch Calib Error = `0`) |
| MC68331 Execution (14M+ boot instructions) | **0 illegal opcodes** |
| 3× DSP56002 Execution (477M+ instructions) | **0 unknown opcodes**, exact HI08 boot (`490 / 490 / 500` words) |
| 24C16 I2C EEPROM Auto-Format | `EEPROM[0x7FD] = 0xCB`, `EEPROM[0x7FE] = 0xCA`, Slots A–D = MIDI Ch 1–4 |
| Hardware Voice Detection (`$3A3E`) | **12 voices** (Expansion) / **4 voices** (Stock) |
| 4-Voice Stock Audio @ 48 kHz (`1× DSP56002`) | **28.6% single-core CPU** (`3.50×` realtime), `0.20 s` fast-boot |
| 12-Voice Expansion Audio @ 48 kHz (`3× DSP56002`) | **78.7% single-core CPU** (`1.27×` realtime), `0.48 s` fast-boot |
| Live Panel Controls | All 29 buttons, 48 LEDs, 25 pots, Pitch Stick, Mod Wheel, and 49-key keybed verified |

## Front Panel & DAW Integration

- **Authentic Clavia Hardware Interface**: Powder-coated crimson steel faceplate with studio softbox lighting, oiled Scandinavian walnut end cheeks, fluted Bakelite Clavia knobs with radial silkscreen scales and hover/drag value HUD, vector waveform and filter slope glyphs, recessed smoked-glass 2-digit ruby 7-segment display, sculpted wooden spring-return Pitch Stick, speckled Swedish granite Mod Wheel, and a crimson-felt 49-key velocity keybed (playable via mouse, MIDI, or QWERTY `Z–M` / `Q–U`).
- **Live Telemetry & Utility Bar**: Real-time ruby phosphor glass oscilloscope, 26-segment stereo LED peak meters, 1-click **12V Expansion / 4V Stock** hardware switcher, **LOAD ROM**, **LOAD .SYX**, **RESET**, and **75% / 100% / 125%** zoom scaling (plus free aspect-locked window resizing).
- **Drag-and-Drop & State Persistence**: Drop `.bin`, `.rom`, `.zip` (containing the 512 KB EPROM), or `.syx` bank/patch files directly onto the window. All 25 knobs are DAW-automatable via APVTS, and the full 2 KB `24C16` EEPROM saves/restores cleanly inside DAW projects.

## ROM File Setup

Original Clavia EPROM firmware binaries are **not** included in this repository. Supply your own 512 KB (`524,288`-byte) Nord Lead 1 EPROM dump (e.g., `27C4001` / `27C040` v2.70):

- Click **LOAD ROM** (or drag and drop a `.bin`, `.rom`, or `.zip` archive directly onto the plugin window).
- On startup, OpenAM-NL1 also automatically searches:
  1. The last loaded ROM path
  2. `<plugin_or_cwd>/roms/`
  3. `<Documents>/OpenAM-NL1/roms/`
  4. `<Downloads>` (including `.zip` archives containing the 512 KB EPROM)

## Building from Source

Requires CMake 3.22+ and a C++17 compiler (JUCE 8.0.9 is fetched automatically if `-DNL1_JUCE_DIR` is not supplied).

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

On Windows with LLVM `clang-cl` + Ninja + `xwin`:

```powershell
.\build.ps1
```

Outputs:
- Standalone Windows application: `build/OpenAMNL1_artefacts/Release/Standalone/OpenAM-NL1.exe`
- VST3 instrument plugin: `build/OpenAMNL1_artefacts/Release/VST3/OpenAM-NL1.vst3`

### Running Silicon & Hardware Tests

```powershell
.\build\test_68331.exe
.\build\test_dsp56002.exe
.\build\test_nl1_hw.exe roms/nord_lead_1_v270.bin
```

- `test_68331` *(no ROM required)*: verifies MC68331 CPU32 arithmetic, `MULS.L`, `EXTB.L`, SR IPL control, and 4-word CPU32 Format-0 vectored interrupts / `RTE`.
- `test_dsp56002` *(no ROM required)*: verifies DSP56002 internal Sine ROM, HI08 Host Boot Mode 2, fractional `MPY`/`MAC`, SSI TX output, simultaneous Dual `X:Y` parallel moves, and modulo AGU wraparound.
- `test_nl1_hw` *(requires user EPROM)*: boots the real v2.70 EPROM in both 12-voice expansion and 4-voice stock configurations, verifies zero illegal/unknown opcodes, Pitch Stick calibration, live A4 pitch and polyphonic chord synthesis, and real-time performance.

## Credits & License

- Emulator & plugin source code released under the [MIT License](LICENSE).
- Embedded UI typefaces (`Archivo`, `Jost`, `JetBrains Mono`, `Michroma`) are licensed under the SIL Open Font License 1.1 (see `fonts/OFL-*.txt`).
- Nord Lead is a trademark of Clavia Digital Musical Instruments AB. This is an independent, clean-room preservation and hardware emulation project.
