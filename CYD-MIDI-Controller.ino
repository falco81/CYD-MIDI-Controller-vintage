/*******************************************************************
 CYD MIDI Controller - main launcher
 ESP32-2432S028R "Cheap Yellow Display"

 Multi-track BLE MIDI sequencer + module configurator + web UI.
 Targets a WIDI Thru6 BT receiving from BLE and routing to:
   - Roland MT-32       (LA synthesis)
   - Roland SC-55mk2    (GS / GM)
   - Roland SC-88 Pro   (GS / GM)
   - Yamaha MU2000ex    (XG / GM)

 *******************************************************************/

#include <SPI.h>
#include <XPT2046_Touchscreen.h>
#include <TFT_eSPI.h>
// NimBLE-Arduino: lighter, faster, no Bluedroid memory leaks. Required
// library: install "NimBLE-Arduino" by h2zero from Library Manager
// (version 1.4.3 or later recommended for ESP32 Arduino core 3.x).
#include <NimBLEDevice.h>

#include "common_definitions.h"

// Mode files
#include "keyboard_mode.h"
#include "sequencer_mode.h"
#include "bouncing_ball_mode.h"
#include "physics_drop_mode.h"
#include "random_generator_mode.h"
#include "xy_pad_mode.h"
#include "arpeggiator_mode.h"
#include "grid_piano_mode.h"
#include "auto_chord_mode.h"
#include "lfo_mode.h"
#include "module_config_mode.h"
#include "ui_elements.h"
#include "midi_utils.h"
#include "ble_central.h"

// WiFi setup + Web UI (require sequencer_mode.h types)
#include "web_interface.h"
#include "wifi_setup_mode.h"

// Diagnostics: dualPrint / status / help / serial CLI / web /api/log + /api/cmd
#include "diagnostics.h"

// Hardware setup
#define XPT2046_IRQ  36
#define XPT2046_MOSI 32
#define XPT2046_MISO 39
#define XPT2046_CLK  25
#define XPT2046_CS   33

// Global objects
SPIClass mySpi = SPIClass(VSPI);
XPT2046_Touchscreen ts(XPT2046_CS, XPT2046_IRQ);
TFT_eSPI tft = TFT_eSPI();

// BLE MIDI globals (NimBLE)
NimBLECharacteristic *pCharacteristic;
NimBLEServer         *pBleServer = nullptr;
NimBLEAdvertising    *pBleAdvertising = nullptr;
bool deviceConnected = false;
uint16_t bleMtu = 23;        // negotiated later
String bleDeviceName = "CYD MIDI";
int    bleTxPower    = 9;    // dBm, ESP_PWR_LVL_P9 default; range -12..+9
bool   bleAdvActive  = false;

// Touch state
TouchState touch;

// App state
AppMode currentMode = MENU;

// UI dirty flag - when CLI/HTML mutate state shown on touch screen,
// they set this to true so the main loop redraws.
volatile bool uiDirty = false;

// Display backlight state (NVS namespace "disp")
bool displayEnabled = true;

// Helper to physically power the backlight on or off
inline void setBacklight(bool on) {
  digitalWrite(21, on ? HIGH : LOW);
}

// Forward decls
void drawMenu();
void enterMode(AppMode mode);
void handleMenuTouch();

// ----------------------- App icon catalogue ---------------------------------
struct AppIcon {
  String name;
  String symbol;
  uint16_t color;
  AppMode mode;
};

#define MAX_APPS 12
AppIcon apps[] = {
  {"SEQ",   "BT", 0xFD00, SEQUENCER},
  {"MODS",  "M",  0xFFE0, MODULE_CONFIG},
  {"WIFI",  "W",  0x06FF, WIFI_CONFIG},
  {"KEYS",  "K",  0xF800, KEYBOARD},
  {"ZEN",   "O",  0xFFE0, BOUNCING_BALL},
  {"DROP",  "v",  0x07E0, PHYSICS_DROP},
  {"RNG",   "?",  0x001F, RANDOM_GENERATOR},
  {"XY",    "+",  0x781F, XY_PAD},
  {"ARP",   "/",  0xF81F, ARPEGGIATOR},
  {"GRID",  "#",  0x07FF, GRID_PIANO},
  {"CHORD", "C",  0xFBE0, AUTO_CHORD},
  {"LFO",   "~",  0xAFE5, LFO}
};
int numApps = 12;

