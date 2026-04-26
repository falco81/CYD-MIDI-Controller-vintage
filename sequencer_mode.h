#ifndef SEQUENCER_MODE_H
#define SEQUENCER_MODE_H

#include "common_definitions.h"
#include "ui_elements.h"
#include "midi_utils.h"
#include "module_presets.h"
#include <Preferences.h>

// ---------------------------------------------------------------------------
//  CYD MIDI sequencer  -  8 tracks * 64 steps * 4 patterns
//
//  Screens:
//    SEQ_MAIN     - the step grid (one page = 16 steps; 4 pages = 64 steps)
//    SEQ_TRACK    - per-track config (channel, base note, velocity, gate, BANK/PC)
//    SEQ_PATTERN  - pattern picker / chain editor (song mode)
//    SEQ_STEP     - per-step editor (velocity / clear), reached by long-press
//
//  Per-step encoding (SeqStepCell, 1 byte):
//    bit 7    = step on
//    bits 0-6 = velocity (1..127). 0 means use track default.
// ---------------------------------------------------------------------------

enum SeqScreen {
  SEQ_MAIN,
  SEQ_TRACK,
  SEQ_PATTERN,
  SEQ_STEP
};

// Runtime state
SeqTrack    seqTracks[SEQ_TRACKS];
SeqStepCell seqPatterns[SEQ_PATTERNS][SEQ_TRACKS][SEQ_STEPS];
uint8_t     songChain[16];   // 0xFF = end of chain
uint8_t     songLen = 1;
bool        songMode = false;
uint8_t     songPos  = 0;

// Per-track MIDI standard (MidiStandard enum, 0xFF = none/no reset).
// When sequencer Play starts, for each track that has a standard set,
// the appropriate System ON / Reset SysEx is transmitted to the module.
uint8_t     seqTrackStandard[SEQ_TRACKS];
// Per-track initial CC values (0xFF = don't send).
uint8_t     seqTrackInitVolume[SEQ_TRACKS];   // CC#7
uint8_t     seqTrackInitPan[SEQ_TRACKS];      // CC#10
uint8_t     seqTrackInitReverb[SEQ_TRACKS];   // CC#91
uint8_t     seqTrackInitChorus[SEQ_TRACKS];   // CC#93
// Init SysEx blobs imported from MIDI files
SeqInitSysEx seqSysExInit[SEQ_MAX_SYSEX];

// ============================================================================
// MIDI Player Timeline Engine
// ============================================================================
// In addition to the step-grid sequencer, the firmware can also play full
// imported MIDI files with sample-accurate timing - including note-off
// events (so notes have proper durations), tempo changes, polyphony per
// channel, all CCs, pitch bend, program changes during playback, etc.
//
// Mode toggle:
//   SEQ_MODE_STEP_GRID:   classic 8x64x4 step sequencer (manual editing)
//   SEQ_MODE_MIDI_PLAYER: timeline-based playback of imported .mid file
//
// When user imports a MIDI file, both representations are populated:
//   - Step grid gets a quantized 16th-note approximation (for visual UI)
//   - Timeline gets the full event list with exact ticks (for playback)
// User chooses which one drives playback via mode toggle in UI.
// ============================================================================
SeqPlaybackMode seqPlaybackMode = SEQ_MODE_STEP_GRID;

// Timeline storage - dynamically allocated when first MIDI file is imported.
// Pointer is nullptr if no MIDI loaded yet.
MidiTimelineEvent* midiTimeline = nullptr;
uint16_t           midiEventCount  = 0;
uint16_t           midiEventCap    = 0;       // allocated capacity

MidiTempoChange    midiTempos[MIDI_MAX_TEMPO_CHANGES];
uint8_t            midiTempoCount  = 0;
uint16_t           midiDivision    = 480;     // ticks per quarter note

// Playback state for timeline mode
uint16_t           midiPlayPos     = 0;       // index of next event to send
uint32_t           midiPlayStartMs = 0;       // millis() when play started
uint32_t           midiPlayBaseTickAtStart = 0;  // tick at start (usually 0)
bool               midiPlayLoop    = true;    // loop song or stop at end?

// Active notes tracker - so we can send note-off when stopping mid-song.
// Key = (channel<<7)|note, value = last time we sent note-on.
struct MidiActiveNote { uint8_t ch; uint8_t note; };
#define MIDI_MAX_ACTIVE_NOTES 32
MidiActiveNote midiActiveNotes[MIDI_MAX_ACTIVE_NOTES];
uint8_t        midiActiveCount = 0;

uint8_t     activePattern = 0;     // currently played
uint8_t     editPattern   = 0;     // currently edited (may differ briefly)
uint8_t     viewPage      = 0;     // 0..3 (16 steps each)
uint8_t     editTrack     = 0;     // for SEQ_TRACK / SEQ_STEP
uint8_t     editStep      = 0;     // for SEQ_STEP

int  bpm = 120;
int  swing = 0;             // 0..30, percentage offset on every 2nd 16th
int  stepInterval;          // ms per 16th
unsigned long lastStepTime = 0;
unsigned long noteOffTime[SEQ_TRACKS] = {0};
uint8_t       playingNote[SEQ_TRACKS] = {0};
int  currentStep = 0;
bool sequencerPlaying = false;

bool sendMidiClock = false;
unsigned long lastClockTime = 0;
int  clockTickCount = 0;

SeqScreen seqScreen = SEQ_MAIN;

// Persistence
Preferences seqPrefs;

// ---------------------------------------------------------------------------
// Forward decls
// ---------------------------------------------------------------------------
void initializeSequencerMode();
void drawSequencerMode();
void handleSequencerMode();

// Internals
void recalcStepInterval();
void drawMainScreen();
static void drawTrackScreen();
static void drawPatternScreen();
static void drawStepScreen();
static void drawStepGrid();
static void drawStepCell(int track, int step);  // single-cell repaint helper
static void drawTransportRow();
static void handleMainTouch();
static void handleTrackTouch();
static void handlePatternTouch();
static void handleStepTouch();
void updateSequencerTiming();
static void playStep(int step);
void stopAllPlayingNotes();
static void seqLoadFromNVS();
void seqSaveToNVS();
static void sendTrackPatch(uint8_t track);
static void sendAllTrackPatches();

// ---------------------------------------------------------------------------
// Initialization
// ---------------------------------------------------------------------------
void initializeSequencerMode() {
  // Default tracks - reasonable starting point for multi-module setup.
  // Channel 1..8 = 4 melodic + drums. User can change in TRACK screen.
  const char* dnames[SEQ_TRACKS] = {"BASS","LEAD","PAD ","CHRD","ARP ","DRUM","PERC","FX  "};
  uint8_t dchan[SEQ_TRACKS]  = { 1, 0, 2, 3, 4, 9, 9, 5 };       // 0-indexed (UI = +1)
  uint8_t dnotes[SEQ_TRACKS] = { 36, 60, 60, 60, 72, 36, 38, 67 };
  uint16_t dgate[SEQ_TRACKS] = { 200, 250, 600, 800, 120, 80, 80, 200 };

  for (int i = 0; i < SEQ_TRACKS; i++) {
    strncpy(seqTracks[i].name, dnames[i], 8);
    seqTracks[i].name[8] = 0;
    seqTracks[i].channel  = dchan[i];
    seqTracks[i].baseNote = dnotes[i];
    seqTracks[i].velocity = 100;
    seqTracks[i].gateMs   = dgate[i];
    seqTracks[i].bankMSB  = 0xFF;
    seqTracks[i].bankLSB  = 0xFF;
    seqTracks[i].program  = 0xFF;
    seqTracks[i].muted    = false;
    // New per-track init data - all "unused" by default
    seqTrackStandard[i]    = MSTD_NONE;
    seqTrackInitVolume[i]  = 0xFF;
    seqTrackInitPan[i]     = 0xFF;
    seqTrackInitReverb[i]  = 0xFF;
    seqTrackInitChorus[i]  = 0xFF;
  }
  // Clear init SysEx slots
  memset(seqSysExInit, 0, sizeof(seqSysExInit));

  // Clear patterns
  memset(seqPatterns, 0, sizeof(seqPatterns));

  // Default song chain = just pattern 0
  for (int i = 0; i < 16; i++) songChain[i] = 0xFF;
  songChain[0] = 0;
  songLen = 1;

  bpm = 120;
  swing = 0;
  recalcStepInterval();
  sequencerPlaying = false;
  currentStep = 0;
  activePattern = editPattern = 0;
  viewPage = 0;
  seqScreen = SEQ_MAIN;
  songMode = false;
  songPos = 0;

  // Try to restore from NVS
  seqLoadFromNVS();
}

