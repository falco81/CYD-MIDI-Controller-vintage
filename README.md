# CYD MIDI Controller — vintage modules edition

BLE MIDI sekvencer a konfigurátor pro klasické vícekanálové zvukové moduly,
běžící na ESP32-2432S028R („Cheap Yellow Display"). Tato verze je přepracována
pro setup s **WIDI Thru6 BT** a moduly **Roland MT-32**, **Roland SC-55mk2**,
**Roland SC-88 Pro** a **Yamaha MU2000ex**.

## Co projekt umí

**Multi-kanálový sekvencer** (`SEQ`)
- 8 stop × 64 kroků × 4 patterny (A/B/C/D)
- Per-stopa: MIDI kanál, základní nota, velocity, gate, Bank MSB/LSB + Program
- Per-step: vlastní velocity (long-press na step)
- Song mode — řetězec až 16 patternů (A→B→A→C…)
- Swing, MIDI Clock out, mute per stopa
- 4 stránky × 16 kroků v UI, automatický scroll při přehrávání
- **Persistence v NVS flashi** — patterny i konfigurace stopy přežijí restart

**Module Config** (`MODS`)
- Jedním tlačítkem: GM On / GM2 On / GS Reset / XG On / MT-32 Reset
- "ALL INIT" — pošle všechny resety v sekvenci s rozestupem 60 ms
- Patch picker pro každý ze čtyř modulů (předdefinovaný seznam použitelných patchů)
- Posílání patche na zvolený MIDI kanál + test note
- Panic = All Notes Off + All Sound Off na všech 16 kanálech

**Web interface** — přístupné po připojení ESP32 k tvé domácí WiFi
- ESP funguje jako WiFi klient (STA mode), připojí se k existující síti
- Setup obrazovka **WIFI** v menu: SCAN sítí, výběr ze seznamu, on-screen klávesnice pro heslo
- Credentials se uloží do NVS – po restartu se ESP automaticky připojí
- Web server běží na získané IP (zobrazené v menu i ve WIFI obrazovce)
- Editace patternů, stop, song chainu, posílání SysEx resetů z prohlížeče

**Ostatní mody** (zachované z původního projektu)
- KEYS, ZEN, DROP, RNG, XY, ARP, GRID, CHORD, LFO

## Hardware

- **CYD ESP32-2432S028R** — klasický ESP32 + 320×240 ILI9341 + XPT2046 touch
- **WIDI Thru6 BT** jako BLE central + 6× DIN5 Out hub
- DIN5 výstupy → vstupy modulů MT-32, SC-55mk2, SC-88 Pro, MU2000ex

CYD se chová jako BLE MIDI peripheral. WIDI Thru6 BT se k němu sám připojí
jako central a všechny zprávy přepošle na svoje DIN výstupy včetně SysEx.

## Závislosti

Knihovny jsou všechny v Arduino Core for ESP32 nebo standardní:

- `TFT_eSPI` (Bodmer) — instalovat přes Library Manager
- `XPT2046_Touchscreen` (Paul Stoffregen) — instalovat přes Library Manager
- `BLEDevice`, `BLEServer`, `BLE2902` — součástí ESP32 core
- `Preferences` — součástí ESP32 core (NVS persistence)
- `WiFi`, `WebServer` — součástí ESP32 core (web UI)

Přiloženy jsou `User_Setup.h` pro `TFT_eSPI` (CYD pinout) a `library.properties` schémata
nejsou nutná — vše se kompiluje jako běžný .ino.

## Instalace

1. Nainstaluj Arduino IDE + ESP32 board package
2. Instaluj knihovny `TFT_eSPI` a `XPT2046_Touchscreen` přes Library Manager
3. Nahraď v `TFT_eSPI` knihovně její `User_Setup.h` souborem v tomhle repu
4. Otevři `CYD-MIDI-Controller.ino`, vyber board **ESP32 Dev Module**
5. **DŮLEŽITÉ — nastav v Tools tato:**
   - **Flash Size:** 4MB (32Mb)
   - **Partition Scheme:** **Huge APP (3MB No OTA/1MB SPIFFS)** ← bez tohohle se sketch nevejde
   - **CPU Frequency:** 240MHz
   - **Flash Mode:** QIO, **Flash Frequency:** 80MHz
6. Nahraj na CYD

Default partition scheme dává programu jen 1,3 MB, což je pro BLE + WiFi + WebServer + TFT málo (sketch má cca 1,8 MB).

## První zapnutí — doporučený postup

1. Zapni CYD a WIDI Thru6 BT, zapni moduly
2. Spárování proběhne automaticky — WIDI najde "CYD MIDI" a připojí se
3. Na CYD vyber **MODS** → tap **ALL INIT**
   - Pošle GM On, GS Reset, XG On, MT-32 Reset s rozestupy
4. V **MODS → PATCH PICKER** přiřaď patches na zvolené kanály
   - např. SC-55 ch.1 → GrandPno, MT-32 ch.5 → Strings 1, MU2000 ch.10 → StdKit1
5. Vstup do **SEQ**, otevři **TRK**, nastav stopy:
   - Track 1: kanál 1 (SC-55 piano), nota C2, gate 200 ms
   - Track 6: kanál 10 (drumkit), nota C1 = kick
6. Návrat na hlavní obrazovku → step gridu → tap na step = on/off
7. Long-press na step → editor velocity
8. Tap na **PLAY**, sekvencer poběží

## Připojení k WiFi a první použití webu

1. V menu CYD tapni ikonu **WIFI**
2. Tapni **SCAN NETWORKS**, počkej 3–5 sekund
3. V seznamu tapni svoji síť
4. Pokud je síť otevřená, připojí se okamžitě. Pokud je WPA, zobrazí se on-screen klávesnice
5. Vyťukej heslo (přepínání lower/UPPER/symbols tlačítkem `ABC/abc/!#?` vlevo dole), tapni **CONNECT**
6. Po úspěšném připojení se credentials uloží do flashe a web server se automaticky spustí
7. IP adresa se zobrazí v WIFI obrazovce i ve status stripe v hlavním menu
8. Otevři `http://<IP>/` v prohlížeči na zařízení připojeném ke stejné síti

Při dalším bootu se ESP automaticky připojí k uložené síti. Pokud chceš síť zapomenout, na WIFI obrazovce tapni **FORGET NETWORK**.

## Práce s WiFi a BLE

ESP32 sdílí jedno 2,4 GHz rádio mezi BLE a WiFi. Souběh je možný, ale BLE MIDI
latence stoupá z cca 3 ms (jen BLE) na 10–20 ms (BLE + WiFi). Pro live hraní:

- **Při hraní:** v menu jdi do **WIFI**, tapni **DISCONNECT** (web server se sám zastaví) — nebo vůbec WiFi nepřipojuj
- **Při editaci/přípravě:** WIFI → RETRY (znovu se připojí k uložené síti) → uprav v prohlížeči → SAVE → DISCONNECT před live setem

## Mapování dat v paměti

- 4 patterny × 8 stop × 64 kroků × 1 byte = **2 048 bajtů** per-step dat
- 8 stop × ~20 bajtů track config = **160 bajtů**
- Song chain 16 × 1 byte = **16 bajtů**
- Vše uloženo v NVS namespace `seq` při tap **SAVE** nebo automaticky při exit zpět do menu

## REST API webu

| Endpoint                 | Method | Popis                              |
|--------------------------|--------|------------------------------------|
| `/api/state`             | GET    | Vrátí JSON kompletního stavu       |
| `/api/play`              | POST   | Start/Stop sekvenceru              |
| `/api/step?p=&t=&s=`     | POST   | Toggle step v patternu p, stopě t, kroku s |
| `/api/clear`             | POST   | Vymaže aktuální editovaný pattern  |
| `/api/save`              | POST   | Uloží do NVS                       |
| `/api/pattern?v=0..3`    | POST   | Přepne editovaný pattern           |
| `/api/bpm?v=40..240`     | POST   | Nastaví BPM                        |
| `/api/track?i=&...`      | POST   | Upraví parametry stopy             |
| `/api/song?i=&v=`        | POST   | Editace song chainu (v=-1 vymaže slot) |
| `/api/songmode?v=0\|1`   | POST   | Přepne live/song mode              |
| `/api/panic`             | POST   | All Notes Off na všech kanálech    |
| `/api/sysex/{gm,gm2,gs,xg,mt32,all}` | POST | Pošle příslušný SysEx        |

## Strukturu kódu

```
CYD-MIDI-Controller.ino   — hlavní setup/loop, menu, BLE init
common_definitions.h      — typy, konstanty, externs
ui_elements.h             — touch handling, drawHeader, drawRoundButton
midi_utils.h              — sendNoteOn/Off/CC/PC, sendSysEx s BLE chunkováním
module_presets.h          — databáze patches pro 4 moduly
sequencer_mode.h          — multi-track sekvencer + NVS
module_config_mode.h      — SysEx resety + patch picker
wifi_setup_mode.h         — WiFi sken, výběr sítě, on-screen klávesnice, NVS
web_interface.h           — HTTP server (běží po připojení k WiFi)
keyboard_mode.h           — klavírní mode
arpeggiator_mode.h        — arpeggio
auto_chord_mode.h         — akordy
grid_piano_mode.h         — grid piano
xy_pad_mode.h             — XY pad
lfo_mode.h                — LFO
random_generator_mode.h   — random gen
bouncing_ball_mode.h      — bouncing ball
physics_drop_mode.h       — drop physics
```

## SysEx zprávy odesílané po BLE MIDI

Multi-paket SysEx je řešen podle BLE MIDI 1.0 specifikace — header byte
s timestamp high bity před každým paketem, timestamp low byte před `F0` na začátku
a před `F7` na konci.

Použité přednastavené zprávy:

```
GM On:        F0 7E 7F 09 01 F7
GM2 On:       F0 7E 7F 09 03 F7
GS Reset:     F0 41 10 42 12 40 00 7F 00 41 F7
XG System On: F0 43 10 4C 00 00 7E 00 F7
MT-32 Reset:  F0 41 10 16 12 7F 00 00 01 01 F7
```

## Známá omezení / TODO

- Nota per krok je dnes pouze pevná (`baseNote` per stopa) — pro melodický
  sekvencer je třeba doplnit per-step pitch
- Nejde MIDI Clock IN (CYD je BLE peripheral; tempo přijímat by vyžadovalo
  čtení z charakteristik při notify zpět, lze doplnit)
- Web UI nemá WebSocket, jen polling 1× za 1,5 s — pro live editing OK
- Patch databáze je úmyslně zkrácená; doplň si oblíbené patches v `module_presets.h`

## Licence

Viz `LICENSE`.
