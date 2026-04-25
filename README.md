# CYD MIDI Controller — vintage modules edition

A BLE MIDI sequencer and module configurator for classic multi-timbral sound
modules, running on the ESP32-2432S028R ("Cheap Yellow Display"). This build
is tailored for setups using the **WIDI Thru6 BT** Bluetooth-MIDI hub feeding
classic gear: **Roland MT-32**, **Roland SC-55mk2**, **Roland SC-88 Pro** and
**Yamaha MU2000ex**.

## Features

**Multi-channel sequencer** (`SEQ`)
- 8 tracks × 64 steps × 4 patterns (A/B/C/D)
- Per-track: MIDI channel, base note, velocity, gate, Bank MSB/LSB + Program
- Per-step velocity (long-press a step on the grid)
- Song mode — chain up to 16 patterns (A→B→A→C…)
- Swing, MIDI Clock out, per-track mute
- 4 pages × 16 steps in the UI, auto-scrolls during playback
- **NVS flash persistence** — patterns and track config survive reboot

**Module Config** (`MODS`)
- One-tap: GM On / GM2 On / GS Reset / XG On / MT-32 Reset
- "ALL INIT" — sends every reset in sequence with 60 ms spacing
- Patch picker for each of the four supported modules (curated list of useful
  patches with Bank MSB/LSB + PC values)
- Send patch to a chosen MIDI channel + test note
- Panic = All Notes Off + All Sound Off on every channel

**WiFi setup** (`WIFI`)
- Station mode — ESP32 connects to your existing WiFi
- Network scan, list selection, on-screen QWERTY keyboard for WPA passwords
- Credentials stored in NVS, auto-reconnect on boot
- Web server starts automatically once connected

**Web interface** — accessible after the ESP joins your WiFi
- Pattern editing, track parameter editing, song chain
- One-click SysEx resets (GS Reset, XG On, MT-32 Reset, etc.)
- Polling-based — works on any browser, no extra protocols required

**Other modes** (carried over from the original project)
- KEYS, ZEN, DROP, RNG, XY, ARP, GRID, CHORD, LFO

**Diagnostics**
- Boot dump: on every reset the firmware prints the reset reason, full NVS contents (WiFi credentials, sequencer config, all 8 tracks, pattern step counts) and the command list to both Serial and the web log
- **Status** tab in the web UI: live BLE/WiFi/sequencer/system snapshot
- **Log** tab: live ring-buffer of the last ~16 kB of all firmware output (Serial + boot dump + command echoes), polled every 1 s
- **Console** tab: type commands as if you were on the USB serial monitor, with grouped quick-action buttons (Info, Transport, SysEx, Templates, WiFi, System) that fill the input or send directly
- **Full configuration via CLI**: every setting accessible from touchscreen is also accessible from Serial (115200 baud) or from the Console tab. Type `help` for the complete reference. Examples:
  - `set bpm 128`, `set swing 12`, `set clock on`
  - `set track 1 name BASS`, `set track 1 channel 2`, `set track 1 program 38`
  - `set track 6 channel 10` (drum kit), `set track 6 mute on`
  - `step A 1 1 on 110`, `pattern clear B`, `pattern copy A to B`
  - `song set 1 A`, `song set 2 B`, `song reset`
  - `sysex gs`, `sysex all`, `cc 1 7 100` (volume), `pc 1 25`, `note 1 60 100 200`
  - `wifi scan`, `wifi connect`, `set wifi-ssid MyNet`, `set wifi-pass mypwd`, `set wifi-save`
  - `ble status`, `ble adv on/off`, `ble disconnect`, `ble unbond`, `ble restart`, `set ble-name MyMIDI`, `set ble-tx 6`
  - `ble scan`, `ble connect`, `ble central status`, `set ble-mode peripheral|central|both`, `set ble-target "WIDI Thru6 BT"` — choose direction of BLE connection
  - `modules`, `patches list sc88`, `patch sc88 5 ch 1`, `patch mu2000 12 track 3`
  - `mode seq`, `mode mods`, `mode wifi`, `mode menu` — switch the touch-screen view from CLI/web
  - `show config`, `show tracks`, `show pattern A`, `show song`
  - `clear seq`, `clear wifi`, `clear ble`, `clear config` (factory reset), `reboot`
  - `set display on|off` — turn the touchscreen on or off, persisted in NVS. With display OFF the device runs **headless**: BLE MIDI, sequencer playback, web UI and Serial CLI all keep working, only the screen and touch UI are dormant. Useful when the CYD is hidden inside a rack or you want to drive everything from the browser/serial.

## Hardware