// ----------------------- BLE callbacks (NimBLE) -----------------------------
class MIDIServerCallbacks: public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo) override {
    deviceConnected = true;
    if (currentMode == MENU) drawMenu();
  }
  void onDisconnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo, int reason) override {
    deviceConnected = false;
    if (currentMode == MENU) drawMenu();
    NimBLEDevice::startAdvertising();
  }
  void onMTUChange(uint16_t MTU, NimBLEConnInfo& connInfo) override {
    bleMtu = MTU;
  }
};

// ----------------------- setup ----------------------------------------------
void setup() {
  Serial.begin(115200);
  // Increase Serial TX buffer (default 256 B). BT scan callbacks on core 0
  // can produce ~50 Serial.printf lines in quick succession during a scan;
  // a small TX buffer would block the BT host task while waiting for the
  // UART, which in turn blocks WiFi packet processing on the same core.
  Serial.setTxBufferSize(2048);

  // Touch
  mySpi.begin(XPT2046_CLK, XPT2046_MISO, XPT2046_MOSI, XPT2046_CS);
  ts.begin(mySpi);
  ts.setRotation(1);

  // Display
  tft.init();
  tft.setRotation(1);
  pinMode(21, OUTPUT);

  // Load display power state from NVS (default: ON)
  {
    Preferences p;
    if (p.begin("disp", true)) {
      displayEnabled = p.getBool("on", true);
      p.end();
    }
  }
  setBacklight(displayEnabled);
  if (!displayEnabled) {
    tft.fillScreen(TFT_BLACK);  // make sure framebuffer is dark
  }

  // BLE MIDI
  // Load BLE config from NVS (falls back to defaults if missing)
  {
    Preferences p;
    if (p.begin("ble", true)) {
      bleDeviceName = p.getString("name", "CYD MIDI");
      bleTxPower    = p.getInt("txpwr", 9);
      p.end();
    }
  }
  if (bleDeviceName.length() == 0) bleDeviceName = "CYD MIDI";
  if (bleTxPower < -12 || bleTxPower > 9) bleTxPower = 9;

  dualPrint.printf("[BLE] Initializing NimBLE as '%s' (TX %d dBm)...\n",
                   bleDeviceName.c_str(), bleTxPower);
  NimBLEDevice::init(bleDeviceName.c_str());

  // NimBLE TX power: takes int8_t in dBm directly (range -12..+9 valid for ESP32)
  // Sets power for all roles (advertising, scan, connection) in one call.
  NimBLEDevice::setPower(bleTxPower);

  // NimBLE: increase MTU upfront to allow larger MIDI/SysEx packets
  NimBLEDevice::setMTU(517);

  pBleServer = NimBLEDevice::createServer();
  pBleServer->setCallbacks(new MIDIServerCallbacks());

  NimBLEService *service = pBleServer->createService(SERVICE_UUID);
  pCharacteristic = service->createCharacteristic(
    CHARACTERISTIC_UUID,
    NIMBLE_PROPERTY::READ |
    NIMBLE_PROPERTY::WRITE |
    NIMBLE_PROPERTY::WRITE_NR |
    NIMBLE_PROPERTY::NOTIFY);
  // NimBLE auto-creates 0x2902 CCCD descriptor for NOTIFY characteristics,
  // no need to add BLE2902 manually like we did with Bluedroid.
  service->start();

  pBleAdvertising = NimBLEDevice::getAdvertising();
  pBleAdvertising->addServiceUUID(service->getUUID());
  pBleAdvertising->setName(bleDeviceName.c_str());
  // Min/max advertising interval in 0.625 ms units. 0x20 (~20 ms) min,
  // 0x40 (~40 ms) max. Faster advertising = quicker discovery, more power.
  pBleAdvertising->setMinInterval(0x20);
  pBleAdvertising->setMaxInterval(0x40);
  pBleAdvertising->enableScanResponse(true);
  pBleAdvertising->start();
  bleAdvActive = true;
  dualPrint.printf("[BLE] Advertising as '%s'\n", bleDeviceName.c_str());

  // Load BLE central mode config (peripheral / central / both)
  bleCentralLoadConfig();
  dualPrint.printf("[BLEC] Mode: %s\n", bleModeName());

  // Initialize all modes
  initializeKeyboardMode();
  initializeSequencerMode();        // restores patterns from NVS
  initializeBouncingBallMode();
  initializePhysicsDropMode();
  initializeRandomGeneratorMode();
  initializeXYPadMode();
  initializeArpeggiatorMode();
  initializeGridPianoMode();
  initializeAutoChordMode();
  initializeLFOMode();
  initializeModuleConfigMode();
  initializeWifiSetupMode();

  // Auto-connect WiFi if credentials saved (non-blocking)
  wifiTryAutoConnect();

  if (displayEnabled) drawMenu();

  // Full boot dump - reset reason, NVS contents, all tracks, help, etc.
  // Mirrors the boot output to both Serial and the web Log tab.
  diagBootDump();
  if (!displayEnabled) {
    dualPrint.println(F("[INFO] Display is OFF (set display on  to enable)."));
  }
}

