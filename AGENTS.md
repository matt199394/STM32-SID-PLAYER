# AGENTS.md

## Project

Fork of [Bakisha/STM32-SID-PLAYER](https://github.com/Bakisha/STM32-SID-PLAYER) (upstream baseline: V1.7)
for **STM32F411CE BlackPill**, with:

- SID 6581/8580 + 6502/6510 emulation, audio on **PA8 PWM** (optional DAC code remains disabled);
- **SSD1306 128x64 I2C LCD**;
- **rotary encoder** navigation and subtune/file control;
- voice LEDs, IR remote support (NEC);
- SD-card folder/subfolder browser and settings stored on SD;
- runtime SID emulator settings, software volume, random playback, VU meters.

Repository: `https://github.com/matt199394/STM32-SID-PLAYER` (branch `master`).
Sketch folder must remain named `STM32SID_PLAYER_SDCARD_IR/`.

## Hardware (STM32F411CE BlackPill)

| Function | Pin |
|---|---|
| Audio PWM | PA8 |
| SD card CS | PA1 (SPI1: PA5/PA6/PA7) |
| IR receiver | PB13 |
| Voice LEDs 1/2/3 | PB0 / PB1 / PB2 |
| Status LED | PC13 |
| LCD SSD1306 I2C | PB6 (SCK), PB7 (SDA), address 0x3C |
| Rotary encoder CLK / DT | PA2 / PA3 |
| Rotary encoder button | PA4 |

No DS1803/volume potentiometer is used. Output volume is software-controlled.

## Build and flash

Tested toolchain: `arduino-cli`, STM32duino core `STMicroelectronics:stm32` 2.12.0,
SdFat 2.3.0, Adafruit GFX / Adafruit SSD1306 + BusIO, Wire, SPI.

Board FQBN (with 110 MHz overclock build property):

```bash
FQBN="STMicroelectronics:stm32:GenF4:pnum=BLACKPILL_F411CE,opt=o3lto"
```

Compile:

```bash
arduino-cli compile --fqbn "$FQBN" STM32SID_PLAYER_SDCARD_IR
```

Compile and flash through ST-Link V2 (OpenOCD SWD):

```bash
arduino-cli compile -u \
  --fqbn "STMicroelectronics:stm32:GenF4:pnum=BLACKPILL_F411CE,opt=o3lto,upload_method=OpenOCDSTLink" \
  STM32SID_PLAYER_SDCARD_IR
```

Always compile with optimization **Fastest (-O3) with LTO**.

If upload fails with OpenOCD `flash write algorithm aborted` / lockup, retry once
(`arduino-cli upload ...`); check `lsusb | grep 0483:3748` for ST-Link detection.
Do not normalize line endings across files: the sketch contains mixed LF/CRLF files.

## Clock / overclock

In `02_ram.ino` (`SystemClock_Config`):

- HSE 25 MHz, `PLLM=25`, `PLLN=220`, `PLLP=2` -> **110 MHz**
- `FLASH_LATENCY_4`
- APB1 `/2`, APB2 `/1`

`F_CPU` is defined **before** `xx_SID.h` in `STM32SID_PLAYER_SDCARD_IR.ino` as
`110000000UL`, so `magic_number = F_CPU / 1000000` is 110 and PWM/UI/debug agree.
110 MHz is outside STM32F411CE spec (100 MHz max); if instability occurs, reduce
`PLLN`/`F_CPU` and adjust `FLASH_LATENCY`. APB1 is at 55 MHz (also out of spec).

## Architecture / file map

Sketch `.ino` files are concatenated alphabetically after the main `.ino`.

- `STM32SID_PLAYER_SDCARD_IR.ino` - user configuration, pins, `F_CPU` override, includes.
- `01_HVSC.h` - HVSC79 folder list (1883 folders), used by legacy IR playlist and random mode.
- `02_ram.ino` - `SystemClock_Config()`, RAM allocation (`calloc(RAM_SIZE+1)`).
- `03_6502.ino` - Fake6502 CPU emulator and SID register write mapping.
- `10_SD.ino` - settings file read/write, SD browser, direct `SD_LOAD_PATH()`,
  adjacent SID navigation, random mode, runtime settings, volume menu, VU globals.
- `20_hardware.ino` - PWM/Timer1, Timer2 IRQ, pin init, rotary interrupts on A+B,
  voice LEDs, DAC optional branch.
- `30_tuneChecks.ino` - SID header compatibility, PAL speed 19968 us.
- `40_IRQ.ino` - SID emulator, ADSR, filters (runtime enabled/freq/sens),
  software output volume scaling, VU average accumulation.
- `50_autoconfig.ino` - `CPU_test()`, `emulate_cpu_speed`, `autoconfigMultiplier()`.
- `60_sounds.ino` - error sounds, `reset_SID()`.
- `70_SIDinfo.ino` - serial SID info/help.
- `71_LCD_SSD1306.ino` - all LCD screens: info, browser, settings, volume,
  VU meters, marquee scrolling, partial I2C page updates.
- `76_IR.ino` - NEC IR input and IR commands (8 extends tune, 0 next subtune,
  3 random file same folder, 6 random folder, etc.).
- `83_rotaryEncoder.ino` - quadrature decoder ISR and button/menu state machine.
- `90_debug.ino` - serial debug helpers.
- `SDCONFIG.h`, `xx_6502.h`, `xx_RAM.h`, `xx_SID.h`, `xx_ROTARY.h` - local headers.
- `z_SetupLoop.ino` - setup and main player/loader loop (must stay last alphabetically).

## Controls and UI behavior

### Rotary encoder

- Quadrature state table on both `pinA` and `pinB`, `ROTARY_STEPS_PER_CLICK=4`,
  `ROTARY_DIRECTION=1` in `xx_ROTARY.h`; button active LOW with internal pull-up.
- Button is edge-detected (`encoderButtonDown`); never act on idle released state.
- While **playing**:
  - SID with `SID_number_of_tunes > 1`: rotate = previous/next subtune.
    **No manual wrap**: at first/last subtune rotate -> previous/next SID in current folder.
  - SID with 1 tune: rotate = previous/next SID in current folder.
  - Next/previous SID skips unplayable `.sid` files and reloads current SID if none load.
- Click sequence outside browser, classified after a 450 ms multi-click window:
  - single click: opens browser;
  - double click: activates the playback volume overlay (`volume_overlay`), rotate
    adjusts `output_volume`; auto-closes after 1.2 s of inactivity, restoring info/VU;
  - triple click: toggle VU meter screen (`vu_mode` 0/1).
- Long press 700 ms outside browser: toggle random mode `RND`.
- Inside browser: rotate moves selection (wrap list, scroll window follows selection);
  press activates selection; `[Settings]`, `[Volume]`, `[Resume]` are special entries.

### Browser / directory

- Starts at current SID directory; `..` goes parent (at `/` it exits and resumes).
- Lists directories (`name/`) and `.sid` files; sorted case-insensitively; max 160 entries.
- Strings longer than 21 display columns scroll horizontally (marquee), both in info
  and browser screens; partial page updates only (I2C 400 kHz).
- Special entries (always reserved right after `..` in every directory, even when the
  listing is truncated at 160 entries): `[Resume]`, `[Settings]`, `[Volume]`.

### Info screen

8 rows, 21 columns, size 1:
0 name, 1 `by author`, 2 `Rel: ...`, 3 `Model: ...`, 4 `Video: ...`,
5 `Clock: ...`, 6 `Tune: x/y  <>` (if multi), 7 `RND: ON/OFF  TYPE`.
No file/folder index rows. Long rows scroll instead of truncating.

### Settings menu (`[Settings]`)

- `Filter: ON/OFF` - runtime filter bypass.
- `Freq: xxxx Hz` - 2000..18000 step 500; recomputes `w0_max_dt`,
  `w0_constant_part`, `w0`, `w0_ceil_dt` via `applyFilterSettings()`.
- `Sens: 1/2/4/8/16` - runtime filter sensitivity in `40_IRQ.ino`.
- `Back`.
Rotate selects/edit changes, press enters/confirms; settings saved to SD.

### Volume (`[Volume]` in directory only)

Software `output_volume` 0..100% (step 5), applied at end of SID sample calculation
in `40_IRQ.ino`; independent from SID register `$D418`/`MASTER_VOLUME`.
Rotate adjusts, press returns to directory and saves to SD settings.
During playback, double click activates the same volume adjustment as a temporary
overlay (rotate = adjust, auto-close after inactivity, saved to SD).

### Random mode

Long press outside browser toggles `random_mode`. Enabling requests a random folder
from `FOLDER_PLAYLIST` (HVSC `C64Music`) and random playable SID; at end of tune
(and explicit next) selects another random SID. Long press again disables.

### VU meters

- Triple click toggles VU screen; screen shows **only** three meters `V1`, `V2`, `V3`.
- `40_IRQ.ino` accumulates `(WaveformDA_x * ADSR_volume_x) >> 4` and counts samples
  when `vu_mode != 0`; `updateVuLevels()` computes average, scales `(avg*100)>>16`,
  fast attack/slow release.
- Partial display update: logical bars at y=16/32/48 under `display.setRotation(2)`
  map to physical pages 5/3/1, sent with `LCD_send_page()`.

### Startup screen

`LCD_SSD1306_hard_info()` shows 110 MHz, `6510 CPU: <emulate_cpu_speed>%`
(computed by `CPU_test()` at every startup), sample rate, PWM frequency.

## Settings file format (SD root)

Filename: `STM32 SID PLAYER Settings <compile TIME DATE>.bin` (colons replaced by `-`).

Layout (little-endian):
- bytes 0..9: `period`, `multiplier`, `current_file`, `current_folder`, `total_sid_files` (uint16 each)
- byte 10: path length `N`; bytes 11..11+N-1: full path of last SID (ASCII)
- optional 5 bytes after path: filter_enabled (1), filter_frequency (uint16 LE),
  filter_sensitivity (1), output_volume (1)

Old 10-byte settings remain readable; missing extension bytes use defaults.

## Important implementation constraints / pitfalls

- `F_CPU` must be overridden before `xx_SID.h` is included, otherwise `magic_number`
  uses the core's 100 MHz build flag and PWM timing is wrong.
- Preserve `display.setRotation(2)` mapping when using partial page updates:
  logical row `r` (y = r*8) -> physical page `7 - r`.
- LCD updates during playback must use partial page writes (`LCD_send_page`) and be
  rate-limited (VU ~120 ms, marquee ~80 ms, one page per tick) to avoid blocking
  6502 emulation; avoid full `display.display()` in the 50 Hz frame callback.
- Do not leave `player == false` without pending flags: the loader would loop
  silently without processing rotary input. `z_SetupLoop.ino` has a safety guard
  that opens the browser, and `playAdjacentSid()` retries/falls back.
- Manual subtune changes use `manual_tune_change`; auto tune cycle still advances
  to next file when returning to default tune. End-of-tune/next-file advancing uses
  `playAdjacentSid()` on the current SID directory (not the legacy HVSC
  `FOLDER_PLAYLIST` index), so playback continues with the next SID in the same folder.
- Browser list capacity 160 entries; larger directories are truncated at scan time.
- `SD_LOAD_PATH()` must set `SID_DIR_name`, `SID_filename`, `SID_path_filename`,
  `PLAYABLE_SID`, load header `$0380`, call `player_setup()` and `reset6502()`.

## Verification checklist after changes

1. `arduino-cli compile --fqbn "$FQBN" STM32SID_PLAYER_SDCARD_IR` succeeds.
2. Flash via ST-Link (retry once if OpenOCD flash write lockup).
3. Boot: startup screen shows 110 MHz and a CPU % value (e.g. ~128%).
4. Browser opens on short click; navigation/selection/scroll work; `[Resume]`,
   `[Settings]`, `[Volume]` work.
5. Playback: single-tune rotary = prev/next SID; multi-tune rotary = prev/next
   subtune (no wrap -> adjacent SID); unplayable SIDs are skipped.
6. Double click opens the volume overlay (rotate adjusts, auto-closes); settings persist.
7. Triple click toggles VU screen showing only V1/V2/V3 meters; bars move with audio.
8. IR and random mode still function; long strings scroll in info/browser.

## Credits / upstream

Original project by Bakisha: https://github.com/Bakisha/STM32-SID-PLAYER
Fake6502: http://rubbermallet.org/fake6502.c ; filter code inspired by reSID.
Voice LED code from Nightfall Xad. See LICENSE.
