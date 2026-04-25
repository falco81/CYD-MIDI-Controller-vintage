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
  }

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

static void drawStepGrid() {
  if (!displayEnabled) return;
  // Layout
  // - Track label column: x=0..30
  // - Step grid:          x=32..318  (286 px / 16 steps -> 17 px each + 1 gap)
  // - Track row height: 18 px, 8 rows -> 144 px
  // - Y start: 50

  const int gridX = 32;
  const int gridY = 50;
  const int cellW = 17;
  const int cellH = 17;
  const int spacing = 1;

  uint16_t trackColors[SEQ_TRACKS] = {
    THEME_ERROR, THEME_PRIMARY, THEME_ACCENT, THEME_SECONDARY,
    THEME_WARNING, 0xF81F, 0x07E0, 0xFD00
  };

  for (int t = 0; t < SEQ_TRACKS; t++) {
    int y = gridY + t * (cellH + spacing);

    // Track label (clickable -> opens track screen)
    uint16_t lc = seqTracks[t].muted ? THEME_TEXT_DIM : trackColors[t];
    tft.fillRect(0, y, 30, cellH, THEME_SURFACE);
    tft.drawRect(0, y, 30, cellH, lc);
    tft.setTextColor(lc, THEME_SURFACE);
    tft.drawString(seqTracks[t].name, 2, y + 4, 1);

    // 16 step cells for current page
    for (int s = 0; s < 16; s++) {
      int realStep = viewPage * 16 + s;
      int x = gridX + s * (cellW + spacing);

      SeqStepCell cell = seqPatterns[editPattern][t][realStep];
      bool active = (cell & 0x80) != 0;
      bool current = sequencerPlaying && (realStep == currentStep);

      uint16_t c;
      if (current && active)      c = THEME_TEXT;
      else if (current)            c = THEME_TEXT_DIM;
      else if (active)             c = trackColors[t];
      else                         c = THEME_SURFACE;

      // Beat highlight (every 4th step)
      if (s % 4 == 0) {
        tft.drawRect(x - 1, y - 1, cellW + 2, cellH + 2, THEME_TEXT_DIM);
      }
      tft.fillRect(x, y, cellW, cellH, c);
      tft.drawRect(x, y, cellW, cellH, THEME_TEXT_DIM);

      // For active steps with non-default velocity, draw a small bar
      if (active) {
        uint8_t v = cell & 0x7F;
        if (v > 0 && v != seqTracks[t].velocity) {
          int barH = (cellH - 4) * v / 127;
          tft.fillRect(x + cellW - 3, y + cellH - 2 - barH, 2, barH, THEME_BG);
        }
      }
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
    playStep(currentStep);
    currentStep = (currentStep + 1) % SEQ_STEPS;
    lastStepTime = now;

    // End of pattern -> if song mode, advance chain
    if (currentStep == 0 && songMode) {
      songPos++;
      if (songPos >= songLen) songPos = 0;
      uint8_t next = songChain[songPos];
      if (next != 0xFF) activePattern = next;
    }

    // Auto-jump page so currentStep is visible (only on main screen)
    if (seqScreen == SEQ_MAIN) {
      uint8_t newPage = currentStep / 16;
      if (newPage != viewPage) viewPage = newPage;
      drawStepGrid();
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

void seqSaveToNVS() {
  if (!seqPrefs.begin("seq", false)) return;
  seqPrefs.putUChar("ver", SEQ_NVS_VERSION);
  seqPrefs.putBytes("tracks", seqTracks, sizeof(seqTracks));
  for (int p = 0; p < SEQ_PATTERNS; p++) {
    char k[8];
    snprintf(k, sizeof(k), "pat%d", p);
    seqPrefs.putBytes(k, seqPatterns[p], sizeof(seqPatterns[p]));
  }
  seqPrefs.putBytes("song", songChain, sizeof(songChain));
  seqPrefs.putUChar("songlen", songLen);
  seqPrefs.putInt("bpm", bpm);
  seqPrefs.putInt("swing", swing);
  seqPrefs.putBool("clkout", sendMidiClock);
  seqPrefs.end();
}

static void seqLoadFromNVS() {
  if (!seqPrefs.begin("seq", true)) return;
  uint8_t ver = seqPrefs.getUChar("ver", 0);
  if (ver != SEQ_NVS_VERSION) {
    seqPrefs.end();
    return;  // keep defaults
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
  recalcStepInterval();
  seqPrefs.end();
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
