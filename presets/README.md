# Bundled Presets — Alan M Bank A

40 original Nord Lead 1 patches authored by **Alan Marcero**, curated from his Nord Lead 2X bank (non-Ring-Mod, non-distortion, non-Osc-1-Sine programs with exact Nord Lead 1 feature parity; 10 percussion kits excluded).

No proprietary Clavia firmware, EPROMs, or factory patches are included in this directory. Loading and auditioning presets in OpenAM-NL1 requires your own legally dumped 512 KB Nord Lead 1 v2.70 EPROM.

## Files

| File | Size | SHA-256 | Notes |
|---|---|---|---|
| `Alan_M_NL1_Bank_A.syx` | 5,560 bytes (`40 × 139` B) | `838937f96de7f90523fdf2695669d97486b0ac2547d18856db6c44942bc3ff23` | Bank 1 RAM program dumps (`P01–P40`), `dev=0x0F`, no checksum |
| `Alan_M_NL1_Bank_A_names.txt` | 418 bytes (40 lines) | — | One patch name per line (the Nord Lead 1 has a 2-digit LED display and stores no patch names inside raw 139-byte SysEx) |

## SysEx format and `dev=0x0F`

Each program frame uses the standard Clavia Nord Lead 1 layout (no checksum):

```text
F0 33 0F 04 01 <slot 0x00..0x27> <132 low-first nibbles> F7
```

- **`dev = 0x0F` (Global MIDI Channel 16):** Nord Lead 1 OS v2.70 cold-boots on Global MIDI Channel 16 and silently ignores `dev = 0x00` dumps unless Global Channel is changed to 1. Keeping `0x0F` ensures cold-boot import succeeds out of the box.
- **Category breakdown:** 10 Bass (`P01–P10`), 16 Lead (`P11–P26`), 9 Pad (`P27–P35`), 5 Pluck (`P36–P40`).
- **Voice mode note:** OpenAM-NL1 defaults to 12-voice expansion (6-voice polyphony on unison patches). On stock 4-voice mode or unexpanded hardware, unison patches play with 2-voice polyphony.

## Usage

- **In OpenAM-NL1's Patch & Bank Browser:** `Alan M Bank A` is embedded read-only at the top of the bank list (while startup with no saved session defaults to factory `ROM 41` from the user's EPROM and seeds blank User EEPROM slots `01–40` with `Alan M Bank A`; toolbar prev/next steps through `P01–P40` once a bundled patch is selected). Selecting a patch streams only that single 139-byte frame as a **Slot A edit-buffer dump** (`type = 0x00, spec = 0x00`, keeping `dev = 0x0F`), so auditioning never overwrites User RAM slots `01–40` in the emulated `24C16` EEPROM. Use the front-panel **STORE** workflow to save a patch into a User slot.
- **Full 40-slot RAM load (plugin or hardware):** Drag and drop `Alan_M_NL1_Bank_A.syx` onto OpenAM-NL1 (or click **LOAD .SYX**) to write all 40 Bank 1 RAM slots (`User 01–40`). On real Nord Lead 1 hardware, set Global MIDI Channel to 16 (or rewrite byte 2 to match your Global Channel) and disable Memory Protect before sending.

## Patch list

| Slot | Name | Category | Slot | Name | Category |
|---|---|---|---|---|---|
| `P01` | BA Bass 2 | Bass | `P21` | LD Lead 34 | Lead |
| `P02` | BA Bass 6 | Bass | `P22` | LD Lead 36 | Lead |
| `P03` | BA Bass 7 | Bass | `P23` | LD Lead 43 | Lead |
| `P04` | BA Bass 8 | Bass | `P24` | LD Lead 46 | Lead |
| `P05` | BA Bass 9 | Bass | `P25` | LD Lead 48 | Lead |
| `P06` | BA Bass 13 | Bass | `P26` | LD Lead 49 | Lead |
| `P07` | BA Bass 14 | Bass | `P27` | PD Pad 1 | Pad |
| `P08` | BA Bass 18 | Bass | `P28` | PD Pad 2 | Pad |
| `P09` | BA Bass 22 | Bass | `P29` | PD Pad 3 | Pad |
| `P10` | BA Bass 25 | Bass | `P30` | PD Pad 4 | Pad |
| `P11` | LD Lead 1 | Lead | `P31` | PD Pad 5 | Pad |
| `P12` | LD Lead 3 | Lead | `P32` | PD Pad 6 | Pad |
| `P13` | LD Lead 4 | Lead | `P33` | PD Pad 8 | Pad |
| `P14` | LD Lead 5 | Lead | `P34` | PD Pad 13 | Pad |
| `P15` | LD Lead 6 | Lead | `P35` | PD Pad 14 | Pad |
| `P16` | LD Lead 8 | Lead | `P36` | PLK Pluck 2 | Pluck |
| `P17` | LD Lead 21 | Lead | `P37` | PLK Pluck 5 | Pluck |
| `P18` | LD Lead 24 | Lead | `P38` | PLK Pluck 7 | Pluck |
| `P19` | LD Lead 27 | Lead | `P39` | PLK Pluck 8 | Pluck |
| `P20` | LD Lead 31 | Lead | `P40` | PLK Pluck 9 | Pluck |