- **CYD ESP32-2432S028R** — vanilla ESP32 + 320×240 ILI9341 + XPT2046 touch
- **WIDI Thru6 BT** — BLE central + 6× DIN5 Out hub
- DIN5 outputs → MIDI inputs of MT-32, SC-55mk2, SC-88 Pro, MU2000ex

The CYD acts as a BLE MIDI peripheral. The WIDI Thru6 BT auto-pairs as the
central and forwards every message to every DIN output, including SysEx.

## Dependencies

All libraries ship with Arduino Core for ESP32 or are standard:

- `TFT_eSPI` (Bodmer) — install via Library Manager
- `XPT2046_Touchscreen` (Paul Stoffregen) — install via Library Manager
- `BLEDevice`, `BLEServer`, `BLE2902` — bundled with ESP32 core
- `Preferences` — bundled with ESP32 core (used for NVS persistence)
- `WiFi`, `WebServer` — bundled with ESP32 core

A `User_Setup.h` configured for the CYD pinout is included.

## Installation

1. Install Arduino IDE and the ESP32 board package
2. Install `TFT_eSPI` and `XPT2046_Touchscreen` via Library Manager
3. Replace the stock `User_Setup.h` in the `TFT_eSPI` library folder with the
   one from this repo (or include it via `User_Setup_Select.h`)
4. Open `CYD-MIDI-Controller.ino`, select board **ESP32 Dev Module**
5. **IMPORTANT — set the following in Tools:**
   - **Flash Size:** 4MB (32Mb)
   - **Partition Scheme:** **Huge APP (3MB No OTA/1MB SPIFFS)** ← required, otherwise the sketch will not fit
   - **CPU Frequency:** 240MHz
   - **Flash Mode:** QIO, **Flash Frequency:** 80MHz
6. Upload to the CYD

The default partition scheme allocates only 1.3 MB to the program, which is
not enough for BLE + WiFi + WebServer + TFT (sketch size ≈ 1.8 MB).

## First boot — recommended workflow

1. Power on the CYD and the WIDI Thru6 BT, then your sound modules
2. Pairing happens automatically — the WIDI discovers "CYD MIDI" and connects
3. On the CYD tap **MODS** → **ALL INIT**
   - Sends GM On, GS Reset, XG On, MT-32 Reset with delays
4. In **MODS → PATCH PICKER** assign patches to channels:
   - e.g. SC-55 ch.1 → GrandPno, MT-32 ch.5 → Strings 1, MU2000 ch.10 → StdKit1
5. Open **SEQ → TRK** and configure the tracks:
   - Track 1: ch.1 (SC-55 piano), note C2, gate 200 ms
   - Track 6: ch.10 (drum kit), note C1 = kick
6. Back to the main grid → tap a step = on/off
7. Long-press a step → opens the velocity editor
8. Tap **PLAY** to start the sequencer

## Connecting to WiFi & using the web UI

1. On the CYD tap the **WIFI** icon
2. Tap **SCAN NETWORKS**, wait 3–5 seconds
3. Tap your network in the list
4. Open networks connect immediately. WPA networks open the on-screen keyboard
5. Enter the password (toggle lower/UPPER/symbols with the `ABC/abc/!#?` key
   bottom-left), then tap **CONNECT**
6. On success, credentials are saved to flash and the web server starts
   automatically. The IP address is shown on the WIFI screen and in the
   bottom status stripe of the main menu
7. Open `http://<IP>/` in any browser on the same network

On subsequent boots the ESP auto-reconnects to the saved network. Use **FORGET
NETWORK** on the WIFI screen to wipe the stored credentials.

## WiFi vs. BLE

The classic ESP32 shares a single 2.4 GHz radio between BLE and WiFi.
Concurrent operation works, but BLE MIDI latency rises from ~3 ms (BLE only)
to 10–20 ms (BLE + WiFi) and starts to jitter. For live performance:

- **While playing:** open **WIFI**, tap **DISCONNECT** (the web server stops
  automatically). Or never connect WiFi for a live set.
- **While editing:** **WIFI → RETRY** (reconnects to the saved network),
  edit in the browser, **SAVE**, then **DISCONNECT** before going live.

## Memory layout

- 4 patterns × 8 tracks × 64 steps × 1 byte = **2,048 bytes** of step data
- 8 tracks × ~20 bytes track config = **160 bytes**
- Song chain 16 × 1 byte = **16 bytes**
- Stored in NVS namespace `seq` on tap **SAVE** or automatically on exit-to-menu

## Web UI REST API