void recalcStepInterval() {
  // 16th notes
  stepInterval = (60000 / bpm) / 4;
  if (stepInterval < 30) stepInterval = 30;
}

// ---------------------------------------------------------------------------
// Main draw entry
// ---------------------------------------------------------------------------
void drawSequencerMode() {
  if (!displayEnabled) return;
  switch (seqScreen) {
    case SEQ_MAIN:    drawMainScreen();    break;
    case SEQ_TRACK:   drawTrackScreen();   break;
    case SEQ_PATTERN: drawPatternScreen(); break;
    case SEQ_STEP:    drawStepScreen();    break;
  }
}

// ---------------------------------------------------------------------------
// MAIN SCREEN  (step grid + transport)
// ---------------------------------------------------------------------------
void drawMainScreen() {
  tft.fillScreen(THEME_BG);

  // Header
  String sub = String(bpm) + " BPM  Pat ";
  sub += (char)('A' + editPattern);
  sub += "  Pg ";
  sub += String(viewPage + 1);
  drawHeader("SEQ", sub);

  // Play indicator dot top right
  tft.fillCircle(305, 22, 5, sequencerPlaying ? THEME_SUCCESS : THEME_TEXT_DIM);

  drawStepGrid();
  drawTransportRow();
}

// Track row colors - shared between drawStepGrid and drawStepCell
static const uint16_t kTrackColors[SEQ_TRACKS] = {
  THEME_ERROR, THEME_PRIMARY, THEME_ACCENT, THEME_SECONDARY,
  THEME_WARNING, 0xF81F, 0x07E0, 0xFD00
};
// Layout constants
static const int kGridX = 32;
static const int kGridY = 50;
static const int kCellW = 17;
static const int kCellH = 17;
static const int kCellSpacing = 1;

// Repaint a single step cell. Used to update the playhead indicator
// without redrawing the entire 8x16 grid every 16th note. This is critical
// for stability: full grid redraw + BLE clock + WiFi at the same time
// caused web lag and dropped TCP connections.
static void drawStepCell(int track, int realStep) {
  if (!displayEnabled) return;
  if (track < 0 || track >= SEQ_TRACKS) return;
  // Only paint if the step is on the currently visible page
  int s = realStep - viewPage * 16;
  if (s < 0 || s >= 16) return;

  int y = kGridY + track * (kCellH + kCellSpacing);
  int x = kGridX + s * (kCellW + kCellSpacing);

  SeqStepCell cell = seqPatterns[editPattern][track][realStep];
  bool active = (cell & 0x80) != 0;
  bool current = sequencerPlaying && (realStep == currentStep);

  uint16_t c;
  if (current && active)      c = THEME_TEXT;
  else if (current)            c = THEME_TEXT_DIM;
  else if (active)             c = kTrackColors[track];
  else                         c = THEME_SURFACE;

  if (s % 4 == 0) {
    tft.drawRect(x - 1, y - 1, kCellW + 2, kCellH + 2, THEME_TEXT_DIM);
  }
  tft.fillRect(x, y, kCellW, kCellH, c);
  tft.drawRect(x, y, kCellW, kCellH, THEME_TEXT_DIM);

  if (active) {
    uint8_t v = cell & 0x7F;
    if (v > 0 && v != seqTracks[track].velocity) {
      int barH = (kCellH - 4) * v / 127;
      tft.fillRect(x + kCellW - 3, y + kCellH - 2 - barH, 2, barH, THEME_BG);
    }
  }
}

static void drawStepGrid() {
  if (!displayEnabled) return;
  for (int t = 0; t < SEQ_TRACKS; t++) {
    int y = kGridY + t * (kCellH + kCellSpacing);

    // Track label (clickable -> opens track screen)
    uint16_t lc = seqTracks[t].muted ? THEME_TEXT_DIM : kTrackColors[t];
    tft.fillRect(0, y, 30, kCellH, THEME_SURFACE);
    tft.drawRect(0, y, 30, kCellH, lc);
    tft.setTextColor(lc, THEME_SURFACE);
    tft.drawString(seqTracks[t].name, 2, y + 4, 1);

    // 16 step cells for current page
    for (int s = 0; s < 16; s++) {
      int realStep = viewPage * 16 + s;
      drawStepCell(t, realStep);
    }
  }
}

static void drawTransportRow() {
  // Bottom row controls - 30 px tall
  int by = 200;
  // PLAY/STOP
  drawRoundButton(  5, by, 50, 28, sequencerPlaying ? "STOP" : "PLAY",
                  sequencerPlaying ? THEME_ERROR : THEME_SUCCESS);
  // PAGE -
  drawRoundButton( 60, by, 28, 28, "<", THEME_SECONDARY);
  // PAGE +
  drawRoundButton( 92, by, 28, 28, ">", THEME_SECONDARY);
  // PAT
  drawRoundButton(125, by, 38, 28, "PAT", THEME_PRIMARY);
  // TRK
  drawRoundButton(167, by, 38, 28, "TRK", THEME_ACCENT);
  // BPM-
  drawRoundButton(209, by, 28, 28, "-", THEME_TEXT_DIM);
  // BPM+
  drawRoundButton(241, by, 28, 28, "+", THEME_TEXT_DIM);
  // CFG (module config)
  drawRoundButton(273, by, 42, 28, "CFG", THEME_WARNING);
}

// ---------------------------------------------------------------------------
// TRACK SCREEN  (per-track config)
// ---------------------------------------------------------------------------

static const ModulePatch* trackPatchList(uint8_t* count, uint8_t module) {
  return getModulePatches(module, count);
}

uint8_t trackEditModule = MOD_SC55;   // module being browsed for patch picker
int     trackPatchScroll = 0;

