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
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEServer.h>
#include <BLE2902.h>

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

// BLE MIDI globals
BLECharacteristic *pCharacteristic;
BLEServer        *pBleServer = nullptr;
BLEAdvertising   *pBleAdvertising = nullptr;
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

// ----------------------- BLE callbacks --------------------------------------
class MIDIServerCallbacks: public BLEServerCallbacks {
  void onConnect(BLEServer* pServer) override {
    deviceConnected = true;
    if (currentMode == MENU) drawMenu();
  }
  void onDisconnect(BLEServer* pServer) override {
    deviceConnected = false;
    if (currentMode == MENU) drawMenu();
    BLEDevice::startAdvertising();
  }
};

// ----------------------- setup ----------------------------------------------
void setup() {
  Serial.begin(115200);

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

  dualPrint.printf("[BLE] Initializing as '%s' (TX %d dBm)...\n",
                   bleDeviceName.c_str(), bleTxPower);
  BLEDevice::init(bleDeviceName.c_str());

  // Set TX power (mapped to ESP_PWR_LVL_*)
  // -12 -> N12, -9 -> N9, -6 -> N6, -3 -> N3, 0 -> N0, +3 -> P3, +6 -> P6, +9 -> P9
  esp_power_level_t pwr = ESP_PWR_LVL_P9;
  if      (bleTxPower <= -12) pwr = ESP_PWR_LVL_N12;
  else if (bleTxPower <=  -9) pwr = ESP_PWR_LVL_N9;
  else if (bleTxPower <=  -6) pwr = ESP_PWR_LVL_N6;
  else if (bleTxPower <=  -3) pwr = ESP_PWR_LVL_N3;
  else if (bleTxPower <=   0) pwr = ESP_PWR_LVL_N0;
  else if (bleTxPower <=   3) pwr = ESP_PWR_LVL_P3;
  else if (bleTxPower <=   6) pwr = ESP_PWR_LVL_P6;
  else                         pwr = ESP_PWR_LVL_P9;
  BLEDevice::setPower(pwr, ESP_BLE_PWR_TYPE_DEFAULT);
  BLEDevice::setPower(pwr, ESP_BLE_PWR_TYPE_ADV);

  pBleServer = BLEDevice::createServer();
  pBleServer->setCallbacks(new MIDIServerCallbacks());

  BLEService *service = pBleServer->createService(BLEUUID(SERVICE_UUID));
  pCharacteristic = service->createCharacteristic(
    BLEUUID(CHARACTERISTIC_UUID),
    BLECharacteristic::PROPERTY_READ |
    BLECharacteristic::PROPERTY_WRITE |
    BLECharacteristic::PROPERTY_WRITE_NR |
    BLECharacteristic::PROPERTY_NOTIFY);
  pCharacteristic->addDescriptor(new BLE2902());
  service->start();

  pBleAdvertising = pBleServer->getAdvertising();
  pBleAdvertising->addServiceUUID(service->getUUID());
  BLEAdvertisementData adData;
  adData.setName(bleDeviceName.c_str());
  adData.setCompleteServices(BLEUUID(SERVICE_UUID));
  pBleAdvertising->setAdvertisementData(adData);
  pBleAdvertising->setScanResponse(true);
  pBleAdvertising->setMinPreferred(0x06);
  pBleAdvertising->setMaxPreferred(0x12);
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
  updateTouch();

  // Pump the web server multiple times per loop iteration to keep TCP
  // sockets healthy even when other code in the loop is slow.
  webLoop();

  diagSerialPoll();       // Serial console: type 'help' over USB
  diagWifiAutoWebHook();  // Auto-start/stop web server on WiFi state change
  bleCentralPoll();       // BLE central mode (scan/connect to remote BLE MIDI)

  webLoop();  // again - costs nothing if no client is pending

  // Headless mode: BLE/web/CLI/sequencer keep running, but no touch UI
  if (!displayEnabled) {
    if (currentMode == SEQUENCER) handleSequencerMode();
    uiDirty = false;
    webLoop();
    yield();    // let WiFi/BT tasks run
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
    webLoop();   // after big redraw, immediately drain pending requests
  }

  switch (currentMode) {
    case MENU:
      if (touch.justPressed) handleMenuTouch();
      break;
    case KEYBOARD:         handleKeyboardMode();        break;
    case SEQUENCER:        handleSequencerMode();       break;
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

  webLoop();   // final drain before next iteration
  yield();     // explicit yield - lets WiFi/BT tasks run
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
