STM32-SID-PLAYER - fork for STM32F411CE BlackPill
=================================================

SID 6581/8580 and 6502/6510 CPU emulator for STM32 microcontrollers, based on
Bakisha/STM32-SID-PLAYER (upstream V1.7) with a custom fork adding LCD, rotary
encoder, folder browser and runtime emulator settings.

Original project: https://github.com/Bakisha/STM32-SID-PLAYER
This fork:        https://github.com/matt199394/STM32-SID-PLAYER


FORK FEATURES
-------------

- STM32F411CE BlackPill overclocked to 110 MHz (PLLN=220, FLASH_LATENCY_4,
  F_CPU=110 MHz aligned before xx_SID.h; magic_number=110).
- LCD SSD1306 128x64 I2C:
  - SD folder/subfolder browser with directories and .sid files;
  - info screen for the playing SID (name, author, release, model, video,
    clock, subtune, random mode/format); no file/folder index rows;
  - long names scroll horizontally (marquee) in info and browser screens;
  - settings menu and volume screen;
  - VU meters for the three SID voices (V1/V2/V3).
- Rotary encoder:
  - quadrature decoder on both CLK/DT pins, internal pull-ups, 4 transitions
    per detent, non-blocking debounce;
  - browser navigation (rotate = move, press = enter/select);
  - playing a single-tune SID: rotate = previous/next SID in current folder;
  - playing a multi-tune SID: rotate = previous/next subtune (no wrap: at the
    first/last subtune it moves to previous/next SID);
  - short click: open browser;
  - double click: activate volume adjustment overlay (rotate to adjust);
  - triple click: toggle VU meter screen;
  - long press (700 ms): toggle random SID playback (RND).
- Random playback: picks random HVSC folder and random playable SID; at end of
  tune selects another random SID.
- Runtime emulator settings (saved on SD settings file):
  - Filter ON/OFF;
  - Filter frequency 2000..18000 Hz (step 500);
  - Filter sensitivity 1/2/4/8/16;
  - Output volume 0..100% (software, independent from SID $D418 volume).
  Volume is adjusted from directory entry [Volume] or, during playback, via
  double click + rotate (temporary overlay, auto-closes after 1.2 s of inactivity).
- DS1803 I2C potentiometer support removed.
- Unplayable SIDs are skipped automatically when advancing; loader cannot stay
  blocked without processing rotary commands.
- IR remote (NEC) and voice LEDs retained from upstream/fork.
- Startup screen shows 110 MHz and 6510 CPU emulation percentage (CPU_test).


HARDWARE / WIRING (STM32F411CE BlackPill)
----------------------------------------

irPIN           --> PB13  (IR receiver, NEC)
LED_VOICE_1/2/3 --> PB0 / PB1 / PB2  (active high, series resistors 390 Ohm)
LED_BUILTIN     --> PC13  (status LED, onboard)
SD card (SPI1)  --> CS PA1, SCK PA5, MISO PA6, MOSI PA7
LCD SSD1306 I2C --> SCL PB6, SDA PB7  (address 0x3C)
ROTARY_ENCODER  --> CLK PA2, DT PA3, button PA4 (to GND, internal pull-up)
AUDIO OUT       --> PA8 (PWM) -> R1/C2 filter -> P1 10K potentiometer -> GND

            .----------.
            |  SSD1306 |
            |  PB7 PB6 |
            .----------.
               |   |
  .------------------------------------------------------.          +----------+
  | STM32F411CE                                          |--3.3V--->| IR recv  |
  |                                                      |--PB13--->|          |
  |                                                      |--GND---->|          |
  .-----------------------|-|-|----|--|--|----|----------.          +----------+
  |  P   P P P            P P P    P  P  P   P|
  |  A   A A A            A A A    B  B  B   A|
  |  1   5 6 7            2 3 4    0  1  2   8.---|R1|---+---|C2|---+
  |  |   | | -- SD_MOSI   | | |    |  |  |             |           |
  |  |   | ---- SD_MISO   rotary   |  |  |             C           |
  |  |   ------ SD_CLK    enc      R2 R3 R4            1           |
  |  ---------- CS_SDARD           |  |  |             |           |
  |                                L  L  L            -+-          |
 -+-                               E  E  E            GND          +---[P1]--- AUDIO OUT
 GND                               D  D  D                          |
                                   1  2  3                         GND
                                   |  |  |
                                   +--+--+
                                     GND

  R1 = 100-500 Ohm
  R2 = R3 = R4 = 390 Ohm
  C1 = 10-100 nF
  C2 = 10 uF
  P1 = 10K Ohm (output level attenuator; software volume also available)