static void drawTrackScreen() {
  tft.fillScreen(THEME_BG);
  String sub = String("Track ") + String(editTrack + 1) + " - " + seqTracks[editTrack].name;
  drawHeader("TRACK", sub);

  SeqTrack &tr = seqTracks[editTrack];

  int y = 52;
  int rowH = 22;

  // Row 1: track selector  [<]  T1  [>]   |  MUTE
  drawRoundButton(  5, y, 25, rowH, "<", THEME_SECONDARY);
  tft.setTextColor(THEME_TEXT, THEME_BG);
  tft.drawString("Trk " + String(editTrack + 1), 38, y + 4, 2);
  drawRoundButton(110, y, 25, rowH, ">", THEME_SECONDARY);

  drawRoundButton(180, y, 60, rowH,
                  tr.muted ? "MUTED" : "MUTE",
                  tr.muted ? THEME_ERROR : THEME_TEXT_DIM);
  drawRoundButton(250, y, 65, rowH, "TEST", THEME_SUCCESS);

  // Row 2: Channel
  y += rowH + 4;
  tft.setTextColor(THEME_TEXT_DIM, THEME_BG);
  tft.drawString("CH", 8, y + 5, 2);
  drawRoundButton( 40, y, 25, rowH, "-", THEME_SECONDARY);
  tft.setTextColor(THEME_TEXT, THEME_BG);
  tft.drawString(String(tr.channel + 1), 78, y + 5, 2);
  drawRoundButton(105, y, 25, rowH, "+", THEME_SECONDARY);

  // Row 2 right: Note
  tft.setTextColor(THEME_TEXT_DIM, THEME_BG);
  tft.drawString("NOTE", 145, y + 5, 2);
  drawRoundButton(190, y, 25, rowH, "-", THEME_SECONDARY);
  tft.setTextColor(THEME_TEXT, THEME_BG);
  tft.drawString(getNoteNameFromMIDI(tr.baseNote), 230, y + 5, 2);
  drawRoundButton(285, y, 25, rowH, "+", THEME_SECONDARY);

  // Row 3: Velocity  /  Gate
  y += rowH + 4;
  tft.setTextColor(THEME_TEXT_DIM, THEME_BG);
  tft.drawString("VEL", 8, y + 5, 2);
  drawRoundButton( 40, y, 25, rowH, "-", THEME_SECONDARY);
  tft.setTextColor(THEME_TEXT, THEME_BG);
  tft.drawString(String(tr.velocity), 75, y + 5, 2);
  drawRoundButton(105, y, 25, rowH, "+", THEME_SECONDARY);

  tft.setTextColor(THEME_TEXT_DIM, THEME_BG);
  tft.drawString("GATE", 145, y + 5, 2);
  drawRoundButton(190, y, 25, rowH, "-", THEME_SECONDARY);
  tft.setTextColor(THEME_TEXT, THEME_BG);
  tft.drawString(String(tr.gateMs), 225, y + 5, 2);
  drawRoundButton(285, y, 25, rowH, "+", THEME_SECONDARY);

  // Row 4: Patch picker module + patch
  y += rowH + 4;
  tft.setTextColor(THEME_TEXT_DIM, THEME_BG);
  tft.drawString("MOD", 8, y + 5, 2);
  drawRoundButton( 40, y, 25, rowH, "<", THEME_SECONDARY);
  tft.setTextColor(THEME_TEXT, THEME_BG);
  tft.drawString(moduleNames[trackEditModule], 70, y + 5, 2);
  drawRoundButton(150, y, 25, rowH, ">", THEME_SECONDARY);

  // Show currently selected patch (from track values)
  String pStr;
  if (tr.program == 0xFF) pStr = "(none)";
  else {
    pStr = "PC ";
    pStr += String(tr.program);
    if (tr.bankMSB != 0xFF) { pStr += " M"; pStr += String(tr.bankMSB); }
    if (tr.bankLSB != 0xFF) { pStr += " L"; pStr += String(tr.bankLSB); }
  }
  tft.setTextColor(THEME_PRIMARY, THEME_BG);
  tft.drawString(pStr, 185, y + 5, 2);

  // Row 5: Patch list (3 entries visible)
  y += rowH + 4;
  uint8_t pcount = 0;
  const ModulePatch* list = trackPatchList(&pcount, trackEditModule);

  drawRoundButton(  5, y, 22, rowH, "^", THEME_TEXT_DIM);
  drawRoundButton(  5, y + rowH + 2, 22, rowH, "v", THEME_TEXT_DIM);

  for (int i = 0; i < 2; i++) {
    int idx = trackPatchScroll + i;
    int ry = y + i * (rowH + 2);
    if (idx >= pcount) {
      tft.fillRect(32, ry, 283, rowH, THEME_BG);
      continue;
    }
    tft.fillRoundRect(32, ry, 283, rowH, 4, THEME_SURFACE);
    tft.drawRoundRect(32, ry, 283, rowH, 4, THEME_TEXT_DIM);
    tft.setTextColor(THEME_TEXT, THEME_SURFACE);
    String entry = String(list[idx].name);
    while (entry.length() < 10) entry += " ";
    entry += "  PC ";
    entry += String(list[idx].pc);
    if (list[idx].msb != 0xFF) { entry += " M"; entry += String(list[idx].msb); }
    if (list[idx].lsb != 0xFF) { entry += " L"; entry += String(list[idx].lsb); }
    tft.drawString(entry, 38, ry + 4, 2);
  }
}

// ---------------------------------------------------------------------------
// PATTERN SCREEN  (pattern picker + song chain editor)
// ---------------------------------------------------------------------------
int songEditPos = 0;

static void drawPatternScreen() {
  tft.fillScreen(THEME_BG);
  drawHeader("PATTERN", songMode ? "Song mode" : "Live mode");

  int y = 52;

  // Pattern selector (A..D)
  tft.setTextColor(THEME_TEXT_DIM, THEME_BG);
  tft.drawString("EDIT PATTERN:", 8, y, 2);
  for (int i = 0; i < SEQ_PATTERNS; i++) {
    String label = String((char)('A' + i));
    drawRoundButton(150 + i * 42, y - 4, 38, 28, label,
                    i == editPattern ? THEME_PRIMARY : THEME_TEXT_DIM,
                    i == editPattern);
  }

  y += 36;

  // Mode toggle
  drawRoundButton(8, y, 130, 26, songMode ? "MODE: SONG" : "MODE: LIVE",
                  songMode ? THEME_PRIMARY : THEME_ACCENT);

  // Copy & clear pattern
  drawRoundButton(150, y, 80, 26, "CLR PAT", THEME_WARNING);
  drawRoundButton(238, y, 75, 26, "SAVE", THEME_SUCCESS);

  y += 34;

  // Song chain editor
  tft.setTextColor(THEME_TEXT_DIM, THEME_BG);
  tft.drawString("SONG CHAIN:", 8, y, 2);
  y += 18;

  // 16 slots in a row
  int sx = 8, sw = 18, sgap = 1;
  for (int i = 0; i < 16; i++) {
    int x = sx + i * (sw + sgap);
    uint8_t p = songChain[i];
    String txt = (p == 0xFF) ? "-" : String((char)('A' + p));
    uint16_t bg = (i == songEditPos) ? THEME_PRIMARY : THEME_SURFACE;
    uint16_t fg = (i == songEditPos) ? THEME_BG : THEME_TEXT;
    tft.fillRect(x, y, sw, 24, bg);
    tft.drawRect(x, y, sw, 24, THEME_TEXT_DIM);
    tft.setTextColor(fg, bg);
    tft.drawCentreString(txt, x + sw / 2, y + 6, 2);
  }
  y += 28;

  // Song slot edit: assign pattern A/B/C/D or clear
  tft.setTextColor(THEME_TEXT_DIM, THEME_BG);
  tft.drawString("Slot " + String(songEditPos + 1) + " :", 8, y, 2);
  for (int i = 0; i < SEQ_PATTERNS; i++) {
    drawRoundButton(80 + i * 36, y - 4, 32, 26, String((char)('A' + i)), THEME_PRIMARY);
  }
  drawRoundButton(230, y - 4, 38, 26, "DEL", THEME_ERROR);
  drawRoundButton(272, y - 4, 42, 26, ">>", THEME_SECONDARY);
}

// ---------------------------------------------------------------------------
// STEP SCREEN  (per-step velocity / clear)
// ---------------------------------------------------------------------------
static void drawStepScreen() {
  tft.fillScreen(THEME_BG);
  String sub = "Trk " + String(editTrack + 1) + "  Step " + String(editStep + 1);
  drawHeader("STEP", sub);

  SeqStepCell cell = seqPatterns[editPattern][editTrack][editStep];
  bool on = (cell & 0x80) != 0;
  uint8_t v = cell & 0x7F;
  if (on && v == 0) v = seqTracks[editTrack].velocity;

  int y = 60;

  // ON / OFF toggle
  drawRoundButton(20, y, 130, 40, on ? "STEP ON" : "STEP OFF",
                  on ? THEME_SUCCESS : THEME_TEXT_DIM, on);

  // Clear button
  drawRoundButton(170, y, 130, 40, "CLEAR", THEME_ERROR);

  y += 56;

  // Velocity
  tft.setTextColor(THEME_TEXT_DIM, THEME_BG);
  tft.drawString("VELOCITY", 20, y, 2);
  drawRoundButton(120, y - 4, 30, 26, "-", THEME_SECONDARY);
  tft.setTextColor(THEME_TEXT, THEME_BG);
  tft.drawString(String(v), 165, y, 2);
  drawRoundButton(220, y - 4, 30, 26, "+", THEME_SECONDARY);
  drawRoundButton(255, y - 4, 60, 26, "DEF", THEME_TEXT_DIM);

  y += 30;
  // Velocity bar
  int bw = 280;
  tft.drawRect(20, y, bw, 14, THEME_TEXT_DIM);
  tft.fillRect(21, y + 1, (bw - 2) * v / 127, 12, THEME_PRIMARY);

  y += 30;
  // Help
  tft.setTextColor(THEME_TEXT_DIM, THEME_BG);
  tft.drawString("Long-press a step on grid for direct edit.", 20, y, 1);
  tft.drawString("DEF = use track default velocity.", 20, y + 12, 1);
}