// ----------------------- main loop ------------------------------------------
//
// Important: NO delay() in the main loop. We need webServer.handleClient() to
// be called as many times per second as possible so HTTP requests don't sit
// in TCP buffers. delay() blocks the loop entirely; even delay(10) means at
// most 100 webServer polls per second, which is too slow for browser fetch
// timeouts when a click triggers a sequencer redraw (~50ms) or sysex blast.
// FreeRTOS scheduling is handled implicitly by yield() and by any blocking
// I/O calls inside the modes themselves.
void loop() {
  // PRIORITY 1: pump sequencer engine FIRST, before any potentially-blocking
  // operation (web request handling, BLE polling). This minimizes timing
  // drift caused by long main loop iterations.
  if (sequencerPlaying) {
    if (seqPlaybackMode == SEQ_MODE_MIDI_PLAYER) midiPlayerLoop();
    else handleSequencerMode();
  }

  // Heap watchdog: if free heap drops below safe threshold, reboot cleanly
  // Heap watchdog: reboot if free heap drops below safety threshold. ESP32
  // BSS+stacks already eat most of the 320 KB SRAM, leaving ~30 KB heap at
  // boot. BLE GATT connection adds ~5-8 KB; if we drop below 5 KB, even a
  // small malloc may fail and crash unpredictably mid-operation.
  // WiFi watchdog: also catches the case where TCP stack got stuck during
  // a long blocking BLE call - we restart the web server if it's not
  // responding to clients.
  static uint32_t lastHeapCheck = 0;
  if (millis() - lastHeapCheck > 5000) {
    lastHeapCheck = millis();
    uint32_t h = ESP.getFreeHeap();
    if (h < 5000) {
      Serial.printf("[FATAL] Heap critically low (%u B). Rebooting cleanly.\n", h);
      delay(100);
      ESP.restart();
    }
    // WiFi sanity: reconnect if dropped (passive watchdog backup to driver auto-reconnect)
    if (WiFi.status() != WL_CONNECTED) {
      static uint32_t wifiDownSince = 0;
      if (wifiDownSince == 0) wifiDownSince = millis();
      else if (millis() - wifiDownSince > 30000) {
        Serial.println(F("[WIFI] Down for 30s, forcing reconnect..."));
        WiFi.disconnect();
        delay(100);
        WiFi.reconnect();
        wifiDownSince = millis();
      }
    }
  }

  updateTouch();

  // Re-pump sequencer between potentially-blocking operations
  if (sequencerPlaying) {
    if (seqPlaybackMode == SEQ_MODE_MIDI_PLAYER) midiPlayerLoop();
    else handleSequencerMode();
  }

  webLoop();

  // Re-pump again - webLoop may have processed a long request
  if (sequencerPlaying) {
    if (seqPlaybackMode == SEQ_MODE_MIDI_PLAYER) midiPlayerLoop();
    else handleSequencerMode();
  }

  diagSerialPoll();
  diagWifiAutoWebHook();
  bleCentralPoll();

  // Re-pump after BLE poll
  if (sequencerPlaying) {
    if (seqPlaybackMode == SEQ_MODE_MIDI_PLAYER) midiPlayerLoop();
    else handleSequencerMode();
  }

  // Headless mode: BLE/web/CLI/sequencer keep running, but no touch UI
  if (!displayEnabled) {
    uiDirty = false;
    webLoop();
    if (sequencerPlaying) {
      if (seqPlaybackMode == SEQ_MODE_MIDI_PLAYER) midiPlayerLoop();
      else handleSequencerMode();
      delay(1);
    } else {
      delay(2);
    }
    return;
  }

  // External (CLI/HTML) mutated state shown on screen -> redraw current mode
  if (uiDirty) {
    uiDirty = false;
    switch (currentMode) {
      case MENU:             drawMenu();                break;
      case SEQUENCER:        drawSequencerMode();       break;
      case MODULE_CONFIG:    drawModuleConfigMode();    break;
      case WIFI_CONFIG:      drawWifiSetupMode();       break;
      default: break;
    }
    webLoop();
  }

  switch (currentMode) {
    case MENU:
      if (touch.justPressed) handleMenuTouch();
      break;
    case KEYBOARD:         handleKeyboardMode();        break;
    case SEQUENCER:                                     break;  // engine ticked above
    case BOUNCING_BALL:    handleBouncingBallMode();    break;
    case PHYSICS_DROP:     handlePhysicsDropMode();     break;
    case RANDOM_GENERATOR: handleRandomGeneratorMode(); break;
    case XY_PAD:           handleXYPadMode();           break;
    case ARPEGGIATOR:      handleArpeggiatorMode();     break;
    case GRID_PIANO:       handleGridPianoMode();       break;
    case AUTO_CHORD:       handleAutoChordMode();       break;
    case LFO:              handleLFOMode();             break;
    case MODULE_CONFIG:    handleModuleConfigMode();    break;
    case WIFI_CONFIG:      handleWifiSetupMode();       break;
  }

  webLoop();

  // Final sequencer pump before delay
  if (sequencerPlaying) {
    if (seqPlaybackMode == SEQ_MODE_MIDI_PLAYER) midiPlayerLoop();
    else handleSequencerMode();
    delay(1);   // tighter timing during playback
  } else {
    delay(2);
  }
}