CONTROLS
--------

Rotary encoder:
  - Playback, single-tune SID: rotate = previous/next SID in current folder.
  - Playback, multi-tune SID: rotate = previous/next subtune (no wrap: moving
    past first/last subtune goes to previous/next SID).
  - Click detection outside browser uses a 450 ms multi-click window
    (single click is executed after the window expires).
  - Short click outside browser: open directory browser.
  - Double click outside browser: activate volume adjustment overlay; rotate to
    change output volume 0..100% (step 5); auto-closes after 1.2 s of inactivity.
  - Triple click outside browser: toggle VU meter screen (V1/V2/V3 only).
  - Long press 700 ms outside browser: toggle random mode RND.
  - Browser: rotate = navigate, press = enter folder/select SID/special entry.
    Special entries: [Resume], [Settings], [Volume], .. (parent).

Settings menu ([Settings] in directory):
  - Filter ON/OFF
  - Freq 2000..18000 Hz (step 500)
  - Sens 1 / 2 / 4 / 8 / 16
  - Back
  Rotate selects/changes value, press enters edit / confirms. Saved to SD.

Volume ([Volume] in directory or double click during playback):
  - 0..100% step 5, software output volume;
  - independent from SID register $D418 MASTER_VOLUME;
  - saved to SD when leaving the volume screen / overlay.

IR remote (upstream mapping):
  - PLAY: play/pause (hold: SID info)
  - PREV / NEXT: previous / next file
  - LOOP / SCAN: previous / next folder
  - 0: next subtune (hold: HELP)
  - 1 / 2: file -50 / +50
  - 3: random file in current folder
  - 4 / 5: folder -5 / +5
  - 6: random folder
  - 7: restart tune
  - 8: extend tune time by 3 minutes
  - 9: hold fast-forward


SD CARD AND SETTINGS
--------------------

Unpack the HVSC collection on the SD card. Default folder name is "C64Music"
(change HVSC in STM32SID_PLAYER_SDCARD_IR.ino if needed).
HVSC79 folder list is included in 01_HVSC.h (1883 folders).

Settings file is written in the SD root with a compilation timestamp:
  "STM32 SID PLAYER Settings <TIME> <DATE>.bin"
It stores: period, multiplier, last file/folder counters, full last SID path,
filter enabled, filter frequency, filter sensitivity, output volume.
Old 10-byte settings files remain compatible. Delete the file to force
autoconfig (note: first boot autoconfig can take ~15 seconds).


BUILD AND FLASH
---------------

Recommended: Arduino IDE or arduino-cli with STM32duino core
(STMicroelectronics:stm32, tested 2.12.0), SdFat (tested 2.3.0),
Adafruit GFX Library, Adafruit SSD1306, Adafruit BusIO (via Library Manager).

Optimization: Fastest (-O3) with LTO.

arduino-cli commands:

  FQBN="STMicroelectronics:stm32:GenF4:pnum=BLACKPILL_F411CE,opt=o3lto"

  arduino-cli compile --fqbn "$FQBN" STM32SID_PLAYER_SDCARD_IR

  arduino-cli compile -u \
    --fqbn "STMicroelectronics:stm32:GenF4:pnum=BLACKPILL_F411CE,opt=o3lto,upload_method=OpenOCDSTLink" \
    STM32SID_PLAYER_SDCARD_IR

Upload via ST-Link V2 (SWD, OpenOCD). If OpenOCD reports a flash write
abort/lockup, simply retry the upload. See AGENTS.md for architecture details
and implementation notes.


NOTES AND LIMITATIONS
---------------------

- Only PSID V2 SIDs, no digis; emulator is not fast enough for samples.
- SID load address must be $0400 or greater.
- Max SID size limited by microcontroller RAM.
- Filter emulation is approximate ("SID-ish"), not cycle-exact reSID.
- 110 MHz is above STM32F411CE official spec (100 MHz); if instability occurs
  reduce PLLN/F_CPU and FLASH_LATENCY in 02_ram.ino / main sketch.
- Browser list holds up to 160 entries per directory.
- SID tune database: https://www.hvsc.c64.org/

Emulator code based on fake6502: http://rubbermallet.org/fake6502.c
Filter parts inspired by reSID.
Voice LED code from Nightfall Xad.

Original upstream demo videos and project details:
- https://github.com/Bakisha/STM32-SID-PLAYER
Fork demonstration video:
- https://www.youtube.com/watch?v=b2ATIwBYpg0

HAVE FUN :-)

PS: Special thanks to Branko for the help and for sharing his project, and to
Bakisha for the original STM32 SID player.