// ---------------------------------------------------------------------------
// Touch handlers
// ---------------------------------------------------------------------------
void handleSequencerMode() {
  // Per-frame timing
  updateSequencerTiming();

  // Back button
  if (touch.justPressed && isButtonPressed(10, 10, 50, 25)) {
    if (seqScreen != SEQ_MAIN) {
      seqScreen = SEQ_MAIN;
      drawSequencerMode();
      return;
    }
    sequencerPlaying = false;
    stopAllPlayingNotes();
    seqSaveToNVS();
    exitToMenu();
    return;
  }

  // Main screen handles long-press during hold; other screens don't need it.
  if (seqScreen == SEQ_MAIN) {
    if (touch.isPressed || touch.justPressed || touch.justReleased) {
      handleMainTouch();
    }
    return;
  }

  if (!touch.justPressed && !touch.justReleased) return;

  switch (seqScreen) {
    case SEQ_TRACK:   handleTrackTouch();   break;
    case SEQ_PATTERN: handlePatternTouch(); break;
    case SEQ_STEP:    handleStepTouch();    break;
    default: break;
  }
}

static void handleMainTouch() {
  const int gridX = 32, gridY = 50;
  const int cellW = 17, cellH = 17, spacing = 1;

  // Long-press detection on grid step (fires while still held)
  if (touch.isPressed && !touch.longPressFired &&
      (millis() - touch.pressStartTime > LONG_PRESS_MS)) {
    // Was the press start over a grid cell?
    for (int t = 0; t < SEQ_TRACKS; t++) {
      int y = gridY + t * (cellH + spacing);
      for (int s = 0; s < 16; s++) {
        int x = gridX + s * (cellW + spacing);
        if (touch.pressStartX >= x && touch.pressStartX < x + cellW &&
            touch.pressStartY >= y && touch.pressStartY < y + cellH) {
          editTrack = t;
          editStep = viewPage * 16 + s;
          seqScreen = SEQ_STEP;
          touch.longPressFired = true;
          drawSequencerMode();
          return;
        }
      }
    }
    // Long-press not over a step cell: just mark as fired so we don't retrigger
    touch.longPressFired = true;
  }

  if (!touch.justPressed) return;

  // Tap on grid step toggles on/off (immediate response - long-press would have
  // fired before this if user held).
  for (int t = 0; t < SEQ_TRACKS; t++) {
    int y = gridY + t * (cellH + spacing);
    // Track label clicked -> track config
    if (isButtonPressed(0, y, 30, cellH)) {
      editTrack = t;
      seqScreen = SEQ_TRACK;
      drawSequencerMode();
      return;
    }
    for (int s = 0; s < 16; s++) {
      int x = gridX + s * (cellW + spacing);
      if (isButtonPressed(x, y, cellW, cellH)) {
        int realStep = viewPage * 16 + s;
        SeqStepCell &cell = seqPatterns[editPattern][t][realStep];
        if (cell & 0x80) cell = 0;
        else cell = 0x80 | seqTracks[t].velocity;
        editTrack = t;
        editStep = realStep;
        drawStepGrid();
        return;
      }
    }
  }

  // Transport row
  int by = 200;
  if (isButtonPressed(5, by, 50, 28)) {
    sequencerPlaying = !sequencerPlaying;
    if (sequencerPlaying) {
      currentStep = 0;
      lastStepTime = millis();
      lastClockTime = lastStepTime;
      clockTickCount = 0;
      if (sendMidiClock) sendMidiRT(0xFA);  // Start
      // If song mode, jump to first chain entry
      if (songMode) {
        songPos = 0;
        if (songChain[0] != 0xFF) activePattern = songChain[0];
      } else {
        activePattern = editPattern;
      }
    } else {
      stopAllPlayingNotes();
      if (sendMidiClock) sendMidiRT(0xFC);  // Stop
    }
    drawMainScreen();
    return;
  }
  if (isButtonPressed(60, by, 28, 28)) {     // page <
    if (viewPage > 0) viewPage--;
    drawMainScreen();
    return;
  }
  if (isButtonPressed(92, by, 28, 28)) {     // page >
    if (viewPage < SEQ_PAGES - 1) viewPage++;
    drawMainScreen();
    return;
  }
  if (isButtonPressed(125, by, 38, 28)) {    // PAT
    seqScreen = SEQ_PATTERN;
    drawSequencerMode();
    return;
  }
  if (isButtonPressed(167, by, 38, 28)) {    // TRK
    seqScreen = SEQ_TRACK;
    drawSequencerMode();
    return;
  }
  if (isButtonPressed(209, by, 28, 28)) {
    bpm = max(40, bpm - 1);
    recalcStepInterval();
    drawMainScreen();
    return;
  }
  if (isButtonPressed(241, by, 28, 28)) {
    bpm = min(240, bpm + 1);
    recalcStepInterval();
    drawMainScreen();
    return;
  }
  if (isButtonPressed(273, by, 42, 28)) {    // CFG -> module config
    sequencerPlaying = false;
    stopAllPlayingNotes();
    extern AppMode currentMode;
    currentMode = MODULE_CONFIG;
    extern void drawModuleConfigMode();
    drawModuleConfigMode();
    return;
  }
}

static void handleTrackTouch() {
  if (!touch.justPressed) return;

  SeqTrack &tr = seqTracks[editTrack];
  int y = 52;
  int rowH = 22;

  // Row 1: track switcher
  if (isButtonPressed(5, y, 25, rowH)) {
    if (editTrack > 0) editTrack--;
    drawTrackScreen();
    return;
  }
  if (isButtonPressed(110, y, 25, rowH)) {
    if (editTrack < SEQ_TRACKS - 1) editTrack++;
    drawTrackScreen();
    return;
  }
  if (isButtonPressed(180, y, 60, rowH)) {
    tr.muted = !tr.muted;
    drawTrackScreen();
    return;
  }
  if (isButtonPressed(250, y, 65, rowH)) {
    // TEST: send a single note now
    sendTrackPatch(editTrack);
    sendNoteOn(tr.channel, tr.baseNote, tr.velocity);
    delay(120);
    sendNoteOff(tr.channel, tr.baseNote);
    return;
  }

  // Row 2: channel
  y += rowH + 4;
  if (isButtonPressed(40, y, 25, rowH)) {
    if (tr.channel > 0) tr.channel--;
    drawTrackScreen();
    return;
  }
  if (isButtonPressed(105, y, 25, rowH)) {
    if (tr.channel < 15) tr.channel++;
    drawTrackScreen();
    return;
  }
  // Row 2: note
  if (isButtonPressed(190, y, 25, rowH)) {
    if (tr.baseNote > 0) tr.baseNote--;
    drawTrackScreen();
    return;
  }
  if (isButtonPressed(285, y, 25, rowH)) {
    if (tr.baseNote < 127) tr.baseNote++;
    drawTrackScreen();
    return;
  }

  // Row 3: velocity
  y += rowH + 4;
  if (isButtonPressed(40, y, 25, rowH)) {
    if (tr.velocity > 1) tr.velocity--;
    drawTrackScreen();
    return;
  }
  if (isButtonPressed(105, y, 25, rowH)) {
    if (tr.velocity < 127) tr.velocity++;
    drawTrackScreen();
    return;
  }
  // Row 3: gate
  if (isButtonPressed(190, y, 25, rowH)) {
    if (tr.gateMs > 20) tr.gateMs -= 20;
    drawTrackScreen();
    return;
  }
  if (isButtonPressed(285, y, 25, rowH)) {
    if (tr.gateMs < 4000) tr.gateMs += 20;
    drawTrackScreen();
    return;
  }

  // Row 4: module switch
  y += rowH + 4;
  if (isButtonPressed(40, y, 25, rowH)) {
    if (trackEditModule > 0) trackEditModule--;
    else trackEditModule = NUM_MODULES - 1;
    trackPatchScroll = 0;
    drawTrackScreen();
    return;
  }
  if (isButtonPressed(150, y, 25, rowH)) {
    trackEditModule = (trackEditModule + 1) % NUM_MODULES;
    trackPatchScroll = 0;
    drawTrackScreen();
    return;
  }

  // Row 5: patch list scroll & select
  y += rowH + 4;
  uint8_t pcount = 0;
  const ModulePatch* list = trackPatchList(&pcount, trackEditModule);

  if (isButtonPressed(5, y, 22, rowH)) {
    if (trackPatchScroll > 0) trackPatchScroll--;
    drawTrackScreen();
    return;
  }
  if (isButtonPressed(5, y + rowH + 2, 22, rowH)) {
    if (trackPatchScroll + 2 < pcount) trackPatchScroll++;
    drawTrackScreen();
    return;
  }
  for (int i = 0; i < 2; i++) {
    int idx = trackPatchScroll + i;
    int ry = y + i * (rowH + 2);
    if (idx >= pcount) continue;
    if (isButtonPressed(32, ry, 283, rowH)) {
      tr.bankMSB = list[idx].msb;
      tr.bankLSB = list[idx].lsb;
      tr.program = list[idx].pc;
      // Apply immediately
      sendTrackPatch(editTrack);
      drawTrackScreen();
      return;
    }
  }
}

