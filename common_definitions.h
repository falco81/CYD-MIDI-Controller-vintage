#ifndef COMMON_DEFINITIONS_H
#define COMMON_DEFINITIONS_H

#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include <NimBLEDevice.h>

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

// MIDI standard per track (which device family the track targets)
// Used to send appropriate System ON / Reset SysEx before playback so the
// destination module switches to the right interpretation mode.
enum MidiStandard : uint8_t {
  MSTD_NONE = 0xFF,    // no automatic reset - use module's current state
  MSTD_GM   = 0,       // General MIDI Level 1
  MSTD_GM2  = 1,       // General MIDI Level 2
  MSTD_XG   = 2,       // Yamaha XG (MU2000ex etc.)
  MSTD_GS   = 3,       // Roland GS (SC-55, SC-88 Pro, SC-8850)
  MSTD_MT32 = 4        // Roland MT-32
};

// Init SysEx blob: arbitrary SysEx that gets sent before playback. Imported
// from MIDI files (extracted SysEx events before first note). Up to
// SEQ_MAX_SYSEX entries, each up to SEQ_SYSEX_MAX bytes (incl. F0..F7).
#define SEQ_MAX_SYSEX  16
#define SEQ_SYSEX_MAX  64
struct SeqInitSysEx {
  uint8_t channel;     // 0..15 target MIDI channel (informational; SysEx
                       // doesn't have channel - this is which slot it's for)
  uint8_t len;         // bytes valid in data, 0 = unused entry
  uint8_t data[SEQ_SYSEX_MAX];   // includes F0..F7
};

// =====================================================================
// MIDI Player engine - full timeline playback for imported MIDI files
// =====================================================================
// When user imports a MIDI file with "MIDI Player" mode selected, we
// preserve all MIDI events with their absolute tick positions. At play
// time, a scheduler dispatches each event at the precise moment based
// on elapsed time + tempo changes.
// =====================================================================

// Single MIDI event packed into 8 bytes
struct __attribute__((packed)) MidiTimelineEvent {
  uint32_t tick;       // absolute tick from song start
  uint8_t  status;     // status byte (0x80..0xEF), or 0xF0 for SysEx ref
  uint8_t  data1;      // for note: note number; for SysEx: blob index
  uint8_t  data2;      // for note-on: velocity; ignored for note-off (=0)
  uint8_t  flags;      // bit 0: 1 = SysEx event (data1 = blob index)
};

// Tempo change point
struct MidiTempoChange {
  uint32_t tick;
  uint32_t usecPerQuarter;
};

// Hard upper cap to prevent malloc requests larger than 80 KB even if
// heap had 100+ KB free (which is unrealistic in production).
// Real-world max is determined dynamically by midiCalculateMaxEvents()
// which subtracts a safety reserve from current free heap.
#define MIDI_MAX_EVENTS         10000  // hard ceiling = 80 KB
#define MIDI_MAX_TEMPO_CHANGES  64     // 512 B
#define MIDI_MAX_SYSEX_BLOBS    16     // already SEQ_MAX_SYSEX

// Sequencer can run in one of two playback modes:
//   STEP_GRID:   classic 8x64x4 step sequencer (manual editing, 16th-note quantized)
//   MIDI_PLAYER: timeline-based playback of imported .mid file (exact timing)
enum SeqPlaybackMode : uint8_t {
  SEQ_MODE_STEP_GRID  = 0,
  SEQ_MODE_MIDI_PLAYER = 1
};

// Global scale definitions
extern Scale scales[];
extern const int NUM_SCALES;

// Global objects (defined in main file)
extern TFT_eSPI tft;
extern XPT2046_Touchscreen ts;
extern NimBLECharacteristic *pCharacteristic;
extern NimBLEServer        *pBleServer;
extern NimBLEAdvertising   *pBleAdvertising;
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
