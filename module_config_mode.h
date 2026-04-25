#ifndef MODULE_CONFIG_MODE_H
#define MODULE_CONFIG_MODE_H

#include "common_definitions.h"
#include "ui_elements.h"
#include "midi_utils.h"
#include "module_presets.h"

// ---------------------------------------------------------------------------
// MODULE CONFIG screen
//
// Two views:
//   MC_RESETS     - one-tap presets: GM On / GM2 On / GS Reset / XG On / MT-32 Reset
//                   plus Panic (All Notes Off, all channels)
//   MC_PATCH      - browse a module's patch list, select destination channel,
//                   tap "SEND" to actually send Bank+PC and a test note
// ---------------------------------------------------------------------------

enum McScreen {
  MC_RESETS,
  MC_PATCH
};

McScreen mcScreen = MC_RESETS;
uint8_t  mcModule = MOD_SC55;
uint8_t  mcChannel = 0;          // 0..15
int      mcPatchScroll = 0;
int      mcSelectedPatch = -1;

void initializeModuleConfigMode() {
  mcScreen = MC_RESETS;
  mcModule = MOD_SC55;
  mcChannel = 0;
  mcPatchScroll = 0;
  mcSelectedPatch = -1;
}

void drawModuleConfigMode();
void handleModuleConfigMode();

static void drawMcResets() {
  tft.fillScreen(THEME_BG);
  drawHeader("MODULE", "Resets & SysEx");

  int y = 56;
  int btnW = 145, btnH = 32;
  int gap = 6;

  // Two columns
  drawRoundButton( 8,        y, btnW, btnH, "GM On",        THEME_PRIMARY);
  drawRoundButton( 8 + btnW + gap, y, btnW, btnH, "GM2 On",  THEME_PRIMARY);

  y += btnH + gap;
  drawRoundButton( 8,        y, btnW, btnH, "GS Reset",     THEME_ACCENT);
  drawRoundButton( 8 + btnW + gap, y, btnW, btnH, "XG On",   THEME_ACCENT);

  y += btnH + gap;
  drawRoundButton( 8,        y, btnW, btnH, "MT-32 Reset",  THEME_SECONDARY);
  drawRoundButton( 8 + btnW + gap, y, btnW, btnH, "PANIC",   THEME_ERROR);

  // Bottom: switch to patch view
  y = 200;
  drawRoundButton(8, y, 200, 32, "PATCH PICKER", THEME_SUCCESS);
  drawRoundButton(220, y, 92, 32, "ALL INIT", THEME_WARNING);
}

static void drawMcPatch() {
  tft.fillScreen(THEME_BG);
  drawHeader("PATCH", String(moduleNames[mcModule]) + "  ch " + String(mcChannel + 1));

  int y = 50;
  int rowH = 26;

  // Module switcher
  drawRoundButton(  5, y, 28, rowH, "<", THEME_SECONDARY);
  tft.setTextColor(THEME_TEXT, THEME_BG);
  tft.drawString(moduleNames[mcModule], 42, y + 6, 2);
  drawRoundButton(135, y, 28, rowH, ">", THEME_SECONDARY);

  // Channel
  drawRoundButton(180, y, 28, rowH, "-", THEME_SECONDARY);
  tft.setTextColor(THEME_TEXT, THEME_BG);
  String chs = "CH ";
  if (mcChannel + 1 < 10) chs += "0";
  chs += String(mcChannel + 1);
  tft.drawString(chs, 218, y + 6, 2);
  drawRoundButton(283, y, 28, rowH, "+", THEME_SECONDARY);

  // Patch list (4 visible)
  uint8_t pcount = 0;
  const ModulePatch* list = getModulePatches(mcModule, &pcount);

  y += rowH + 6;
  drawRoundButton(  5, y, 22, rowH, "^", THEME_TEXT_DIM);

  int listY = y;
  int listRowH = 22;
  int visible = 4;
  for (int i = 0; i < visible; i++) {
    int idx = mcPatchScroll + i;
    int ry = listY + i * (listRowH + 2);
    if (idx >= pcount) {
      tft.fillRect(32, ry, 283, listRowH, THEME_BG);
      continue;
    }
    bool sel = (idx == mcSelectedPatch);
    uint16_t bg = sel ? THEME_PRIMARY : THEME_SURFACE;
    uint16_t fg = sel ? THEME_BG : THEME_TEXT;
    tft.fillRoundRect(32, ry, 283, listRowH, 4, bg);
    tft.drawRoundRect(32, ry, 283, listRowH, 4, THEME_TEXT_DIM);
    tft.setTextColor(fg, bg);
    String entry = String(list[idx].name);
    while (entry.length() < 10) entry += " ";
    entry += " PC ";
    entry += String(list[idx].pc);
    if (list[idx].msb != 0xFF) { entry += " M"; entry += String(list[idx].msb); }
    if (list[idx].lsb != 0xFF) { entry += " L"; entry += String(list[idx].lsb); }
    tft.drawString(entry, 38, ry + 4, 2);
  }
  drawRoundButton(  5, listY + 3 * (listRowH + 2), 22, rowH, "v", THEME_TEXT_DIM);

  // Bottom: SEND, BACK to resets
  int by = 205;
  drawRoundButton(  8, by, 90, 30, "SEND", THEME_SUCCESS);
  drawRoundButton(102, by, 90, 30, "TEST", THEME_PRIMARY);
  drawRoundButton(196, by, 60, 30, "VOL", THEME_SECONDARY);
  drawRoundButton(260, by, 55, 30, "RST", THEME_WARNING);
}