static void handlePatternTouch() {
  if (!touch.justPressed) return;
  int y = 52;

  // Pattern A..D buttons
  for (int i = 0; i < SEQ_PATTERNS; i++) {
    if (isButtonPressed(150 + i * 42, y - 4, 38, 28)) {
      editPattern = i;
      if (!sequencerPlaying || !songMode) activePattern = i;
      drawPatternScreen();
      return;
    }
  }
  y += 36;

  if (isButtonPressed(8, y, 130, 26)) {
    songMode = !songMode;
    drawPatternScreen();
    return;
  }
  if (isButtonPressed(150, y, 80, 26)) {
    memset(seqPatterns[editPattern], 0, sizeof(seqPatterns[editPattern]));
    drawPatternScreen();
    return;
  }
  if (isButtonPressed(238, y, 75, 26)) {
    seqSaveToNVS();
    // brief visual feedback
    drawRoundButton(238, y, 75, 26, "OK", THEME_SUCCESS, true);
    delay(250);
    drawPatternScreen();
    return;
  }

  y += 34;
  y += 18;
  // Slot picker row
  int sx = 8, sw = 18, sgap = 1;
  for (int i = 0; i < 16; i++) {
    int x = sx + i * (sw + sgap);
    if (isButtonPressed(x, y, sw, 24)) {
      songEditPos = i;
      drawPatternScreen();
      return;
    }
  }
  y += 28;
  // Assign pattern A..D
  for (int i = 0; i < SEQ_PATTERNS; i++) {
    if (isButtonPressed(80 + i * 36, y - 4, 32, 26)) {
      songChain[songEditPos] = i;
      // recompute songLen
      songLen = 0;
      for (int k = 0; k < 16; k++) if (songChain[k] != 0xFF) songLen = k + 1;
      drawPatternScreen();
      return;
    }
  }
  if (isButtonPressed(230, y - 4, 38, 26)) {
    songChain[songEditPos] = 0xFF;
    songLen = 0;
    for (int k = 0; k < 16; k++) if (songChain[k] != 0xFF) songLen = k + 1;
    if (songLen == 0) songLen = 1;
    drawPatternScreen();
    return;
  }
  if (isButtonPressed(272, y - 4, 42, 26)) {
    if (songEditPos < 15) songEditPos++;
    drawPatternScreen();
    return;
  }
}

static void handleStepTouch() {
  if (!touch.justPressed) return;

  SeqStepCell &cell = seqPatterns[editPattern][editTrack][editStep];

  int y = 60;
  if (isButtonPressed(20, y, 130, 40)) {
    cell ^= 0x80;
    if (cell & 0x80 && (cell & 0x7F) == 0) cell = 0x80 | seqTracks[editTrack].velocity;
    drawStepScreen();
    return;
  }
  if (isButtonPressed(170, y, 130, 40)) {
    cell = 0;
    drawStepScreen();
    return;
  }

  y += 56;
  uint8_t v = cell & 0x7F;
  if (isButtonPressed(120, y - 4, 30, 26)) {
    if (v > 1) v--;
    cell = (cell & 0x80) | (v & 0x7F);
    if (cell & 0x80 && (cell & 0x7F) == 0) cell = 0x80;
    drawStepScreen();
    return;
  }
  if (isButtonPressed(220, y - 4, 30, 26)) {
    if (v < 127) v++;
    cell = (cell & 0x80) | (v & 0x7F);
    drawStepScreen();
    return;
  }
  if (isButtonPressed(255, y - 4, 60, 26)) {
    // Default = clear velocity (use track default)
    cell = (cell & 0x80) | 0;
    drawStepScreen();
    return;
  }
}

// ---------------------------------------------------------------------------
// Timing & playback
// ---------------------------------------------------------------------------
void updateSequencerTiming() {
  unsigned long now = millis();

  // MIDI Clock - 24 PPQN, 6 ticks per 16th note
  if (sequencerPlaying && sendMidiClock) {
    unsigned long clockInterval = stepInterval / 6;
    if (clockInterval < 1) clockInterval = 1;
    while (now - lastClockTime >= clockInterval) {
      sendMidiRT(0xF8);
      lastClockTime += clockInterval;
    }
  }

  // Note-off scheduler
  for (int t = 0; t < SEQ_TRACKS; t++) {
    if (noteOffTime[t] > 0 && now >= noteOffTime[t]) {
      sendNoteOff(seqTracks[t].channel, playingNote[t]);
      noteOffTime[t] = 0;
    }
  }

  if (!sequencerPlaying) return;

  // Swing offset on every other 16th
  unsigned long thisStepInterval = stepInterval;
  if (currentStep % 2 == 1) {
    thisStepInterval = stepInterval + (stepInterval * swing) / 100;
  } else {
    thisStepInterval = stepInterval - (stepInterval * swing) / 100;
    if ((int)thisStepInterval < 10) thisStepInterval = 10;
  }

  if (now - lastStepTime >= thisStepInterval) {
    int prevStep = (currentStep + SEQ_STEPS - 1) % SEQ_STEPS;
    playStep(currentStep);
    int newStep = (currentStep + 1) % SEQ_STEPS;
    int playingStep = currentStep;  // step that's currently sounding
    currentStep = newStep;
    // CRITICAL: preserve phase by ADDING the interval (not setting to now).
    // If main loop got delayed (BLE scan, web request, etc) and we're more
    // than one interval behind, just snap to now to avoid catch-up burst
    // that would sound like rapid-fire steps.
    lastStepTime += thisStepInterval;
    if (now - lastStepTime > thisStepInterval * 2) {
      // We fell more than 2 intervals behind - reset timing, accept the drift
      lastStepTime = now;
    }

    // End of pattern -> if song mode, advance chain
    if (currentStep == 0 && songMode) {
      songPos++;
      if (songPos >= songLen) songPos = 0;
      uint8_t next = songChain[songPos];
      if (next != 0xFF) activePattern = next;
    }

    // Auto-jump page so current step is visible (only on main screen)
    if (seqScreen == SEQ_MAIN) {
      uint8_t newPage = playingStep / 16;
      if (newPage != viewPage) {
        viewPage = newPage;
        drawStepGrid();   // page change -> full redraw
      } else {
        // Inkrementální update: jen prev a current step po každé stope.
        // Místo 128 fillRect operací (full redraw) jen 16. To dramaticky
        // snižuje SPI traffic a uvolňuje rádiový čas pro WiFi/BLE.
        for (int t = 0; t < SEQ_TRACKS; t++) {
          drawStepCell(t, prevStep);
          drawStepCell(t, playingStep);
        }
      }
    }
  }
}

