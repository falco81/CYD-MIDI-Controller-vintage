#ifndef WIFI_SETUP_MODE_H
#define WIFI_SETUP_MODE_H

#include "common_definitions.h"
#include "ui_elements.h"
#include <WiFi.h>
#include <Preferences.h>

// ---------------------------------------------------------------------------
// WiFi setup screen — connect ESP32 to a user's WiFi (Station mode).
//
// Flow:
//   STATE_HOME      : status overview (current SSID, IP, web server toggle)
//   STATE_SCANNING  : "Scanning..." while WiFi.scanNetworks(true) runs
//   STATE_LIST      : list of found APs, tap one to choose
//   STATE_PASSWORD  : enter WPA password via on-screen keyboard, tap CONNECT
//   STATE_CONNECTING: "Connecting..." while WiFi.begin() negotiates
//
// Credentials are persisted in NVS (namespace "wifi") so the device
// auto-reconnects on next boot.
// ---------------------------------------------------------------------------

enum WifiUiState {
  WST_HOME,
  WST_SCANNING,
  WST_LIST,
  WST_PASSWORD,
  WST_CONNECTING
};

WifiUiState wifiState = WST_HOME;

// Scan results & UI scroll
int   wifiScanCount = 0;
int   wifiScrollOffset = 0;
String wifiSelectedSsid = "";
int   wifiSelectedRssi = 0;
bool  wifiSelectedEncrypted = true;

// Password entry
char  pwdBuf[65];        // WPA2 max 63 + null
int   pwdLen = 0;
bool  pwdShow = false;
int   keyboardMode = 0;  // 0=lower, 1=upper, 2=symbols

// Connection state
unsigned long connectStartedAt = 0;
String connectError = "";

Preferences wifiPrefs;

// Forward decls
void drawWifiSetupMode();
void handleWifiSetupMode();
void initializeWifiSetupMode();
void wifiTryAutoConnect();
static void drawWifiHome();
static void drawWifiScanning();
static void drawWifiList();
static void drawWifiPassword();
static void drawWifiConnecting();
static void startScan();
static void connectSelected();
static void saveCredentials(const char* ssid, const char* pwd);
static bool loadCredentials(String &ssid, String &pwd);
static void clearCredentials();

// ---------------------------------------------------------------------------
// Init / auto-connect
// ---------------------------------------------------------------------------
void initializeWifiSetupMode() {
  wifiState = WST_HOME;
  pwdLen = 0;
  pwdBuf[0] = 0;
  keyboardMode = 0;
  pwdShow = false;
}

