#ifndef COMMON_DEFINITIONS_H
#define COMMON_DEFINITIONS_H

#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include <BLEDevice.h>

// Color scheme
#define THEME_BG         0x0841
#define THEME_SURFACE    0x2945
#define THEME_PRIMARY    0x06FF
#define THEME_SECONDARY  0xFD20
#define THEME_ACCENT     0x07FF
#define THEME_SUCCESS    0x07E0
#define THEME_WARNING    0xFFE0
#define THEME_ERROR      0xF800
#define THEME_TEXT       0xFFFF
#define THEME_TEXT_DIM   0x8410

// BLE MIDI UUIDs
#define SERVICE_UUID        "03b80e5a-ede8-4b33-a751-6ce34ec4c700"
#define CHARACTERISTIC_UUID "7772e5db-3868-4112-a1a9-f2669d106bf3"

// BLE MIDI payload chunk size for SysEx (MTU 23 - 3 byte ATT overhead = 20)
#define BLE_MIDI_PAYLOAD_MAX 20

// Sequencer dimensions
#define SEQ_TRACKS   8
#define SEQ_STEPS    64
#define SEQ_PAGES    4
#define SEQ_PER_PAGE 16
#define SEQ_PATTERNS 4

// Long-press threshold (ms)
#define LONG_PRESS_MS 500

// Touch handling
struct TouchState {
  bool wasPressed = false;
  bool isPressed = false;
  bool justPressed = false;
  bool justReleased = false;
  unsigned long pressStartTime = 0;
  bool longPressFired = false;
  int x = 0, y = 0;
  int pressStartX = 0, pressStartY = 0;
};

// App modes
enum AppMode {
  MENU,
  KEYBOARD,
  SEQUENCER,
  BOUNCING_BALL,
  PHYSICS_DROP,
  RANDOM_GENERATOR,
  XY_PAD,
  ARPEGGIATOR,
  GRID_PIANO,
  AUTO_CHORD,
  LFO,
  MODULE_CONFIG,
  WIFI_CONFIG
};

// Music theory
struct Scale {
  String name;
  int intervals[12];
  int numNotes;
};

// Sequencer track config (per-track)
struct SeqTrack {
  char name[9];
  uint8_t channel;     // 0..15 (UI shows 1..16)
  uint8_t baseNote;    // MIDI note number when step active
  uint8_t velocity;    // default velocity
  uint16_t gateMs;     // note length
  uint8_t bankMSB;     // 0..127, 0xFF = skip
  uint8_t bankLSB;     // 0..127, 0xFF = skip
  uint8_t program;     // 0..127, 0xFF = skip
  bool muted;
};

// Per-step data: bit 7 = on, bits 0..6 = velocity
typedef uint8_t SeqStepCell;

// Global scale definitions
extern Scale scales[];
extern const int NUM_SCALES;

// Global objects (defined in main file)
extern TFT_eSPI tft;
extern XPT2046_Touchscreen ts;
extern BLECharacteristic *pCharacteristic;
extern BLEServer        *pBleServer;
extern BLEAdvertising   *pBleAdvertising;
extern bool deviceConnected;
extern uint16_t bleMtu;
extern String   bleDeviceName;
extern int      bleTxPower;
extern bool     bleAdvActive;
extern TouchState touch;
extern AppMode currentMode;

// UI sync: when something off-screen (CLI/HTML) changes state shown on touch
// screen, set this flag so the main loop redraws the current mode.
extern volatile bool uiDirty;

// Display power: when false, backlight is off and all draw* functions
// short-circuit. The device still works as a headless BLE/CLI/web sequencer.
// Persisted in NVS namespace "disp".
extern bool displayEnabled;

void exitToMenu();

#endif