static void playStep(int step) {
  uint8_t pat = activePattern;
  unsigned long now = millis();
  for (int t = 0; t < SEQ_TRACKS; t++) {
    SeqStepCell cell = seqPatterns[pat][t][step];
    if ((cell & 0x80) == 0) continue;
    if (seqTracks[t].muted) continue;

    // If this track has a note still ringing, stop it first
    if (noteOffTime[t] > 0) {
      sendNoteOff(seqTracks[t].channel, playingNote[t]);
      noteOffTime[t] = 0;
    }

    uint8_t vel = cell & 0x7F;
    if (vel == 0) vel = seqTracks[t].velocity;

    sendNoteOn(seqTracks[t].channel, seqTracks[t].baseNote, vel);
    playingNote[t] = seqTracks[t].baseNote;
    noteOffTime[t] = now + seqTracks[t].gateMs;
  }
}

void stopAllPlayingNotes() {
  for (int t = 0; t < SEQ_TRACKS; t++) {
    if (noteOffTime[t] > 0) {
      sendNoteOff(seqTracks[t].channel, playingNote[t]);
      noteOffTime[t] = 0;
    }
  }
  // Belt and suspenders: All Notes Off on every used channel
  for (int t = 0; t < SEQ_TRACKS; t++) {
    allNotesOff(seqTracks[t].channel);
  }
}

// Send Bank+PC for one track (if defined)
static void sendTrackPatch(uint8_t track) {
  SeqTrack &tr = seqTracks[track];
  sendBankProgram(tr.channel, tr.bankMSB, tr.bankLSB, tr.program);
}

static void sendAllTrackPatches() {
  for (int t = 0; t < SEQ_TRACKS; t++) sendTrackPatch(t);
}

// ---------------------------------------------------------------------------
// NVS persistence
//
// Layout (namespace "seq"):
//   "ver"     (uint8)   format version
//   "tracks"  (bytes)   sizeof(seqTracks)
//   "pat0".."pat3" (bytes) per-pattern step data (SEQ_TRACKS*SEQ_STEPS each)
//   "song"    (bytes)   16 bytes
//   "songlen" (uint8)
//   "bpm"     (int)
//   "swing"   (int)
//   "clkout"  (bool)
// ---------------------------------------------------------------------------
#define SEQ_NVS_VERSION 1

// ---------------------------------------------------------------------------
// Standard reset SysEx blobs (sent before play if track has standard set)
// ---------------------------------------------------------------------------
// GM Reset:    F0 7E 7F 09 01 F7
// GM2 On:      F0 7E 7F 09 03 F7
// XG System:   F0 43 10 4C 00 00 7E 00 F7
// GS Reset:    F0 41 10 42 12 40 00 7F 00 41 F7
// MT-32 Reset: F0 41 10 16 12 7F 00 00 01 00 F7
// ---------------------------------------------------------------------------
static const uint8_t SYX_GM[]   = { 0xF0, 0x7E, 0x7F, 0x09, 0x01, 0xF7 };
static const uint8_t SYX_GM2[]  = { 0xF0, 0x7E, 0x7F, 0x09, 0x03, 0xF7 };
static const uint8_t SYX_XG[]   = { 0xF0, 0x43, 0x10, 0x4C, 0x00, 0x00, 0x7E, 0x00, 0xF7 };
static const uint8_t SYX_GS[]   = { 0xF0, 0x41, 0x10, 0x42, 0x12, 0x40, 0x00, 0x7F, 0x00, 0x41, 0xF7 };
static const uint8_t SYX_MT32[] = { 0xF0, 0x41, 0x10, 0x16, 0x12, 0x7F, 0x00, 0x00, 0x01, 0x00, 0xF7 };

// Send SysEx pattern using sendSysEx() helper (chunks for BLE MTU)
static void sendStdReset(uint8_t std) {
  switch (std) {
    case MSTD_GM:   sendSysEx(SYX_GM,   sizeof(SYX_GM));   break;
    case MSTD_GM2:  sendSysEx(SYX_GM2,  sizeof(SYX_GM2));  break;
    case MSTD_XG:   sendSysEx(SYX_XG,   sizeof(SYX_XG));   break;
    case MSTD_GS:   sendSysEx(SYX_GS,   sizeof(SYX_GS));   break;
    case MSTD_MT32: sendSysEx(SYX_MT32, sizeof(SYX_MT32)); break;
    default: break;
  }
}

// ---------------------------------------------------------------------------
// Send all init MIDI data before sequencer play starts:
//   1. Per-track standard reset SysEx (deduplicated - send each std once)
//   2. Init SysEx blobs imported from MIDI files
//   3. Per-track Bank MSB / Bank LSB / Program Change
//   4. Per-track Volume / Pan / Reverb / Chorus
// All this gets each connected module into the right state before notes start.
// ---------------------------------------------------------------------------
void seqSendInitMidi() {
  Serial.println(F("[SEQ] Sending MIDI init data before play..."));

  // 1. Send each requested standard reset exactly once
  bool sentStd[5] = {false, false, false, false, false};
  for (int t = 0; t < SEQ_TRACKS; t++) {
    uint8_t std = seqTrackStandard[t];
    if (std <= MSTD_MT32 && !sentStd[std]) {
      Serial.printf("[SEQ]   Standard reset for track %d: %d\n", t+1, std);
      sendStdReset(std);
      sentStd[std] = true;
      delay(40);   // give module time to process reset
    }
  }

  // 2. Send imported SysEx blobs
  for (int i = 0; i < SEQ_MAX_SYSEX; i++) {
    if (seqSysExInit[i].len > 0) {
      Serial.printf("[SEQ]   SysEx[%d]: %d bytes\n", i, seqSysExInit[i].len);
      sendSysEx(seqSysExInit[i].data, seqSysExInit[i].len);
      delay(20);
    }
  }

  // 3. Per-track bank+program select
  for (int t = 0; t < SEQ_TRACKS; t++) {
    uint8_t ch = seqTracks[t].channel;
    if (seqTracks[t].bankMSB != 0xFF) {
      sendMidi3(0xB0 | (ch & 0x0F), 0x00, seqTracks[t].bankMSB);
    }
    if (seqTracks[t].bankLSB != 0xFF) {
      sendMidi3(0xB0 | (ch & 0x0F), 0x20, seqTracks[t].bankLSB);
    }
    if (seqTracks[t].program != 0xFF) {
      sendMidi2(0xC0 | (ch & 0x0F), seqTracks[t].program);
    }
    delay(5);
  }

  // 4. Per-track init CCs
  for (int t = 0; t < SEQ_TRACKS; t++) {
    uint8_t ch = seqTracks[t].channel;
    if (seqTrackInitVolume[t] != 0xFF) sendMidi3(0xB0|(ch&0x0F), 7,  seqTrackInitVolume[t]);
    if (seqTrackInitPan[t]    != 0xFF) sendMidi3(0xB0|(ch&0x0F), 10, seqTrackInitPan[t]);
    if (seqTrackInitReverb[t] != 0xFF) sendMidi3(0xB0|(ch&0x0F), 91, seqTrackInitReverb[t]);
    if (seqTrackInitChorus[t] != 0xFF) sendMidi3(0xB0|(ch&0x0F), 93, seqTrackInitChorus[t]);
    delay(2);
  }

  Serial.println(F("[SEQ] Init MIDI sent."));
}

// ============================================================================
// MIDI Player Timeline Engine - implementation
// ============================================================================

// Compute how many timeline events we can safely allocate right now
// based on free heap. Reserves 25 KB for WiFi/BLE/web/runtime safety.
// Returns 0 if heap is too low to allocate anything useful.
uint16_t midiCalculateMaxEvents() {
  uint32_t freeHeap = ESP.getFreeHeap();
  const uint32_t SAFETY_RESERVE = 25000;   // 25 KB - WiFi+BLE+web+stacks
  const uint32_t MIN_USEFUL = 1000;         // < 1 KB free isn't worth allocating
  if (freeHeap <= SAFETY_RESERVE + MIN_USEFUL) return 0;
  uint32_t avail = freeHeap - SAFETY_RESERVE;
  uint32_t maxEvents = avail / sizeof(MidiTimelineEvent);
  if (maxEvents > MIDI_MAX_EVENTS) maxEvents = MIDI_MAX_EVENTS;
  return (uint16_t)maxEvents;
}