// Called once from setup() if user wants auto-reconnect on boot.
// Non-blocking: kicks off WiFi.begin() and returns. Status visible later.
void wifiTryAutoConnect() {
  String ssid, pwd;
  if (!loadCredentials(ssid, pwd)) return;
  // CRITICAL stability fixes:
  // 1. persistent(false) - don't write WiFi config to NVS on every begin().
  //    Default behaviour writes flash on EVERY connect, which blocks the
  //    main task ~50 ms and wears out flash. We already store credentials
  //    in our own "wifi" NVS namespace.
  // 2. setAutoReconnect(true) - let the WiFi driver handle reconnects in
  //    its own task. Removes the need for our 30 s manual reconnect loop
  //    that was racing with the BLE central poll.
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  // Disable WiFi power save. With default modem-sleep, WiFi radio sleeps
  // between DTIM intervals to share the 2.4 GHz radio with BLE. That adds
  // multi-hundred-ms HTTP latency and packet loss when BLE is active.
  WiFi.setSleep(false);
  WiFi.begin(ssid.c_str(), pwd.c_str());
  Serial.print("WiFi auto-connect to \""); Serial.print(ssid); Serial.println("\" ...");
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------
void drawWifiSetupMode() {
  if (!displayEnabled) return;
  switch (wifiState) {
    case WST_HOME:       drawWifiHome();       break;
    case WST_SCANNING:   drawWifiScanning();   break;
    case WST_LIST:       drawWifiList();       break;
    case WST_PASSWORD:   drawWifiPassword();   break;
    case WST_CONNECTING: drawWifiConnecting(); break;
  }
}

static String wifiStatusString() {
  switch (WiFi.status()) {
    case WL_CONNECTED:      return "Connected";
    case WL_NO_SSID_AVAIL:  return "SSID not found";
    case WL_CONNECT_FAILED: return "Connect failed";
    case WL_CONNECTION_LOST:return "Connection lost";
    case WL_DISCONNECTED:   return "Disconnected";
    case WL_IDLE_STATUS:    return "Idle";
    default:                return "Unknown";
  }
}

static void drawWifiHome() {
  tft.fillScreen(THEME_BG);
  drawHeader("WIFI", "Network setup");

  int y = 52;
  tft.setTextColor(THEME_TEXT, THEME_BG);
  tft.drawString("Status:", 8, y, 2);
  bool conn = (WiFi.status() == WL_CONNECTED);
  tft.setTextColor(conn ? THEME_SUCCESS : THEME_TEXT_DIM, THEME_BG);
  tft.drawString(wifiStatusString(), 80, y, 2);

  y += 22;
  tft.setTextColor(THEME_TEXT_DIM, THEME_BG);
  tft.drawString("SSID:", 8, y, 2);
  if (conn) {
    tft.setTextColor(THEME_TEXT, THEME_BG);
    tft.drawString(WiFi.SSID(), 60, y, 2);
  } else {
    String ssid, pwd;
    bool have = loadCredentials(ssid, pwd);
    tft.setTextColor(THEME_TEXT_DIM, THEME_BG);
    tft.drawString(have ? ssid : "(none saved)", 60, y, 2);
  }

  y += 22;
  tft.setTextColor(THEME_TEXT_DIM, THEME_BG);
  tft.drawString("IP:", 8, y, 2);
  if (conn) {
    tft.setTextColor(THEME_PRIMARY, THEME_BG);
    tft.drawString(WiFi.localIP().toString(), 36, y, 2);
  } else {
    tft.setTextColor(THEME_TEXT_DIM, THEME_BG);
    tft.drawString("-", 36, y, 2);
  }

  y += 22;
  if (conn) {
    int rssi = WiFi.RSSI();
    tft.setTextColor(THEME_TEXT_DIM, THEME_BG);
    tft.drawString("RSSI:", 8, y, 2);
    tft.setTextColor(THEME_TEXT, THEME_BG);
    String r = String(rssi) + " dBm";
    tft.drawString(r, 60, y, 2);
  }

  // Buttons
  int by = 145;
  drawRoundButton(  8, by, 145, 32, "SCAN NETWORKS", THEME_PRIMARY);
  drawRoundButton(160, by, 152, 32, "FORGET NETWORK", THEME_ERROR);

  by += 38;
  drawRoundButton(  8, by, 145, 32, conn ? "DISCONNECT" : "RETRY",
                  conn ? THEME_WARNING : THEME_SECONDARY);
  drawRoundButton(160, by, 152, 32,
                  webRunning ? "WEB SERVER: ON" : "WEB SERVER: OFF",
                  webRunning ? THEME_SUCCESS : THEME_TEXT_DIM);
}

static void drawWifiScanning() {
  tft.fillScreen(THEME_BG);
  drawHeader("WIFI", "Scanning...");
  tft.setTextColor(THEME_TEXT, THEME_BG);
  tft.drawCentreString("Looking for networks", 160, 100, 2);
  tft.setTextColor(THEME_TEXT_DIM, THEME_BG);
  tft.drawCentreString("This takes 3-5 seconds", 160, 125, 2);
  drawRoundButton(110, 195, 100, 32, "CANCEL", THEME_ERROR);
}

static void drawWifiList() {
  tft.fillScreen(THEME_BG);
  drawHeader("WIFI", String(wifiScanCount) + " networks");

  if (wifiScanCount == 0) {
    tft.setTextColor(THEME_TEXT_DIM, THEME_BG);
    tft.drawCentreString("No networks found", 160, 100, 2);
    drawRoundButton(40,  200, 100, 32, "RESCAN", THEME_PRIMARY);
    drawRoundButton(180, 200, 100, 32, "BACK",   THEME_TEXT_DIM);
    return;
  }

  int y = 50;
  int rowH = 28;
  int visible = 5;

  for (int i = 0; i < visible; i++) {
    int idx = wifiScrollOffset + i;
    int ry = y + i * (rowH + 1);
    if (idx >= wifiScanCount) {
      tft.fillRect(30, ry, 285, rowH, THEME_BG);
      continue;
    }
    String ssid = WiFi.SSID(idx);
    int    rssi = WiFi.RSSI(idx);
    int    enc  = WiFi.encryptionType(idx);
    bool   open = (enc == WIFI_AUTH_OPEN);

    // Bar quality
    int bars = 1;
    if (rssi > -55) bars = 4;
    else if (rssi > -70) bars = 3;
    else if (rssi > -80) bars = 2;

    tft.fillRoundRect(30, ry, 285, rowH, 4, THEME_SURFACE);
    tft.drawRoundRect(30, ry, 285, rowH, 4, THEME_TEXT_DIM);
    tft.setTextColor(THEME_TEXT, THEME_SURFACE);
    String name = ssid;
    if (name.length() > 22) name = name.substring(0, 22);
    tft.drawString(name, 36, ry + 4, 2);

    // Right side: RSSI & lock icon
    tft.setTextColor(open ? THEME_SUCCESS : THEME_WARNING, THEME_SURFACE);
    tft.drawString(open ? "open" : "WPA", 220, ry + 4, 2);

    // Signal bars
    for (int b = 0; b < 4; b++) {
      int bx = 280 + b * 5;
      int by = ry + rowH - 4 - b * 3;
      int bh = (b + 1) * 3;
      uint16_t col = (b < bars) ? THEME_PRIMARY : THEME_TEXT_DIM;
      tft.fillRect(bx, by, 4, bh, col);
    }
  }

  // Scroll buttons left side
  drawRoundButton(2, y, 24, rowH, "^", THEME_TEXT_DIM);
  drawRoundButton(2, y + 4 * (rowH + 1), 24, rowH, "v", THEME_TEXT_DIM);

  // Bottom: rescan + back
  drawRoundButton(8,   200, 100, 32, "RESCAN", THEME_PRIMARY);
  drawRoundButton(212, 200, 100, 32, "BACK",   THEME_TEXT_DIM);
}

// On-screen keyboard layouts (10 keys per row, 4 rows)
static const char* kbLower[4] = {
  "1234567890",
  "qwertyuiop",
  "asdfghjkl_",
  "zxcvbnm.-+"
};
static const char* kbUpper[4] = {
  "1234567890",
  "QWERTYUIOP",
  "ASDFGHJKL_",
  "ZXCVBNM.-+"
};
static const char* kbSym[4] = {
  "1234567890",
  "!@#$%^&*()",
  "-_=+[]{};:",
  "'\",.<>/?\\|"
};

static const char** currentKb() {
  if (keyboardMode == 1) return kbUpper;
  if (keyboardMode == 2) return kbSym;
  return kbLower;
}

static void drawWifiPassword() {
  tft.fillScreen(THEME_BG);
  String hdr = "Password for " + wifiSelectedSsid;
  if (hdr.length() > 30) hdr = hdr.substring(0, 30) + "...";
  drawHeader("PWD", hdr);

  // Password field (50..75)
  int fy = 50;
  tft.fillRoundRect(8, fy, 250, 26, 4, THEME_SURFACE);
  tft.drawRoundRect(8, fy, 250, 26, 4, THEME_TEXT_DIM);
  tft.setTextColor(THEME_TEXT, THEME_SURFACE);
  String shown;
  if (pwdShow) {
    shown = String(pwdBuf);
  } else {
    for (int i = 0; i < pwdLen; i++) shown += "*";
  }
  if (shown.length() > 28) shown = shown.substring(shown.length() - 28);
  tft.drawString(shown, 14, fy + 5, 2);

  drawRoundButton(264, fy, 48, 26, pwdShow ? "HIDE" : "SHOW", THEME_TEXT_DIM);

  // Keyboard rows: y starts at 82
  const int keyW = 30, keyH = 24, keyDx = 31, keyDy = 27;
  const int kbY = 82;
  const char** rows = currentKb();

  for (int r = 0; r < 4; r++) {
    int rowY = kbY + r * keyDy;
    for (int c = 0; c < 10; c++) {
      int x = 4 + c * keyDx;
      char ch = rows[r][c];
      if (ch == 0) continue;
      tft.fillRoundRect(x, rowY, keyW, keyH, 3, THEME_SURFACE);
      tft.drawRoundRect(x, rowY, keyW, keyH, 3, THEME_TEXT_DIM);
      tft.setTextColor(THEME_TEXT, THEME_SURFACE);
      char sbuf[2] = {ch, 0};
      tft.drawCentreString(sbuf, x + keyW / 2, rowY + 6, 2);
    }
  }

  // Bottom row controls (y = 192)
  int by = kbY + 4 * keyDy + 2;  // 82 + 108 + 2 = 192
  // [SHIFT/123] [SPACE wide] [BACKSPACE] [CONNECT]
  drawRoundButton(  4, by, 50, 30,
                  keyboardMode == 0 ? "ABC" : (keyboardMode == 1 ? "abc" : "!#?"),
                  THEME_SECONDARY);
  drawRoundButton( 56, by, 130, 30, "space", THEME_TEXT_DIM);
  drawRoundButton(188, by, 50, 30, "<-", THEME_WARNING);
  drawRoundButton(240, by, 76, 30, "CONNECT", THEME_SUCCESS);
}

static void drawWifiConnecting() {
  tft.fillScreen(THEME_BG);
  drawHeader("WIFI", "Connecting...");

  tft.setTextColor(THEME_TEXT, THEME_BG);
  tft.drawCentreString("Connecting to", 160, 80, 2);
  tft.setTextColor(THEME_PRIMARY, THEME_BG);
  String s = wifiSelectedSsid;
  if (s.length() > 28) s = s.substring(0, 28);
  tft.drawCentreString(s, 160, 105, 2);

  tft.setTextColor(THEME_TEXT_DIM, THEME_BG);
  tft.drawCentreString("Please wait up to 15 seconds", 160, 140, 2);

  if (connectError.length() > 0) {
    tft.setTextColor(THEME_ERROR, THEME_BG);
    tft.drawCentreString(connectError, 160, 165, 2);
  }

  drawRoundButton(110, 200, 100, 32, "CANCEL", THEME_ERROR);
}

// ---------------------------------------------------------------------------
// Touch handlers
// ---------------------------------------------------------------------------
static void handleHomeTouch() {
  if (!touch.justPressed) return;

  int by = 145;
  if (isButtonPressed(8, by, 145, 32)) {
    startScan();
    return;
  }
  if (isButtonPressed(160, by, 152, 32)) {
    clearCredentials();
    WiFi.disconnect(true);
    if (webRunning) webStop();
    drawWifiHome();
    return;
  }

  by += 38;
  if (isButtonPressed(8, by, 145, 32)) {
    if (WiFi.status() == WL_CONNECTED) {
      WiFi.disconnect(false);
      if (webRunning) webStop();
    } else {
      // Retry with stored credentials
      String ssid, pwd;
      if (loadCredentials(ssid, pwd)) {
        WiFi.mode(WIFI_STA);
        WiFi.setSleep(false);
        WiFi.begin(ssid.c_str(), pwd.c_str());
        wifiSelectedSsid = ssid;
        connectStartedAt = millis();
        connectError = "";
        wifiState = WST_CONNECTING;
        drawWifiSetupMode();
      }
    }
    delay(150);
    drawWifiHome();
    return;
  }
  if (isButtonPressed(160, by, 152, 32)) {
    if (WiFi.status() != WL_CONNECTED) return;  // need WiFi first
    if (webRunning) webStop();
    else webStart();
    drawWifiHome();
    return;
  }
}

static void handleScanningTouch() {
  if (!touch.justPressed) return;
  if (isButtonPressed(110, 195, 100, 32)) {
    WiFi.scanDelete();
    wifiState = WST_HOME;
    drawWifiSetupMode();
  }
}

static void handleListTouch() {
  if (!touch.justPressed) return;

  int y = 50;
  int rowH = 28;
  int visible = 5;

  // Scroll
  if (isButtonPressed(2, y, 24, rowH)) {
    if (wifiScrollOffset > 0) wifiScrollOffset--;
    drawWifiList();
    return;
  }
  if (isButtonPressed(2, y + 4 * (rowH + 1), 24, rowH)) {
    if (wifiScrollOffset + visible < wifiScanCount) wifiScrollOffset++;
    drawWifiList();
    return;
  }

  // Rows
  for (int i = 0; i < visible; i++) {
    int idx = wifiScrollOffset + i;
    if (idx >= wifiScanCount) break;
    int ry = y + i * (rowH + 1);
    if (isButtonPressed(30, ry, 285, rowH)) {
      wifiSelectedSsid = WiFi.SSID(idx);
      wifiSelectedRssi = WiFi.RSSI(idx);
      wifiSelectedEncrypted = (WiFi.encryptionType(idx) != WIFI_AUTH_OPEN);
      pwdLen = 0; pwdBuf[0] = 0;
      keyboardMode = 0;
      pwdShow = false;
      if (!wifiSelectedEncrypted) {
        // Open network: connect immediately
        connectSelected();
      } else {
        wifiState = WST_PASSWORD;
        drawWifiSetupMode();
      }
      return;
    }
  }

  // Bottom buttons
  if (isButtonPressed(8, 200, 100, 32)) {
    startScan();
    return;
  }
  if (isButtonPressed(212, 200, 100, 32)) {
    wifiState = WST_HOME;
    drawWifiSetupMode();
    return;
  }
}

static void handlePasswordTouch() {
  if (!touch.justPressed) return;

  // SHOW / HIDE
  if (isButtonPressed(264, 50, 48, 26)) {
    pwdShow = !pwdShow;
    drawWifiPassword();
    return;
  }

  // Keyboard
  const int keyW = 30, keyH = 24, keyDx = 31, keyDy = 27;
  const int kbY = 82;
  const char** rows = currentKb();
  for (int r = 0; r < 4; r++) {
    int rowY = kbY + r * keyDy;
    for (int c = 0; c < 10; c++) {
      char ch = rows[r][c];
      if (ch == 0) continue;
      int x = 4 + c * keyDx;
      if (isButtonPressed(x, rowY, keyW, keyH)) {
        if (pwdLen < 63) {
          pwdBuf[pwdLen++] = ch;
          pwdBuf[pwdLen] = 0;
        }
        drawWifiPassword();
        return;
      }
    }
  }

  // Bottom row
  int by = kbY + 4 * keyDy + 2;
  if (isButtonPressed(4, by, 50, 30)) {
    keyboardMode = (keyboardMode + 1) % 3;
    drawWifiPassword();
    return;
  }
  if (isButtonPressed(56, by, 130, 30)) {
    if (pwdLen < 63) {
      pwdBuf[pwdLen++] = ' ';
      pwdBuf[pwdLen] = 0;
    }
    drawWifiPassword();
    return;
  }
  if (isButtonPressed(188, by, 50, 30)) {
    if (pwdLen > 0) {
      pwdLen--;
      pwdBuf[pwdLen] = 0;
    }
    drawWifiPassword();
    return;
  }
  if (isButtonPressed(240, by, 76, 30)) {
    connectSelected();
    return;
  }
}

static void handleConnectingTouch() {
  if (!touch.justPressed) return;
  if (isButtonPressed(110, 200, 100, 32)) {
    WiFi.disconnect();
    wifiState = WST_HOME;
    drawWifiSetupMode();
  }
}

void handleWifiSetupMode() {
  // Back button always returns to menu
  if (touch.justPressed && isButtonPressed(10, 10, 50, 25)) {
    if (wifiState != WST_HOME) {
      wifiState = WST_HOME;
      drawWifiSetupMode();
      return;
    }
    exitToMenu();
    return;
  }

  // State transitions driven by background tasks
  if (wifiState == WST_SCANNING) {
    int n = WiFi.scanComplete();
    if (n >= 0) {
      wifiScanCount = n;
      wifiScrollOffset = 0;
      wifiState = WST_LIST;
      drawWifiSetupMode();
    } else if (n == WIFI_SCAN_FAILED) {
      wifiScanCount = 0;
      wifiState = WST_LIST;
      drawWifiSetupMode();
    }
    handleScanningTouch();
    return;
  }

  if (wifiState == WST_CONNECTING) {
    wl_status_t st = WiFi.status();
    if (st == WL_CONNECTED) {
      // Save credentials on success
      saveCredentials(wifiSelectedSsid.c_str(), pwdBuf);
      // Kick off web server automatically
      if (!webRunning) webStart();
      wifiState = WST_HOME;
      drawWifiSetupMode();
    } else if (millis() - connectStartedAt > 15000) {
      WiFi.disconnect();
      connectError = "Timeout. Wrong password?";
      wifiState = WST_PASSWORD;
      drawWifiSetupMode();
    } else if (st == WL_CONNECT_FAILED || st == WL_NO_SSID_AVAIL) {
      connectError = "Connect failed";
      WiFi.disconnect();
      wifiState = WST_PASSWORD;
      drawWifiSetupMode();
    }
    handleConnectingTouch();
    return;
  }

  switch (wifiState) {
    case WST_HOME:     handleHomeTouch();     break;
    case WST_LIST:     handleListTouch();     break;
    case WST_PASSWORD: handlePasswordTouch(); break;
    default: break;
  }
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
static void startScan() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(50);
  WiFi.scanDelete();
  WiFi.scanNetworks(true);   // async
  wifiState = WST_SCANNING;
  drawWifiSetupMode();
}

static void connectSelected() {
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(wifiSelectedSsid.c_str(), pwdBuf);
  connectStartedAt = millis();
  connectError = "";
  wifiState = WST_CONNECTING;
  drawWifiSetupMode();
}

static void saveCredentials(const char* ssid, const char* pwd) {
  if (!wifiPrefs.begin("wifi", false)) return;
  wifiPrefs.putString("ssid", ssid);
  wifiPrefs.putString("pwd",  pwd);
  wifiPrefs.end();
  Serial.print("Saved WiFi: "); Serial.println(ssid);
}

static bool loadCredentials(String &ssid, String &pwd) {
  if (!wifiPrefs.begin("wifi", true)) return false;
  ssid = wifiPrefs.getString("ssid", "");
  pwd  = wifiPrefs.getString("pwd", "");
  wifiPrefs.end();
  return ssid.length() > 0;
}

static void clearCredentials() {
  if (!wifiPrefs.begin("wifi", false)) return;
  wifiPrefs.remove("ssid");
  wifiPrefs.remove("pwd");
  wifiPrefs.end();
  Serial.println("WiFi credentials cleared");
}

#endif