| Endpoint                              | Method | Purpose                                  |
|---------------------------------------|--------|------------------------------------------|
| `/api/state`                          | GET    | Full state as JSON                       |
| `/api/play`                           | POST   | Start/Stop the sequencer                 |
| `/api/step?p=&t=&s=`                  | POST   | Toggle step in pattern p, track t, step s |
| `/api/clear`                          | POST   | Clear the currently edited pattern       |
| `/api/save`                           | POST   | Save state to NVS                        |
| `/api/pattern?v=0..3`                 | POST   | Switch edited pattern                    |
| `/api/bpm?v=40..240`                  | POST   | Set BPM                                  |
| `/api/track?i=&...`                   | POST   | Update track parameters                  |
| `/api/song?i=&v=`                     | POST   | Edit song chain (`v=-1` clears slot)     |
| `/api/songmode?v=0\|1`                | POST   | Toggle live/song mode                    |
| `/api/panic`                          | POST   | All Notes Off on every channel           |
| `/api/sysex/{gm,gm2,gs,xg,mt32,all}`  | POST   | Send the corresponding SysEx             |
| `/api/sysinfo`                        | GET    | Full system snapshot (BLE, WiFi, sequencer, heap) |
| `/api/log`                            | GET    | Live ring-buffer of firmware output      |
| `/api/cmd`                            | POST   | Run a serial command (body = command), returns its output |

## Source layout

```
CYD-MIDI-Controller.ino   — main setup/loop, menu, BLE init
common_definitions.h      — shared types, constants, externs
ui_elements.h             — touch handling, drawHeader, drawRoundButton
midi_utils.h              — sendNoteOn/Off/CC/PC, sendSysEx with BLE chunking
module_presets.h          — patch databases for the four supported modules
sequencer_mode.h          — multi-track sequencer + NVS persistence
module_config_mode.h      — SysEx resets + patch picker
wifi_setup_mode.h         — WiFi scan, network selection, on-screen keyboard
web_interface.h           — HTTP server (runs once WiFi is connected)
diagnostics.h             — boot dump, status/help/config printers, serial CLI parser, /api/sysinfo, /api/log, /api/cmd
keyboard_mode.h           — piano keyboard mode
arpeggiator_mode.h        — arpeggiator
auto_chord_mode.h         — auto-chord
grid_piano_mode.h         — grid piano
xy_pad_mode.h             — XY pad
lfo_mode.h                — LFO
random_generator_mode.h   — random note generator
bouncing_ball_mode.h      — bouncing ball
physics_drop_mode.h       — physics drop
```

## SysEx messages sent over BLE MIDI

Multi-packet SysEx is built per the BLE MIDI 1.0 specification — header byte
with timestamp high bits in every packet, timestamp low byte before `F0` at
the start and before `F7` at the end.

Built-in preset messages:

```
GM On:        F0 7E 7F 09 01 F7
GM2 On:       F0 7E 7F 09 03 F7
GS Reset:     F0 41 10 42 12 40 00 7F 00 41 F7
XG System On: F0 43 10 4C 00 00 7E 00 F7
MT-32 Reset:  F0 41 10 16 12 7F 00 00 01 01 F7
```

## Known limitations / TODO

- Per-step pitch is currently fixed (each track plays its `baseNote`). For a
  fully melodic sequencer add a per-step note offset.
- No MIDI Clock IN (the CYD is a BLE peripheral; receiving tempo from the
  host would require listening to notify-back characteristics — possible but
  not implemented).
- Web UI uses 1.5 s polling rather than WebSockets — fine for editing.
- Patch databases are intentionally short — extend in `module_presets.h`.

## License

See `LICENSE.md`.

## Three interfaces, one source of truth

Every parameter — track config, BPM, swing, MIDI clock, song chain, pattern
steps, BLE name and TX power, WiFi credentials — has a single underlying
variable. Touchscreen, Serial CLI and Web UI all read and mutate that same
state. When you change something on one interface, the others see it:

- **CLI / Web → Touchscreen**: the main loop watches a `uiDirty` flag and
  redraws whichever screen is currently visible whenever a CLI command or
  HTTP request mutates state. So if you type `set bpm 140` over Serial
  while looking at the SEQ screen, the BPM number on the display updates
  within ~10 ms.
- **Touchscreen → CLI / Web**: the web UI polls `/api/state` every 1.5 s
  and `/api/sysinfo` on demand, so anything you do on the touchscreen
  (toggle a step, change a track parameter, play/stop) appears in the
  browser within two seconds. The Serial CLI doesn't push notifications,
  but `status`, `show config` and `show tracks` always reflect the
  current state.
- **CLI ↔ Web**: the web Console tab sends `/api/cmd` which calls the
  exact same `processCommand()` parser the Serial CLI uses, so every
  command works identically in both. The Log tab shows the same
  `dualPrint` ring buffer that's mirrored to Serial.

You can switch the touchscreen view from CLI/Web at any time with
`mode <view>` (e.g. `mode seq`, `mode wifi`, `mode menu`).