void drawModuleConfigMode() {
  if (!displayEnabled) return;
  if (mcScreen == MC_RESETS) drawMcResets();
  else drawMcPatch();
}

static void allModulesInit() {
  // Send each module's reset + GM On for safety, in sequence
  sendCC(0, 121, 0);           // Reset all controllers ch1
  delay(20);
  sysexGmOn();    delay(60);
  sysexGsReset(); delay(60);
  sysexXgOn();    delay(60);
  sysexMt32Reset(); delay(60);
}

static void handleMcResetsTouch() {
  int y = 56;
  int btnW = 145, btnH = 32;
  int gap = 6;

  if (isButtonPressed(8, y, btnW, btnH))                      { sysexGmOn();    return; }
  if (isButtonPressed(8 + btnW + gap, y, btnW, btnH))         { sysexGm2On();   return; }

  y += btnH + gap;
  if (isButtonPressed(8, y, btnW, btnH))                      { sysexGsReset(); return; }
  if (isButtonPressed(8 + btnW + gap, y, btnW, btnH))         { sysexXgOn();    return; }

  y += btnH + gap;
  if (isButtonPressed(8, y, btnW, btnH))                      { sysexMt32Reset(); return; }
  if (isButtonPressed(8 + btnW + gap, y, btnW, btnH))         {
    allNotesOffAll();
    return;
  }

  y = 200;
  if (isButtonPressed(8, y, 200, 32)) {
    mcScreen = MC_PATCH;
    drawModuleConfigMode();
    return;
  }
  if (isButtonPressed(220, y, 92, 32)) {
    allModulesInit();
    return;
  }
}

static void handleMcPatchTouch() {
  int y = 50;
  int rowH = 26;

  // Module
  if (isButtonPressed(  5, y, 28, rowH)) {
    if (mcModule > 0) mcModule--;
    else mcModule = NUM_MODULES - 1;
    mcPatchScroll = 0; mcSelectedPatch = -1;
    drawModuleConfigMode();
    return;
  }
  if (isButtonPressed(135, y, 28, rowH)) {
    mcModule = (mcModule + 1) % NUM_MODULES;
    mcPatchScroll = 0; mcSelectedPatch = -1;
    drawModuleConfigMode();
    return;
  }
  // Channel
  if (isButtonPressed(180, y, 28, rowH)) {
    if (mcChannel > 0) mcChannel--;
    drawModuleConfigMode();
    return;
  }
  if (isButtonPressed(283, y, 28, rowH)) {
    if (mcChannel < 15) mcChannel++;
    drawModuleConfigMode();
    return;
  }

  // Patch list scroll
  uint8_t pcount = 0;
  const ModulePatch* list = getModulePatches(mcModule, &pcount);

  y += rowH + 6;
  int listRowH = 22;
  if (isButtonPressed(5, y, 22, rowH)) {
    if (mcPatchScroll > 0) mcPatchScroll--;
    drawModuleConfigMode();
    return;
  }
  for (int i = 0; i < 4; i++) {
    int idx = mcPatchScroll + i;
    int ry = y + i * (listRowH + 2);
    if (idx >= pcount) continue;
    if (isButtonPressed(32, ry, 283, listRowH)) {
      mcSelectedPatch = idx;
      drawModuleConfigMode();
      return;
    }
  }
  if (isButtonPressed(5, y + 3 * (listRowH + 2), 22, rowH)) {
    if (mcPatchScroll + 4 < pcount) mcPatchScroll++;
    drawModuleConfigMode();
    return;
  }

  // Bottom row
  int by = 205;
  if (isButtonPressed(8, by, 90, 30)) {
    if (mcSelectedPatch >= 0 && mcSelectedPatch < pcount) {
      sendBankProgram(mcChannel, list[mcSelectedPatch].msb,
                                  list[mcSelectedPatch].lsb,
                                  list[mcSelectedPatch].pc);
    }
    return;
  }
  if (isButtonPressed(102, by, 90, 30)) {
    // TEST note: middle C unless drum channel (10), then drum kick
    uint8_t note = (mcChannel == 9) ? 36 : 60;
    sendNoteOn(mcChannel, note, 110);
    delay(180);
    sendNoteOff(mcChannel, note);
    return;
  }
  if (isButtonPressed(196, by, 60, 30)) {
    // VOL = set channel volume to 100
    sendCC(mcChannel, 7, 100);
    return;
  }
  if (isButtonPressed(260, by, 55, 30)) {
    mcScreen = MC_RESETS;
    drawModuleConfigMode();
    return;
  }
}

void handleModuleConfigMode() {
  if (touch.justPressed && isButtonPressed(10, 10, 50, 25)) {
    exitToMenu();
    return;
  }
  if (!touch.justPressed) return;
  if (mcScreen == MC_RESETS) handleMcResetsTouch();
  else handleMcPatchTouch();
}

#endif