// ----------------------- menu ------------------------------------------------
void drawMenu() {
  if (!displayEnabled) return;
  tft.fillScreen(THEME_BG);

  // Header
  tft.fillRect(0, 0, 320, 50, THEME_SURFACE);
  tft.drawFastHLine(0, 50, 320, THEME_PRIMARY);
  tft.setTextColor(THEME_PRIMARY, THEME_SURFACE);
  tft.drawCentreString("MIDI CONTROLLER", 160, 12, 4);
  tft.setTextColor(THEME_TEXT_DIM, THEME_SURFACE);
  tft.drawCentreString("Cheap Yellow Display", 160, 32, 2);

  // Version
  tft.setTextColor(THEME_TEXT_DIM, THEME_SURFACE);
  tft.drawString("v0.2", 280, 37, 1);

  // BLE status
  tft.setTextColor(deviceConnected ? THEME_SUCCESS : THEME_ERROR, THEME_SURFACE);
  tft.drawString(deviceConnected ? "BLE OK" : "BLE...", 8, 18, 2);

  // Icon grid - 5 per row, 32x32 icons (3 rows for 12 apps)
  int iconSize = 32;
  int spacing = 6;
  int cols = 5;
  int startX = (320 - (cols * iconSize + (cols - 1) * spacing)) / 2;
  int startY = 55;

  for (int i = 0; i < numApps; i++) {
    int col = i % cols;
    int row = i / cols;
    int x = startX + col * (iconSize + spacing);
    int y = startY + row * (iconSize + spacing + 13);

    uint16_t iconColor = apps[i].color;
    tft.fillRoundRect(x, y, iconSize, iconSize, 6, iconColor);
    tft.drawRoundRect(x, y, iconSize, iconSize, 6, THEME_TEXT);

    // Symbol in middle
    tft.setTextColor(THEME_BG, iconColor);
    tft.drawCentreString(apps[i].symbol, x + iconSize / 2, y + iconSize / 2 - 8, 2);

    // Name below
    tft.setTextColor(THEME_TEXT, THEME_BG);
    tft.drawCentreString(apps[i].name, x + iconSize / 2, y + iconSize + 2, 1);
  }

  // Bottom status stripe: WiFi state + IP if connected
  tft.fillRect(0, 215, 320, 25, THEME_SURFACE);
  tft.drawFastHLine(0, 215, 320, THEME_TEXT_DIM);
  if (WiFi.status() == WL_CONNECTED) {
    tft.setTextColor(THEME_SUCCESS, THEME_SURFACE);
    tft.drawString("WiFi:", 8, 222, 2);
    tft.setTextColor(THEME_TEXT, THEME_SURFACE);
    String s = WiFi.SSID();
    if (s.length() > 12) s = s.substring(0, 12);
    tft.drawString(s, 50, 222, 2);
    tft.setTextColor(THEME_PRIMARY, THEME_SURFACE);
    tft.drawString(WiFi.localIP().toString(), 150, 222, 2);
    if (webRunning) {
      tft.setTextColor(THEME_SUCCESS, THEME_SURFACE);
      tft.drawString("WEB", 285, 222, 2);
    }
  } else {
    tft.setTextColor(THEME_TEXT_DIM, THEME_SURFACE);
    tft.drawString("WiFi: disconnected (tap WIFI to setup)", 8, 222, 2);
  }
}