// Free any previously allocated timeline (called before re-import or by
// a explicit "clear" UI action).
void midiTimelineFree() {
  if (midiTimeline) {
    free(midiTimeline);
    midiTimeline = nullptr;
  }
  midiEventCount = 0;
  midiEventCap = 0;
  midiTempoCount = 0;
  midiPlayPos = 0;
  midiActiveCount = 0;
}

// Allocate timeline storage for a known number of events. Returns true on
// success. Frees previous allocation. Falls back to smaller alloc if heap
// is fragmented.
bool midiTimelineAlloc(uint16_t requestedCap) {
  midiTimelineFree();
  if (requestedCap == 0) return true;

  // Clamp to dynamically-computed limit based on free heap
  uint16_t maxAllowed = midiCalculateMaxEvents();
  if (maxAllowed == 0) {
    Serial.printf("[MIDI] Heap too low (%u B) for any timeline allocation\n",
                  (unsigned)ESP.getFreeHeap());
    return false;
  }
  if (requestedCap > maxAllowed) {
    Serial.printf("[MIDI] Requested %u events, can only fit %u (heap=%u)\n",
                  (unsigned)requestedCap, (unsigned)maxAllowed,
                  (unsigned)ESP.getFreeHeap());
    requestedCap = maxAllowed;
  }

  size_t bytes = (size_t)requestedCap * sizeof(MidiTimelineEvent);
  Serial.printf("[MIDI] Allocating timeline: %u events = %u B (heap=%u B)\n",
                (unsigned)requestedCap, (unsigned)bytes,
                (unsigned)ESP.getFreeHeap());
  midiTimeline = (MidiTimelineEvent*)malloc(bytes);
  if (!midiTimeline) {
    // malloc may fail if heap is fragmented even when total is enough
    Serial.println(F("[MIDI] malloc FAILED - trying smaller alloc..."));
    // Try half size
    requestedCap = requestedCap / 2;
    if (requestedCap < 100) return false;
    bytes = (size_t)requestedCap * sizeof(MidiTimelineEvent);
    midiTimeline = (MidiTimelineEvent*)malloc(bytes);
    if (!midiTimeline) {
      Serial.println(F("[MIDI] malloc FAILED again - giving up."));
      return false;
    }
    Serial.printf("[MIDI] Fallback alloc OK: %u events\n", (unsigned)requestedCap);
  }
  midiEventCap = requestedCap;
  midiEventCount = 0;
  return true;
}

// Convert absolute tick to milliseconds based on tempo map. Walks the tempo
// changes array (which is sorted by tick) and accumulates ms in each tempo
// segment. division = ticks per quarter note, usecPerQuarter = tempo.
// formula:  ms_in_segment = (ticksInSegment * usecPerQuarter) / (division * 1000)
uint32_t midiTickToMs(uint32_t tick) {
  if (midiTempoCount == 0) {
    // No tempo changes - use 120 BPM default
    uint32_t usec = 500000;
    return (uint64_t)tick * usec / ((uint32_t)midiDivision * 1000ULL);
  }
  uint32_t accumMs = 0;
  uint32_t prevTick = 0;
  uint32_t curUsec = midiTempos[0].usecPerQuarter;
  for (uint8_t i = 0; i < midiTempoCount; i++) {
    uint32_t segEndTick = (i + 1 < midiTempoCount) ? midiTempos[i+1].tick : tick;
    if (tick <= segEndTick) {
      // tick falls in segment i
      uint32_t deltaTicks = tick - midiTempos[i].tick;
      uint64_t segMs = (uint64_t)deltaTicks * midiTempos[i].usecPerQuarter / ((uint32_t)midiDivision * 1000ULL);
      return accumMs + (uint32_t)segMs;
    }
    // Walk past this segment
    uint32_t spanTicks = segEndTick - midiTempos[i].tick;
    uint64_t spanMs = (uint64_t)spanTicks * midiTempos[i].usecPerQuarter / ((uint32_t)midiDivision * 1000ULL);
    accumMs += (uint32_t)spanMs;
  }
  return accumMs;
}

// Track an active note-on so we can send note-off when stopping
static void midiTrackActiveNote(uint8_t ch, uint8_t note, bool on) {
  if (on) {
    if (midiActiveCount < MIDI_MAX_ACTIVE_NOTES) {
      midiActiveNotes[midiActiveCount].ch = ch;
      midiActiveNotes[midiActiveCount].note = note;
      midiActiveCount++;
    }
  } else {
    // Remove first matching entry
    for (uint8_t i = 0; i < midiActiveCount; i++) {
      if (midiActiveNotes[i].ch == ch && midiActiveNotes[i].note == note) {
        // Shift down
        for (uint8_t j = i; j + 1 < midiActiveCount; j++) midiActiveNotes[j] = midiActiveNotes[j+1];
        midiActiveCount--;
        return;
      }
    }
  }
}

// Send all-notes-off + tracked active note-offs to silence module immediately
static void midiPanicAllNotes() {
  for (uint8_t i = 0; i < midiActiveCount; i++) {
    sendMidi3(0x80 | (midiActiveNotes[i].ch & 0x0F), midiActiveNotes[i].note, 0);
  }
  midiActiveCount = 0;
  // Also send "all notes off" CC123 on all 16 channels for safety
  for (uint8_t ch = 0; ch < 16; ch++) {
    sendMidi3(0xB0 | ch, 123, 0);
  }
}

// Send a single timeline event to the connected MIDI peer
static void midiSendTimelineEvent(const MidiTimelineEvent& e) {
  if (e.flags & 1) {
    // SysEx - data1 is index into seqSysExInit
    uint8_t idx = e.data1;
    if (idx < SEQ_MAX_SYSEX && seqSysExInit[idx].len > 0) {
      sendSysEx(seqSysExInit[idx].data, seqSysExInit[idx].len);
    }
    return;
  }
  uint8_t cmd = e.status & 0xF0;
  uint8_t ch  = e.status & 0x0F;
  if (cmd == 0x80 || (cmd == 0x90 && e.data2 == 0)) {
    // Note off
    sendMidi3(0x80 | ch, e.data1, 0);
    midiTrackActiveNote(ch, e.data1, false);
  } else if (cmd == 0x90) {
    // Note on
    sendMidi3(0x90 | ch, e.data1, e.data2);
    midiTrackActiveNote(ch, e.data1, true);
  } else if (cmd == 0xC0 || cmd == 0xD0) {
    sendMidi2(e.status, e.data1);
  } else {
    // CC, pitch bend, polyphonic aftertouch
    sendMidi3(e.status, e.data1, e.data2);
  }
}

// Start MIDI player playback. Sends all init MIDI, resets play state.
void midiPlayerStart() {
  if (midiEventCount == 0) {
    Serial.println(F("[MIDI] No timeline loaded - cannot play."));
    return;
  }
  Serial.printf("[MIDI] Starting playback: %u events, division=%u\n",
                (unsigned)midiEventCount, (unsigned)midiDivision);
  seqSendInitMidi();
  midiPlayPos = 0;
  midiPlayStartMs = millis();
  midiPlayBaseTickAtStart = 0;
  midiActiveCount = 0;
}

// Stop MIDI player playback - sends all note-offs.
void midiPlayerStop() {
  Serial.println(F("[MIDI] Stopping playback - sending all-notes-off."));
  midiPanicAllNotes();
  midiPlayPos = 0;
}

// Main loop driver - dispatches events whose tick has been reached.
// Called every iteration of main Arduino loop().
void midiPlayerLoop() {
  if (seqPlaybackMode != SEQ_MODE_MIDI_PLAYER) return;
  if (!sequencerPlaying) return;
  if (midiEventCount == 0 || !midiTimeline) return;

  uint32_t nowMs = millis();
  uint32_t elapsedMs = nowMs - midiPlayStartMs;

  // Find current tick by walking tempo segments. Inverse of midiTickToMs.
  uint32_t curTick;
  if (midiTempoCount == 0) {
    // 120 BPM default: 500000 us/qtr
    curTick = (uint64_t)elapsedMs * (uint32_t)midiDivision * 1000ULL / 500000ULL;
  } else {
    // Walk tempo segments accumulating ms until we exceed elapsedMs
    uint32_t accumMs = 0;
    curTick = 0;
    for (uint8_t i = 0; i < midiTempoCount; i++) {
      uint32_t segEndTick = (i + 1 < midiTempoCount) ? midiTempos[i+1].tick : 0xFFFFFFFF;
      uint32_t segStartTick = midiTempos[i].tick;
      uint32_t spanTicks = (segEndTick == 0xFFFFFFFF) ? 0xFFFFFFFF : (segEndTick - segStartTick);
      uint64_t spanMs = (spanTicks == 0xFFFFFFFF) ? 0xFFFFFFFFFFULL
                        : (uint64_t)spanTicks * midiTempos[i].usecPerQuarter / ((uint32_t)midiDivision * 1000ULL);
      if (accumMs + spanMs >= elapsedMs) {
        // Current ms falls in segment i
        uint32_t remainingMs = elapsedMs - accumMs;
        uint64_t deltaTicks = (uint64_t)remainingMs * (uint32_t)midiDivision * 1000ULL / midiTempos[i].usecPerQuarter;
        curTick = segStartTick + (uint32_t)deltaTicks;
        break;
      }
      accumMs += (uint32_t)spanMs;
      curTick = segEndTick;
    }
  }

  // Dispatch all events with tick <= curTick
  while (midiPlayPos < midiEventCount && midiTimeline[midiPlayPos].tick <= curTick) {
    midiSendTimelineEvent(midiTimeline[midiPlayPos]);
    midiPlayPos++;
  }

  // End of song
  if (midiPlayPos >= midiEventCount) {
    if (midiPlayLoop) {
      Serial.println(F("[MIDI] Looping song from start."));
      midiPanicAllNotes();
      midiPlayPos = 0;
      midiPlayStartMs = millis();
    } else {
      Serial.println(F("[MIDI] Song finished - stopping."));
      sequencerPlaying = false;
      midiPanicAllNotes();
    }
  }
}

void seqSaveToNVS() {
  if (!seqPrefs.begin("seq", false)) {
    Serial.println(F("[SEQ] saveToNVS: failed to open NVS namespace 'seq'"));
    return;
  }
  size_t totalBytes = 0;
  size_t r;
  r = seqPrefs.putUChar("ver", SEQ_NVS_VERSION); totalBytes += r;
  r = seqPrefs.putBytes("tracks", seqTracks, sizeof(seqTracks)); totalBytes += r;
  for (int p = 0; p < SEQ_PATTERNS; p++) {
    char k[8];
    snprintf(k, sizeof(k), "pat%d", p);
    r = seqPrefs.putBytes(k, seqPatterns[p], sizeof(seqPatterns[p]));
    totalBytes += r;
  }
  r = seqPrefs.putBytes("song", songChain, sizeof(songChain)); totalBytes += r;
  r = seqPrefs.putUChar("songlen", songLen); totalBytes += r;
  r = seqPrefs.putInt("bpm", bpm); totalBytes += r;
  r = seqPrefs.putInt("swing", swing); totalBytes += r;
  r = seqPrefs.putBool("clkout", sendMidiClock); totalBytes += r;
  // New per-track init data (SEQ_NVS_VERSION 2 fields - safe to add since
  // putBytes() with new keys doesn't break older NVS reads).
  r = seqPrefs.putBytes("trkstd", seqTrackStandard, sizeof(seqTrackStandard)); totalBytes += r;
  r = seqPrefs.putBytes("trkvol", seqTrackInitVolume, sizeof(seqTrackInitVolume)); totalBytes += r;
  r = seqPrefs.putBytes("trkpan", seqTrackInitPan, sizeof(seqTrackInitPan)); totalBytes += r;
  r = seqPrefs.putBytes("trkrev", seqTrackInitReverb, sizeof(seqTrackInitReverb)); totalBytes += r;
  r = seqPrefs.putBytes("trkcho", seqTrackInitChorus, sizeof(seqTrackInitChorus)); totalBytes += r;
  r = seqPrefs.putBytes("syxinit", seqSysExInit, sizeof(seqSysExInit)); totalBytes += r;
  seqPrefs.end();

  // Count active steps for verification
  int activeSteps = 0;
  for (int p = 0; p < SEQ_PATTERNS; p++) {
    for (int t = 0; t < SEQ_TRACKS; t++) {
      for (int s = 0; s < SEQ_STEPS; s++) {
        if (seqPatterns[p][t][s] & 0x80) activeSteps++;
      }
    }
  }
  Serial.printf("[SEQ] saveToNVS: wrote %u bytes, %d active steps total, BPM=%d\n",
                (unsigned)totalBytes, activeSteps, bpm);
}

static void seqLoadFromNVS() {
  if (!seqPrefs.begin("seq", true)) {
    Serial.println(F("[SEQ] loadFromNVS: NVS namespace 'seq' not found, using defaults"));
    return;
  }
  uint8_t ver = seqPrefs.getUChar("ver", 0);
  if (ver != SEQ_NVS_VERSION) {
    seqPrefs.end();
    Serial.printf("[SEQ] loadFromNVS: version mismatch (NVS=%u, expected=%u). Using defaults.\n",
                  ver, SEQ_NVS_VERSION);
    return;
  }
  size_t got = seqPrefs.getBytes("tracks", seqTracks, sizeof(seqTracks));
  (void)got;
  for (int p = 0; p < SEQ_PATTERNS; p++) {
    char k[8];
    snprintf(k, sizeof(k), "pat%d", p);
    seqPrefs.getBytes(k, seqPatterns[p], sizeof(seqPatterns[p]));
  }
  seqPrefs.getBytes("song", songChain, sizeof(songChain));
  songLen = seqPrefs.getUChar("songlen", 1);
  if (songLen == 0 || songLen > 16) songLen = 1;
  bpm = seqPrefs.getInt("bpm", 120);
  if (bpm < 40 || bpm > 240) bpm = 120;
  swing = seqPrefs.getInt("swing", 0);
  sendMidiClock = seqPrefs.getBool("clkout", false);
  // Load new per-track init data (these keys may not exist in older NVS,
  // in which case the defaults set by initializeSequencerMode() persist).
  if (seqPrefs.isKey("trkstd")) seqPrefs.getBytes("trkstd", seqTrackStandard, sizeof(seqTrackStandard));
  if (seqPrefs.isKey("trkvol")) seqPrefs.getBytes("trkvol", seqTrackInitVolume, sizeof(seqTrackInitVolume));
  if (seqPrefs.isKey("trkpan")) seqPrefs.getBytes("trkpan", seqTrackInitPan, sizeof(seqTrackInitPan));
  if (seqPrefs.isKey("trkrev")) seqPrefs.getBytes("trkrev", seqTrackInitReverb, sizeof(seqTrackInitReverb));
  if (seqPrefs.isKey("trkcho")) seqPrefs.getBytes("trkcho", seqTrackInitChorus, sizeof(seqTrackInitChorus));
  if (seqPrefs.isKey("syxinit")) seqPrefs.getBytes("syxinit", seqSysExInit, sizeof(seqSysExInit));
  recalcStepInterval();
  seqPrefs.end();

  int activeSteps = 0;
  for (int p = 0; p < SEQ_PATTERNS; p++) {
    for (int t = 0; t < SEQ_TRACKS; t++) {
      for (int s = 0; s < SEQ_STEPS; s++) {
        if (seqPatterns[p][t][s] & 0x80) activeSteps++;
      }
    }
  }
  Serial.printf("[SEQ] loadFromNVS: loaded %d active steps total, BPM=%d, songLen=%d\n",
                activeSteps, bpm, (int)songLen);
}

// ---------------------------------------------------------------------------
// External hooks (called from web interface)
// ---------------------------------------------------------------------------
void seqWebToggleStep(uint8_t pat, uint8_t track, uint8_t step) {
  if (pat >= SEQ_PATTERNS || track >= SEQ_TRACKS || step >= SEQ_STEPS) return;
  SeqStepCell &c = seqPatterns[pat][track][step];
  if (c & 0x80) c = 0;
  else c = 0x80 | seqTracks[track].velocity;
}

#endif