void handleMenuTouch() {
  int iconSize = 32;
  int spacing = 6;
  int cols = 5;
  int startX = (320 - (cols * iconSize + (cols - 1) * spacing)) / 2;
  int startY = 55;
  for (int i = 0; i < numApps; i++) {
    int col = i % cols;
    int row = i / cols;
    int x = startX + col * (iconSize + spacing);
    int y = startY + row * (iconSize + spacing + 13);
    if (isButtonPressed(x, y, iconSize, iconSize)) {
      enterMode(apps[i].mode);
      return;
    }
  }
}

void enterMode(AppMode mode) {
  currentMode = mode;
  switch (mode) {
    case KEYBOARD:         drawKeyboardMode();        break;
    case SEQUENCER:        drawSequencerMode();       break;
    case BOUNCING_BALL:    drawBouncingBallMode();    break;
    case PHYSICS_DROP:     drawPhysicsDropMode();     break;
    case RANDOM_GENERATOR: drawRandomGeneratorMode(); break;
    case XY_PAD:           drawXYPadMode();           break;
    case ARPEGGIATOR:      drawArpeggiatorMode();     break;
    case GRID_PIANO:       drawGridPianoMode();       break;
    case AUTO_CHORD:       drawAutoChordMode();       break;
    case LFO:              drawLFOMode();             break;
    case MODULE_CONFIG:    drawModuleConfigMode();    break;
    case WIFI_CONFIG:      drawWifiSetupMode();       break;
    default: break;
  }
}

void exitToMenu() {
  currentMode = MENU;
  stopAllModes();
  delay(20);
  drawMenu();
}
