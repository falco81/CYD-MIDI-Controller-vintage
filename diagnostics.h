#ifndef DIAGNOSTICS_H
#define DIAGNOSTICS_H

#include "common_definitions.h"
#include <WiFi.h>
#include <Preferences.h>
#include <NimBLEDevice.h>
#include "module_presets.h"

// ---------------------------------------------------------------------------
// Diagnostics & status reporting
//
// Inspired by ESP32S3_VirtualCDROM project. Provides:
//   - Web log ring buffer that captures Serial output for the HTML "Log" tab
//   - DualPrint class - prints to Serial AND to the ring buffer simultaneously
//   - printSep / printHelp / printStatus / printConfig - boxed status reports
//   - processCommand() - Serial command-line parser (status, help, show config,
//     reboot, save, panic, sysex gm/gs/xg/mt32, ...)
//   - Boot dump: full NVS contents + help printed on startup so the user can
//     see exactly what was loaded from flash.
//
// All output is mirrored Serial <-> /api/log so the HTML console shows the
// same stream as the USB serial monitor.
// ---------------------------------------------------------------------------

// Ring buffer for the web log. Reduced from 16 KB to 2 KB to leave more
// Ring buffer for web log. printHelp() outputs ~7 KB so we size the buffer
// at 10 KB so help + recent CLI output fits without wrap. Wrap during a
// large output causes garbled text in the Console tab as the reader sees
// half of the new content overlaid onto the old buffer tail.
#define WEB_LOG_SIZE 10240
char     webLogBuf[WEB_LOG_SIZE];
uint32_t webLogHead = 0;     // monotonic write index
uint32_t webLogSeq  = 0;     // line counter for client-side polling

// Append text + timestamp to the ring buffer (also writes to Serial)
inline void webLog(const char* msg) {
  Serial.println(msg);
  char tmp[300];
  uint32_t ms = millis();
  snprintf(tmp, sizeof(tmp), "[%lu.%03lu] %s\n", ms / 1000, ms % 1000, msg);
  size_t len = strlen(tmp);
  noInterrupts();
  for (size_t i = 0; i < len; i++) {
    webLogBuf[webLogHead % WEB_LOG_SIZE] = tmp[i];
    webLogHead++;
  }
  webLogSeq++;
  interrupts();
}

// Print class that mirrors output to both Serial and the web log buffer.
// Used as `dualPrint` global - call .println / .printf as you would Serial.
class DualPrint : public Print {
public:
  size_t write(uint8_t c) override {
    Serial.write(c);
    if (c == '\n') {
      _line[_pos] = '\0';
      char tmp[600];   // room for prefix + 512-char line
      uint32_t ms = millis();
      snprintf(tmp, sizeof(tmp), "[%lu.%03lu] %s\n", ms / 1000, ms % 1000, _line);
      size_t len = strlen(tmp);
      noInterrupts();
      for (size_t i = 0; i < len; i++) {
        webLogBuf[webLogHead % WEB_LOG_SIZE] = tmp[i];
        webLogHead++;
      }
      webLogSeq++;
      interrupts();
      _pos = 0;
    } else if (c != '\r') {
      if (_pos < (int)sizeof(_line) - 1) _line[_pos++] = (char)c;
    }
    return 1;
  }
  size_t write(const uint8_t* buf, size_t size) override {
    for (size_t i = 0; i < size; i++) write(buf[i]);
    return size;
  }
private:
  char _line[512] = {};   // long help-table lines need this
  int  _pos = 0;
};
DualPrint dualPrint;

// Externals from other modes - declared so we can dump their state
extern SeqTrack    seqTracks[SEQ_TRACKS];
extern SeqStepCell seqPatterns[SEQ_PATTERNS][SEQ_TRACKS][SEQ_STEPS];
extern uint8_t     songChain[16];
extern uint8_t     songLen;
extern bool        songMode;
extern uint8_t     activePattern;
extern uint8_t     editPattern;
extern int         bpm;
extern int         swing;
extern bool        sequencerPlaying;
extern bool        sendMidiClock;
extern bool        webRunning;

// SysEx funcs (defined in midi_utils.h)
void sysexGmOn();
void sysexGm2On();
void sysexGsReset();
void sysexXgOn();
void sysexMt32Reset();
void allNotesOffAll();
void seqSaveToNVS();
void stopAllPlayingNotes();

// ---------------------------------------------------------------------------
// Output helpers
// ---------------------------------------------------------------------------
void printSep() {
  dualPrint.println(F("================================================"));
}

// Count how many seqPattern steps are active in given pattern
static int countActiveSteps(int pat) {
  int n = 0;
  for (int t = 0; t < SEQ_TRACKS; t++)
    for (int s = 0; s < SEQ_STEPS; s++)
      if (seqPatterns[pat][t][s] & 0x80) n++;
  return n;
}

static const char* moduleNameForCh(uint8_t ch) {
  // Best-guess based on typical WIDI Thru6 routing: ch10 = drumkit (any module)
  // We can't actually know which module is on which DIN out, so this is just
  // a friendly hint based on channel number.
  if (ch == 9) return "drum kit (ch10)";
  return "melodic";
}

// ---------------------------------------------------------------------------
// printConfig - dumps all NVS-stored values (sequencer + WiFi + tracks)
// ---------------------------------------------------------------------------
void printConfig() {
  printSep();
  dualPrint.println(F("  CONFIGURATION (NVS)"));
  printSep();

  // ---- WiFi credentials (from "wifi" namespace) ----
  Preferences p;
  String savedSsid, savedPwd;
  bool   haveWiFi = false;
  if (p.begin("wifi", true)) {
    savedSsid = p.getString("ssid", "");
    savedPwd  = p.getString("pwd", "");
    p.end();
    haveWiFi = (savedSsid.length() > 0);
  }
  dualPrint.println(F("  +- WiFi (NVS namespace 'wifi') ------------------+"));
  dualPrint.printf("  SSID          : %s\n", haveWiFi ? savedSsid.c_str() : "(not set)");
  dualPrint.printf("  Password      : %s\n", (haveWiFi && savedPwd.length()) ? "******** (saved)" : "(none)");
  dualPrint.println(F("  +------------------------------------------------+"));
  dualPrint.println(F(""));

  // ---- BLE config (from "ble" namespace) ----
  String bName; int bTx = 9;
  if (p.begin("ble", true)) {
    bName = p.getString("name", "CYD MIDI");
    bTx   = p.getInt("txpwr", 9);
    p.end();
  }
  dualPrint.println(F("  +- BLE MIDI (NVS namespace 'ble') ---------------+"));
  dualPrint.printf("  Device name   : %s\n", bName.length() ? bName.c_str() : "(default 'CYD MIDI')");
  dualPrint.printf("  TX power      : %d dBm\n", bTx);
  dualPrint.printf("  Service UUID  : %s\n", SERVICE_UUID);
  dualPrint.println(F("  +------------------------------------------------+"));
  dualPrint.println(F(""));

  // ---- BLE central config (from "blec" namespace) ----
  uint8_t bcMode = 0; String bcTarget;
  if (p.begin("blec", true)) {
    bcMode = p.getUChar("mode", 0);
    bcTarget = p.getString("target", "");
    p.end();
  }
  const char* mname = (bcMode == 1) ? "central" : (bcMode == 2) ? "both" : "peripheral";
  dualPrint.println(F("  +- BLE central (NVS namespace 'blec') -----------+"));
  dualPrint.printf("  Mode          : %s\n", mname);
  dualPrint.printf("  Target name   : %s\n", bcTarget.length() ? bcTarget.c_str() : "(any BLE MIDI)");
  dualPrint.println(F("  +------------------------------------------------+"));
  dualPrint.println(F(""));

  // ---- Display config (from "disp" namespace) ----
  bool dispOn = true;
  if (p.begin("disp", true)) {
    dispOn = p.getBool("on", true);
    p.end();
  }
  dualPrint.println(F("  +- Display (NVS namespace 'disp') ---------------+"));
  dualPrint.printf("  Touchscreen   : %s\n", dispOn ? "ON" : "OFF (headless mode)");
  dualPrint.println(F("  +------------------------------------------------+"));
  dualPrint.println(F(""));

  // ---- Sequencer state (from "seq" namespace) ----
  dualPrint.println(F("  +- Sequencer (NVS namespace 'seq') --------------+"));
  dualPrint.printf("  BPM           : %d\n", bpm);
  dualPrint.printf("  Swing         : %d %%\n", swing);
  dualPrint.printf("  MIDI Clock OUT: %s\n", sendMidiClock ? "enabled" : "disabled");
  dualPrint.printf("  Edit pattern  : %c\n", (char)('A' + editPattern));
  dualPrint.printf("  Song mode     : %s\n", songMode ? "ON" : "OFF");
  dualPrint.printf("  Song length   : %u slots\n", songLen);
  dualPrint.print("  Song chain    : ");
  for (int i = 0; i < 16; i++) {
    if (songChain[i] == 0xFF) dualPrint.print("- ");
    else { dualPrint.print((char)('A' + songChain[i])); dualPrint.print(' '); }
  }
  dualPrint.println();
  dualPrint.println(F("  +------------------------------------------------+"));
  dualPrint.println(F(""));

  // ---- Track config ----
  dualPrint.println(F("  +- Tracks ---------------------------------------+"));
  dualPrint.println(F("  #  Name      Ch  Note  Vel  Gate    Bank Prog  M"));
  for (int i = 0; i < SEQ_TRACKS; i++) {
    SeqTrack& t = seqTracks[i];
    char bankStr[12];
    if (t.bankMSB == 0xFF && t.bankLSB == 0xFF)
      strcpy(bankStr, "----/----");
    else
      snprintf(bankStr, sizeof(bankStr), "%3d/%3d",
               t.bankMSB == 0xFF ? -1 : t.bankMSB,
               t.bankLSB == 0xFF ? -1 : t.bankLSB);
    char progStr[8];
    if (t.program == 0xFF) strcpy(progStr, "---");
    else snprintf(progStr, sizeof(progStr), "%3d", t.program);

    dualPrint.printf("  %d  %-8s  %2u  %3u   %3u  %4u ms  %s %s   %s\n",
                     i + 1, t.name, t.channel + 1, t.baseNote, t.velocity,
                     t.gateMs, bankStr, progStr, t.muted ? "MUTE" : "  ");
  }
  dualPrint.println(F("  +------------------------------------------------+"));
  dualPrint.println(F(""));

  // ---- Pattern step counts ----
  dualPrint.println(F("  +- Pattern step usage ---------------------------+"));
  for (int p = 0; p < SEQ_PATTERNS; p++) {
    int n = countActiveSteps(p);
    dualPrint.printf("  Pattern %c     : %3d active steps (of %d)\n",
                     (char)('A' + p), n, SEQ_TRACKS * SEQ_STEPS);
  }
  dualPrint.println(F("  +------------------------------------------------+"));
  printSep();
}

// ---------------------------------------------------------------------------
// printStatus - runtime state (BLE, WiFi, web, sequencer position)
// ---------------------------------------------------------------------------
void printStatus() {
  printSep();
  dualPrint.println(F("  STATUS"));
  printSep();

  // ---- BLE MIDI ----
  dualPrint.println(F("  +- BLE MIDI -------------------------------------+"));
  dualPrint.printf("  Device name   : %s\n", bleDeviceName.c_str());
  dualPrint.printf("  TX power      : %d dBm\n", bleTxPower);
  dualPrint.printf("  Mode          : %s\n", bleModeName());
  dualPrint.printf("  Advertising   : %s\n", bleAdvActive ? "ON" : "OFF");
  dualPrint.printf("  Peripheral    : %s\n", deviceConnected ? "Connected (peer is central)" : "no peer");
  dualPrint.printf("  Central       : %s\n", bleCentralStateName());
  if (bleTargetName.length()) {
    dualPrint.printf("  Target name   : %s\n", bleTargetName.c_str());
  }
  dualPrint.printf("  Negotiated MTU: %u B  (SysEx payload: %u B/packet)\n",
                   bleMtu, (bleMtu > 23) ? (bleMtu - 3) : BLE_MIDI_PAYLOAD_MAX);
  dualPrint.println(F("  +------------------------------------------------+"));
  dualPrint.println(F(""));

  // ---- WiFi ----
  dualPrint.println(F("  +- WiFi -----------------------------------------+"));
  bool wc = (WiFi.status() == WL_CONNECTED);
  if (wc) {
    int rssi = WiFi.RSSI();
    const char* q = rssi > -50 ? "Excellent" : rssi > -65 ? "Good" : rssi > -75 ? "Fair" : "Weak";
    dualPrint.printf("  Status        : Connected  (%s, %d dBm)\n", q, rssi);
    dualPrint.printf("  SSID          : %s\n", WiFi.SSID().c_str());
    dualPrint.printf("  BSSID         : %s\n", WiFi.BSSIDstr().c_str());
    dualPrint.printf("  Channel       : %d\n", WiFi.channel());
    dualPrint.printf("  IP            : %s\n", WiFi.localIP().toString().c_str());
    dualPrint.printf("  Gateway       : %s\n", WiFi.gatewayIP().toString().c_str());
    dualPrint.printf("  DNS           : %s\n", WiFi.dnsIP().toString().c_str());
  } else {
    dualPrint.println(F("  Status        : Not connected"));
    dualPrint.println(F("  Use the WIFI mode on the touchscreen to connect."));
  }
  dualPrint.printf("  Web server    : %s\n", webRunning ? "running" : "stopped");
  if (webRunning && wc) {
    dualPrint.printf("  Web URL       : http://%s/\n", WiFi.localIP().toString().c_str());
  }
  dualPrint.println(F("  +------------------------------------------------+"));
  dualPrint.println(F(""));

  // ---- Sequencer runtime ----
  dualPrint.println(F("  +- Sequencer runtime ----------------------------+"));
  dualPrint.printf("  Playing       : %s\n", sequencerPlaying ? "YES" : "NO");
  dualPrint.printf("  BPM           : %d\n", bpm);
  dualPrint.printf("  Active pattern: %c  (edit: %c)\n",
                   (char)('A' + activePattern), (char)('A' + editPattern));
  dualPrint.printf("  Song mode     : %s\n", songMode ? "ON" : "OFF");
  for (int i = 0; i < SEQ_TRACKS; i++) {
    SeqTrack& t = seqTracks[i];
    dualPrint.printf("  Track %d %-8s ch%2u  note %3u  %s\n",
                     i + 1, t.name, t.channel + 1, t.baseNote,
                     t.muted ? "[MUTED]" : "");
  }
  dualPrint.println(F("  +------------------------------------------------+"));
  dualPrint.println(F(""));

  // ---- System ----
  dualPrint.println(F("  +- System ---------------------------------------+"));
  dualPrint.printf("  Touchscreen   : %s\n", displayEnabled ? "ON" : "OFF (headless)");
  dualPrint.printf("  Free heap     : %lu B\n", (unsigned long)ESP.getFreeHeap());
  dualPrint.printf("  Min free heap : %lu B  (lifetime low-water)\n", (unsigned long)ESP.getMinFreeHeap());
  dualPrint.printf("  Uptime        : %lu s\n", millis() / 1000);
  dualPrint.printf("  CPU freq      : %u MHz\n", getCpuFrequencyMhz());
  dualPrint.printf("  Flash size    : %u MB\n", ESP.getFlashChipSize() / (1024 * 1024));
  dualPrint.printf("  SDK version   : %s\n", ESP.getSdkVersion());
  dualPrint.println(F("  +------------------------------------------------+"));
  printSep();
}

// ---------------------------------------------------------------------------
// printHelp - serial command reference
// ---------------------------------------------------------------------------
void printHelp() {
  printSep();
  dualPrint.println(F("  COMMANDS"));
  printSep();
  dualPrint.println(F("  +- Information ----------------------------------+"));
  dualPrint.println(F("  help                   Show this help"));
  dualPrint.println(F("  status                 Show runtime status"));
  dualPrint.println(F("  show config            Show configuration stored in NVS"));
  dualPrint.println(F("  show tracks            Show all 8 track parameters"));
  dualPrint.println(F("  show pattern <A-D>     Show pattern step grid"));
  dualPrint.println(F("  show song              Show song chain"));
  dualPrint.println(F("  +------------------------------------------------+"));
  dualPrint.println(F(""));
  dualPrint.println(F("  +- Sequencer transport --------------------------+"));
  dualPrint.println(F("  play                   Start sequencer"));
  dualPrint.println(F("  stop                   Stop sequencer"));
  dualPrint.println(F("  panic                  All Notes Off on all 16 channels"));
  dualPrint.println(F("  save                   Save sequencer state to NVS"));
  dualPrint.println(F("  +------------------------------------------------+"));
  dualPrint.println(F(""));
  dualPrint.println(F("  +- Sequencer settings ---------------------------+"));
  dualPrint.println(F("  set bpm <40-240>           Set tempo"));
  dualPrint.println(F("  set swing <0-30>           Set swing %"));
  dualPrint.println(F("  set clock on|off           Enable MIDI Clock OUT (24 PPQN)"));
  dualPrint.println(F("  set pattern <A|B|C|D>      Switch edited/active pattern"));
  dualPrint.println(F("  set songmode on|off        Enable song mode"));
  dualPrint.println(F("  +------------------------------------------------+"));
  dualPrint.println(F(""));
  dualPrint.println(F("  +- Track configuration --------------------------+"));
  dualPrint.println(F("  set track <1-8> name <txt>     Track name (max 8 chars)"));
  dualPrint.println(F("  set track <1-8> channel <1-16> MIDI channel"));
  dualPrint.println(F("  set track <1-8> note <0-127>   Base MIDI note number"));
  dualPrint.println(F("  set track <1-8> velocity <1-127>  Default velocity"));
  dualPrint.println(F("  set track <1-8> gate <20-4000> Gate length in ms"));
  dualPrint.println(F("  set track <1-8> bankmsb <-1..127>  Bank Select MSB (-1 = off)"));
  dualPrint.println(F("  set track <1-8> banklsb <-1..127>  Bank Select LSB (-1 = off)"));
  dualPrint.println(F("  set track <1-8> program <-1..127>  Program Change (-1 = off)"));
  dualPrint.println(F("  set track <1-8> mute on|off    Mute the track"));
  dualPrint.println(F("  set track <1-8> standard <std> MIDI standard: gm|gm2|xg|gs|mt32|none"));
  dualPrint.println(F("  set track <1-8> volume <-1..127>  Init Volume CC#7 (-1 = off)"));
  dualPrint.println(F("  set track <1-8> pan <-1..127>     Init Pan CC#10 (-1 = off)"));
  dualPrint.println(F("  set track <1-8> reverb <-1..127>  Init Reverb CC#91 (-1 = off)"));
  dualPrint.println(F("  set track <1-8> chorus <-1..127>  Init Chorus CC#93 (-1 = off)"));
  dualPrint.println(F("  +------------------------------------------------+"));
  dualPrint.println(F(""));
  dualPrint.println(F("  +- Step editor ----------------------------------+"));
  dualPrint.println(F("  step <pat> <trk> <step> on [vel]   Activate step (vel 1-127)"));
  dualPrint.println(F("  step <pat> <trk> <step> off        Clear step"));
  dualPrint.println(F("  pattern clear <A-D>        Clear all steps in a pattern"));
  dualPrint.println(F("  pattern copy <A-D> to <A-D>   Copy pattern"));
  dualPrint.println(F("  +------------------------------------------------+"));
  dualPrint.println(F(""));
  dualPrint.println(F("  +- Song chain editor ----------------------------+"));
  dualPrint.println(F("  song set <slot 1-16> <A-D>     Assign pattern to slot"));
  dualPrint.println(F("  song clear <slot 1-16>     Empty a slot"));
  dualPrint.println(F("  song reset                 Clear entire song chain"));
  dualPrint.println(F("  +------------------------------------------------+"));
  dualPrint.println(F(""));
  dualPrint.println(F("  +- SysEx -----------------------------------------+"));
  dualPrint.println(F("  sysex gm               Send GM On"));
  dualPrint.println(F("  sysex gm2              Send GM2 On"));
  dualPrint.println(F("  sysex gs               Send Roland GS Reset (SC-55/SC-88)"));
  dualPrint.println(F("  sysex xg               Send Yamaha XG On (MU2000ex)"));
  dualPrint.println(F("  sysex mt32             Send Roland MT-32 reset"));
  dualPrint.println(F("  sysex all              Send all four resets sequentially"));
  dualPrint.println(F("  cc <ch 1-16> <cc 0-127> <val 0-127>  Send a Control Change"));
  dualPrint.println(F("  pc <ch 1-16> <pc 0-127>    Send a Program Change"));
  dualPrint.println(F("  note <ch 1-16> <note 0-127> <vel> [ms]   Play a test note"));
  dualPrint.println(F("  +------------------------------------------------+"));
  dualPrint.println(F(""));
  dualPrint.println(F("  +- WiFi ------------------------------------------+"));
  dualPrint.println(F("  wifi status            Show WiFi connection details"));
  dualPrint.println(F("  wifi scan              Scan for available networks"));
  dualPrint.println(F("  wifi connect           Reconnect to saved network"));
  dualPrint.println(F("  wifi disconnect        Disconnect from WiFi"));
  dualPrint.println(F("  wifi forget            Erase saved WiFi credentials"));
  dualPrint.println(F("  set wifi-ssid <name>   Set WiFi SSID"));
  dualPrint.println(F("  set wifi-pass <pwd>    Set WiFi password"));
  dualPrint.println(F("  set wifi-save          Save current SSID/password and connect"));
  dualPrint.println(F("  +------------------------------------------------+"));
  dualPrint.println(F(""));
  dualPrint.println(F("  +- BLE MIDI --------------------------------------+"));
  dualPrint.println(F("  ble status             Show BLE connection details"));
  dualPrint.println(F("  ble adv on|off         Start/stop BLE advertising"));
  dualPrint.println(F("  ble disconnect         Disconnect current BLE peer"));
  dualPrint.println(F("  ble unbond             Erase all BLE bonded peers"));
  dualPrint.println(F("  ble restart            Restart adv (apply name change)"));
  dualPrint.println(F("  ble scan               Scan for nearby BLE MIDI peripherals"));
  dualPrint.println(F("  ble connect            Connect (as central) to last-found target"));
  dualPrint.println(F("  ble central status     Show central-mode state"));
  dualPrint.println(F("  set ble-name <n>       BLE device name (max 28 chars)"));
  dualPrint.println(F("  set ble-tx <-12..9>    BLE TX power in dBm"));
  dualPrint.println(F("  set ble-mode peripheral|central|both"));
  dualPrint.println(F("                         peripheral: WIDI connects to us (default)"));
  dualPrint.println(F("                         central:    we connect to WIDI"));
  dualPrint.println(F("                         both:       advertise + auto-scan"));
  dualPrint.println(F("  set ble-target <name>  Preferred peripheral name (default: any BLE MIDI)"));
  dualPrint.println(F("  +------------------------------------------------+"));
  dualPrint.println(F(""));
  dualPrint.println(F("  +- Display (touchscreen power) ------------------+"));
  dualPrint.println(F("  set display on|off     Turn touchscreen on/off (NVS, persists)"));
  dualPrint.println(F("                         OFF = headless mode (BLE/CLI/web still work)"));
  dualPrint.println(F("  +------------------------------------------------+"));
  dualPrint.println(F(""));
  dualPrint.println(F("  +- Module patches (preset picker) ---------------+"));
  dualPrint.println(F("  modules                List supported modules"));
  dualPrint.println(F("  patches list <module>  List patches for module"));
  dualPrint.println(F("                         module: mt32 sc55 sc88 mu2000"));
  dualPrint.println(F("  patch <module> <idx> ch <1-16>     Send Bank+PC to channel"));
  dualPrint.println(F("  patch <module> <idx> track <1-8>   Assign to track (saves Bank/PC)"));
  dualPrint.println(F("  +------------------------------------------------+"));
  dualPrint.println(F(""));
  dualPrint.println(F("  +- System ----------------------------------------+"));
  dualPrint.println(F("  mode <name>            Switch touchscreen view"));
  dualPrint.println(F("                         (menu, seq, mods, wifi, keys,"));
  dualPrint.println(F("                          arp, chord, grid, xy, lfo,"));
  dualPrint.println(F("                          rng, zen, drop)"));
  dualPrint.println(F("  reboot                 Restart the ESP32"));
  dualPrint.println(F("  clear config           Wipe ALL NVS settings (factory reset)"));
  dualPrint.println(F("  clear seq              Wipe sequencer NVS only"));
  dualPrint.println(F("  clear wifi             Wipe WiFi credentials only"));
  dualPrint.println(F("  clear ble              Wipe BLE config NVS only"));
  dualPrint.println(F("  heap                   Show heap statistics"));
  dualPrint.println(F("  +------------------------------------------------+"));
  printSep();
}

// ---------------------------------------------------------------------------
// processCommand - Serial / web console parser
// ---------------------------------------------------------------------------
extern int  stepInterval;
extern void recalcStepInterval();
extern void sendNoteOn(uint8_t ch, uint8_t note, uint8_t vel);
extern void sendNoteOff(uint8_t ch, uint8_t note, uint8_t vel);
extern void sendCC(uint8_t ch, uint8_t cc, uint8_t val);
extern void sendPC(uint8_t ch, uint8_t pc);

// Tokenizer helper: split off the next word
static String popToken(String& s) {
  s.trim();
  int sp = s.indexOf(' ');
  String tok;
  if (sp < 0) { tok = s; s = ""; }
  else { tok = s.substring(0, sp); s = s.substring(sp + 1); s.trim(); }
  return tok;
}
static bool parseOnOff(const String& v) {
  return v.equalsIgnoreCase("on") || v == "1" || v.equalsIgnoreCase("yes")
      || v.equalsIgnoreCase("true") || v.equalsIgnoreCase("enable");
}

// Pattern letter A-D -> 0..3, returns -1 on error
static int parsePatternLetter(const String& s) {
  if (s.length() != 1) return -1;
  char c = s[0];
  if (c >= 'a' && c <= 'd') c -= 32;
  if (c >= 'A' && c <= 'D') return c - 'A';
  return -1;
}

// "show pattern A" - print step grid
static void showPattern(int p) {
  if (p < 0 || p >= SEQ_PATTERNS) {
    dualPrint.println(F("[ERR] Pattern must be A, B, C or D."));
    return;
  }
  dualPrint.printf("Pattern %c step grid (1=on, .=off)\n", (char)('A' + p));
  dualPrint.print(F("       1   5   9   13  17  21  25  29  33  37  41  45  49  53  57  61\n"));
  for (int t = 0; t < SEQ_TRACKS; t++) {
    dualPrint.printf("  T%d %-4s ", t + 1, seqTracks[t].name);
    for (int s = 0; s < SEQ_STEPS; s++) {
      bool on = (seqPatterns[p][t][s] & 0x80) != 0;
      dualPrint.print(on ? "1" : ".");
      if (s % 4 == 3) dualPrint.print(" ");
    }
    dualPrint.println();
  }
}

// "show song"
static void showSong() {
  dualPrint.print(F("Song chain: "));
  for (int i = 0; i < 16; i++) {
    if (songChain[i] == 0xFF) dualPrint.print(F("- "));
    else { dualPrint.print((char)('A' + songChain[i])); dualPrint.print(' '); }
  }
  dualPrint.printf("\nSong length: %u, mode: %s\n", songLen, songMode ? "ON" : "OFF");
}

// "set track <i> <key> <value>"
static void cmdSetTrack(String args) {
  String idxStr = popToken(args);
  int i = idxStr.toInt() - 1;
  if (i < 0 || i >= SEQ_TRACKS) {
    dualPrint.println(F("[ERR] Track must be 1..8."));
    return;
  }
  String key = popToken(args);
  String val = args; val.trim();
  if (!key.length() || !val.length()) {
    dualPrint.println(F("[ERR] Usage: set track <1-8> <key> <value>"));
    return;
  }
  SeqTrack& t = seqTracks[i];

  if (key.equalsIgnoreCase("name")) {
    val = val.substring(0, 8);
    strncpy(t.name, val.c_str(), 8);
    t.name[8] = 0;
    dualPrint.printf("[OK] Track %d name = '%s'\n", i + 1, t.name);
  }
  else if (key.equalsIgnoreCase("channel")) {
    int v = val.toInt();
    if (v < 1 || v > 16) { dualPrint.println(F("[ERR] Channel 1..16.")); return; }
    t.channel = v - 1;
    dualPrint.printf("[OK] Track %d channel = %d\n", i + 1, v);
  }
  else if (key.equalsIgnoreCase("note")) {
    int v = val.toInt();
    if (v < 0 || v > 127) { dualPrint.println(F("[ERR] Note 0..127.")); return; }
    t.baseNote = v;
    dualPrint.printf("[OK] Track %d baseNote = %d\n", i + 1, v);
  }
  else if (key.equalsIgnoreCase("velocity") || key.equalsIgnoreCase("vel")) {
    int v = val.toInt();
    if (v < 1 || v > 127) { dualPrint.println(F("[ERR] Velocity 1..127.")); return; }
    t.velocity = v;
    dualPrint.printf("[OK] Track %d velocity = %d\n", i + 1, v);
  }
  else if (key.equalsIgnoreCase("gate")) {
    int v = val.toInt();
    if (v < 20 || v > 4000) { dualPrint.println(F("[ERR] Gate 20..4000 ms.")); return; }
    t.gateMs = v;
    dualPrint.printf("[OK] Track %d gate = %d ms\n", i + 1, v);
  }
  else if (key.equalsIgnoreCase("bankmsb")) {
    int v = val.toInt();
    if (v < -1 || v > 127) { dualPrint.println(F("[ERR] BankMSB -1..127.")); return; }
    t.bankMSB = (v < 0) ? 0xFF : v;
    dualPrint.printf("[OK] Track %d bankMSB = %s\n", i + 1, v < 0 ? "(off)" : String(v).c_str());
  }
  else if (key.equalsIgnoreCase("banklsb")) {
    int v = val.toInt();
    if (v < -1 || v > 127) { dualPrint.println(F("[ERR] BankLSB -1..127.")); return; }
    t.bankLSB = (v < 0) ? 0xFF : v;
    dualPrint.printf("[OK] Track %d bankLSB = %s\n", i + 1, v < 0 ? "(off)" : String(v).c_str());
  }
  else if (key.equalsIgnoreCase("program") || key.equalsIgnoreCase("pc")) {
    int v = val.toInt();
    if (v < -1 || v > 127) { dualPrint.println(F("[ERR] Program -1..127.")); return; }
    t.program = (v < 0) ? 0xFF : v;
    dualPrint.printf("[OK] Track %d program = %s\n", i + 1, v < 0 ? "(off)" : String(v).c_str());
  }
  else if (key.equalsIgnoreCase("mute")) {
    t.muted = parseOnOff(val);
    dualPrint.printf("[OK] Track %d muted = %s\n", i + 1, t.muted ? "ON" : "OFF");
  }
  else if (key.equalsIgnoreCase("standard") || key.equalsIgnoreCase("std")) {
    String v = val; v.toLowerCase();
    uint8_t s = MSTD_NONE;
    if      (v == "gm")    s = MSTD_GM;
    else if (v == "gm2")   s = MSTD_GM2;
    else if (v == "xg")    s = MSTD_XG;
    else if (v == "gs")    s = MSTD_GS;
    else if (v == "mt32" || v == "mt-32") s = MSTD_MT32;
    else if (v == "none" || v == "off")   s = MSTD_NONE;
    else { dualPrint.println(F("[ERR] standard: gm|gm2|xg|gs|mt32|none")); return; }
    seqTrackStandard[i] = s;
    dualPrint.printf("[OK] Track %d standard = %s\n", i + 1, v.c_str());
  }
  else if (key.equalsIgnoreCase("volume") || key.equalsIgnoreCase("vol")) {
    int v = val.toInt();
    if (v < -1 || v > 127) { dualPrint.println(F("[ERR] Volume -1..127.")); return; }
    seqTrackInitVolume[i] = (v < 0) ? 0xFF : v;
    dualPrint.printf("[OK] Track %d init volume = %s\n", i + 1, v < 0 ? "(off)" : String(v).c_str());
  }
  else if (key.equalsIgnoreCase("pan")) {
    int v = val.toInt();
    if (v < -1 || v > 127) { dualPrint.println(F("[ERR] Pan -1..127.")); return; }
    seqTrackInitPan[i] = (v < 0) ? 0xFF : v;
    dualPrint.printf("[OK] Track %d init pan = %s\n", i + 1, v < 0 ? "(off)" : String(v).c_str());
  }
  else if (key.equalsIgnoreCase("reverb")) {
    int v = val.toInt();
    if (v < -1 || v > 127) { dualPrint.println(F("[ERR] Reverb -1..127.")); return; }
    seqTrackInitReverb[i] = (v < 0) ? 0xFF : v;
    dualPrint.printf("[OK] Track %d init reverb = %s\n", i + 1, v < 0 ? "(off)" : String(v).c_str());
  }
  else if (key.equalsIgnoreCase("chorus")) {
    int v = val.toInt();
    if (v < -1 || v > 127) { dualPrint.println(F("[ERR] Chorus -1..127.")); return; }
    seqTrackInitChorus[i] = (v < 0) ? 0xFF : v;
    dualPrint.printf("[OK] Track %d init chorus = %s\n", i + 1, v < 0 ? "(off)" : String(v).c_str());
  }
  else {
    dualPrint.printf("[ERR] Unknown track key '%s'. See 'help'.\n", key.c_str());
  }
}

// ---------------------------------------------------------------------------
// BLE helpers (NimBLE)
// ---------------------------------------------------------------------------
static void bleApplyTxPower(int dbm) {
  // NimBLE: setPower takes int8_t in dBm directly, range -12..+9.
  if (dbm < -12) dbm = -12;
  if (dbm >   9) dbm =   9;
  NimBLEDevice::setPower(dbm);
}

static void bleSaveConfig() {
  Preferences p;
  if (p.begin("ble", false)) {
    p.putString("name", bleDeviceName);
    p.putInt("txpwr",  bleTxPower);
    p.end();
  }
}

static void bleStopAdv() {
  if (pBleAdvertising && bleAdvActive) {
    pBleAdvertising->stop();
    bleAdvActive = false;
  }
}
static void bleStartAdv() {
  if (pBleAdvertising && !bleAdvActive) {
    pBleAdvertising->start();
    bleAdvActive = true;
  }
}
// Restart advertising with current bleDeviceName
static void bleRestartAdv() {
  if (!pBleAdvertising) return;
  pBleAdvertising->stop();
  delay(50);
  // NimBLE: setName takes std::string/const char*, applies to advertising.
  // Note: device name set at NimBLEDevice::init() is also still active.
  pBleAdvertising->setName(bleDeviceName.c_str());
  pBleAdvertising->start();
  bleAdvActive = true;
}

// ---------------------------------------------------------------------------
// Module name parser  ("mt32" -> MOD_MT32, etc.)
// ---------------------------------------------------------------------------
static int parseModuleName(const String& s) {
  String n = s; n.toLowerCase();
  if (n == "mt32" || n == "mt-32" || n == "mt")     return MOD_MT32;
  if (n == "sc55" || n == "sc-55" || n == "sc-55mk2") return MOD_SC55;
  if (n == "sc88" || n == "sc-88" || n == "sc-88pro") return MOD_SC88;
  if (n == "mu2000" || n == "mu" || n == "mu2000ex") return MOD_MU2000;
  return -1;
}

// Internal implementation - the user-facing wrapper sets uiDirty afterwards
static void _processCommandImpl(String& line) {
  line.trim();
  if (!line.length()) return;
  dualPrint.printf("> %s\n", line.c_str());

  String l = line;  // working copy
  String head = popToken(l);
  String headLow = head; headLow.toLowerCase();

  // ---- Information ----
  if (headLow == "help")     { printHelp();   return; }
  if (headLow == "status")   { printStatus(); return; }
  if (headLow == "show") {
    String what = popToken(l);
    if (what.equalsIgnoreCase("config"))  { printConfig(); return; }
    if (what.equalsIgnoreCase("tracks")) {
      // Re-print just the track table from printConfig
      dualPrint.println(F("  #  Name      Ch  Note  Vel  Gate    Bank Prog  M"));
      for (int i = 0; i < SEQ_TRACKS; i++) {
        SeqTrack& t = seqTracks[i];
        char b[16];
        if (t.bankMSB == 0xFF && t.bankLSB == 0xFF) strcpy(b, "----/----");
        else snprintf(b, sizeof(b), "%3d/%3d",
                      t.bankMSB == 0xFF ? -1 : t.bankMSB,
                      t.bankLSB == 0xFF ? -1 : t.bankLSB);
        char pc[8];
        if (t.program == 0xFF) strcpy(pc, "---");
        else snprintf(pc, sizeof(pc), "%3d", t.program);
        dualPrint.printf("  %d  %-8s  %2u  %3u   %3u  %4u ms  %s %s   %s\n",
                         i + 1, t.name, t.channel + 1, t.baseNote, t.velocity,
                         t.gateMs, b, pc, t.muted ? "MUTE" : "  ");
      }
      return;
    }
    if (what.equalsIgnoreCase("pattern")) {
      int p = parsePatternLetter(popToken(l));
      showPattern(p);
      return;
    }
    if (what.equalsIgnoreCase("song")) { showSong(); return; }
    dualPrint.println(F("[ERR] Usage: show {config|tracks|pattern <A-D>|song}"));
    return;
  }

  // ---- Transport ----
  if (headLow == "play") {
    sequencerPlaying = true;
    dualPrint.println(F("[OK] Sequencer started."));
    return;
  }
  if (headLow == "stop") {
    sequencerPlaying = false;
    stopAllPlayingNotes();
    dualPrint.println(F("[OK] Sequencer stopped."));
    return;
  }
  if (headLow == "panic") {
    sequencerPlaying = false;
    stopAllPlayingNotes();
    allNotesOffAll();
    dualPrint.println(F("[OK] PANIC - all notes off on every channel."));
    return;
  }
  if (headLow == "save") {
    seqSaveToNVS();
    dualPrint.println(F("[OK] Sequencer state saved to NVS."));
    return;
  }

  // ---- Step editor: step <pat> <trk> <step> on [vel] | off ----
  if (headLow == "step") {
    int p = parsePatternLetter(popToken(l));
    int t = popToken(l).toInt() - 1;
    int s = popToken(l).toInt() - 1;
    String act = popToken(l); act.toLowerCase();
    if (p < 0 || t < 0 || t >= SEQ_TRACKS || s < 0 || s >= SEQ_STEPS) {
      dualPrint.println(F("[ERR] Usage: step <A-D> <track 1-8> <step 1-64> on|off [vel]"));
      return;
    }
    if (act == "off") {
      seqPatterns[p][t][s] = 0;
      dualPrint.printf("[OK] Step %c/%d/%d cleared.\n", (char)('A' + p), t + 1, s + 1);
    } else if (act == "on") {
      int vel = popToken(l).toInt();
      if (vel <= 0) vel = seqTracks[t].velocity;
      if (vel > 127) vel = 127;
      seqPatterns[p][t][s] = 0x80 | (vel & 0x7F);
      dualPrint.printf("[OK] Step %c/%d/%d ON velocity %d.\n", (char)('A' + p), t + 1, s + 1, vel);
    } else {
      dualPrint.println(F("[ERR] Action must be 'on' or 'off'."));
    }
    return;
  }

  // ---- Pattern: clear / copy ----
  if (headLow == "pattern") {
    String sub = popToken(l);
    if (sub.equalsIgnoreCase("clear")) {
      int p = parsePatternLetter(popToken(l));
      if (p < 0) { dualPrint.println(F("[ERR] Pattern A-D required.")); return; }
      memset(seqPatterns[p], 0, sizeof(seqPatterns[p]));
      dualPrint.printf("[OK] Pattern %c cleared.\n", (char)('A' + p));
      return;
    }
    if (sub.equalsIgnoreCase("copy")) {
      int src = parsePatternLetter(popToken(l));
      String to = popToken(l);   // expected literal "to"
      int dst = parsePatternLetter(popToken(l));
      if (src < 0 || dst < 0 || src == dst) {
        dualPrint.println(F("[ERR] Usage: pattern copy <A-D> to <A-D>"));
        return;
      }
      memcpy(seqPatterns[dst], seqPatterns[src], sizeof(seqPatterns[src]));
      dualPrint.printf("[OK] Pattern %c -> %c copied.\n", (char)('A' + src), (char)('A' + dst));
      return;
    }
    dualPrint.println(F("[ERR] Usage: pattern {clear <A-D> | copy <A-D> to <A-D>}"));
    return;
  }

  // ---- Song chain ----
  if (headLow == "song") {
    String sub = popToken(l);
    if (sub.equalsIgnoreCase("set")) {
      int slot = popToken(l).toInt() - 1;
      int p    = parsePatternLetter(popToken(l));
      if (slot < 0 || slot >= 16 || p < 0) {
        dualPrint.println(F("[ERR] Usage: song set <1-16> <A-D>"));
        return;
      }
      songChain[slot] = p;
      songLen = 0;
      for (int k = 0; k < 16; k++) if (songChain[k] != 0xFF) songLen = k + 1;
      dualPrint.printf("[OK] Song slot %d = %c (length now %d)\n", slot + 1, (char)('A' + p), songLen);
      return;
    }
    if (sub.equalsIgnoreCase("clear")) {
      int slot = popToken(l).toInt() - 1;
      if (slot < 0 || slot >= 16) { dualPrint.println(F("[ERR] Slot 1..16.")); return; }
      songChain[slot] = 0xFF;
      songLen = 0;
      for (int k = 0; k < 16; k++) if (songChain[k] != 0xFF) songLen = k + 1;
      if (songLen == 0) songLen = 1;
      dualPrint.printf("[OK] Song slot %d cleared.\n", slot + 1);
      return;
    }
    if (sub.equalsIgnoreCase("reset")) {
      for (int k = 0; k < 16; k++) songChain[k] = 0xFF;
      songChain[0] = 0;
      songLen = 1;
      dualPrint.println(F("[OK] Song chain reset to A."));
      return;
    }
    dualPrint.println(F("[ERR] Usage: song {set <1-16> <A-D> | clear <1-16> | reset}"));
    return;
  }

  // ---- SET: dispatch to subsystems ----
  if (headLow == "set") {
    String key = popToken(l);
    String keyLow = key; keyLow.toLowerCase();

    if (keyLow == "track")    { cmdSetTrack(l); return; }

    if (keyLow == "bpm") {
      int v = l.toInt();
      if (v < 40 || v > 240) { dualPrint.println(F("[ERR] BPM 40..240.")); return; }
      bpm = v; recalcStepInterval();
      dualPrint.printf("[OK] BPM = %d\n", bpm);
      return;
    }
    if (keyLow == "swing") {
      int v = l.toInt();
      if (v < 0 || v > 30) { dualPrint.println(F("[ERR] Swing 0..30.")); return; }
      swing = v;
      dualPrint.printf("[OK] Swing = %d %%\n", swing);
      return;
    }
    if (keyLow == "clock") {
      sendMidiClock = parseOnOff(l);
      dualPrint.printf("[OK] MIDI Clock OUT = %s\n", sendMidiClock ? "ON" : "OFF");
      return;
    }
    if (keyLow == "pattern") {
      int p = parsePatternLetter(l);
      if (p < 0) { dualPrint.println(F("[ERR] Pattern A-D required.")); return; }
      editPattern = p;
      if (!sequencerPlaying || !songMode) activePattern = p;
      dualPrint.printf("[OK] Pattern = %c\n", (char)('A' + p));
      return;
    }
    if (keyLow == "songmode") {
      songMode = parseOnOff(l);
      dualPrint.printf("[OK] Song mode = %s\n", songMode ? "ON" : "OFF");
      return;
    }
    if (keyLow == "wifi-ssid") {
      Preferences p;
      if (p.begin("wifi", false)) {
        p.putString("ssid", l);
        p.end();
        dualPrint.printf("[OK] WiFi SSID saved: %s\n", l.c_str());
        dualPrint.println(F("[INFO] Use 'wifi connect' or 'set wifi-save' to apply."));
      }
      return;
    }
    if (keyLow == "wifi-pass") {
      Preferences p;
      if (p.begin("wifi", false)) {
        p.putString("pwd", l);
        p.end();
        dualPrint.println(F("[OK] WiFi password saved (use 'wifi connect' to apply)."));
      }
      return;
    }
    if (keyLow == "wifi-save") {
      // Reconnect using saved creds
      Preferences p;
      String s, w;
      if (p.begin("wifi", true)) {
        s = p.getString("ssid", "");
        w = p.getString("pwd", "");
        p.end();
      }
      if (!s.length()) { dualPrint.println(F("[ERR] No SSID saved.")); return; }
      WiFi.disconnect(); delay(100);
      WiFi.mode(WIFI_STA);
      WiFi.setSleep(false);
      WiFi.begin(s.c_str(), w.c_str());
      dualPrint.printf("[INFO] Connecting to '%s'...\n", s.c_str());
      return;
    }
    if (keyLow == "ble-name") {
      l.trim();
      if (l.length() == 0) { dualPrint.println(F("[ERR] Empty name.")); return; }
      if (l.length() > 28) l = l.substring(0, 28);
      bleDeviceName = l;
      bleSaveConfig();
      dualPrint.printf("[OK] BLE name saved: '%s'\n", bleDeviceName.c_str());
      dualPrint.println(F("[INFO] Run 'ble restart' to broadcast the new name, or 'reboot' to fully apply."));
      return;
    }
    if (keyLow == "ble-tx") {
      int v = l.toInt();
      if (v < -12 || v > 9) { dualPrint.println(F("[ERR] BLE TX -12..9 dBm.")); return; }
      bleTxPower = v;
      bleApplyTxPower(bleTxPower);
      bleSaveConfig();
      dualPrint.printf("[OK] BLE TX power = %d dBm\n", bleTxPower);
      return;
    }
    if (keyLow == "ble-mode") {
      String v = l; v.toLowerCase();
      uint8_t newMode = 255;
      if (v == "peripheral" || v == "p" || v == "0") newMode = 0;
      else if (v == "central" || v == "c" || v == "1") newMode = 1;
      else if (v == "both" || v == "b" || v == "dual" || v == "2") newMode = 2;
      if (newMode == 255) {
        dualPrint.println(F("[ERR] Usage: set ble-mode peripheral|central|both"));
        return;
      }
      bleMode = newMode;
      bleCentralSaveConfig();
      // If switching to peripheral-only, drop any active central conn
      if (bleMode == 0 && bleCentralState != BCS_IDLE) bleCentralDisconnect();
      // If turning off advertising in central mode, optionally stop adv
      // (we leave advertising on for "both" mode and on for "peripheral" only)
      dualPrint.printf("[OK] BLE mode = %s\n", bleModeName());
      if (bleMode == 1 || bleMode == 2) {
        dualPrint.println(F("[INFO] Use 'ble scan' or 'ble connect' to find/attach to a peripheral."));
      }
      return;
    }
    if (keyLow == "ble-target") {
      bleTargetName = l;
      bleCentralSaveConfig();
      dualPrint.printf("[OK] BLE target name = '%s' (empty = any BLE MIDI)\n", bleTargetName.c_str());
      return;
    }
    if (keyLow == "display") {
      bool on = parseOnOff(l);
      displayEnabled = on;
      // Power the backlight directly. setBacklight is in the .ino file but we
      // can drive GPIO 21 (CYD backlight) from anywhere.
      pinMode(21, OUTPUT);
      digitalWrite(21, on ? HIGH : LOW);
      Preferences p;
      if (p.begin("disp", false)) { p.putBool("on", on); p.end(); }
      dualPrint.printf("[OK] Display = %s\n", on ? "ON" : "OFF (headless mode)");
      if (on) {
        // Force redraw of current screen since draw* funcs were no-ops while OFF
        uiDirty = true;
      }
      return;
    }
    dualPrint.printf("[ERR] Unknown set key '%s'. See 'help'.\n", key.c_str());
    return;
  }

  // ---- Direct MIDI ----
  if (headLow == "cc") {
    int ch = popToken(l).toInt() - 1;
    int cc = popToken(l).toInt();
    int vv = popToken(l).toInt();
    if (ch < 0 || ch > 15 || cc < 0 || cc > 127 || vv < 0 || vv > 127) {
      dualPrint.println(F("[ERR] Usage: cc <ch 1-16> <cc 0-127> <val 0-127>"));
      return;
    }
    sendCC(ch, cc, vv);
    dualPrint.printf("[OK] CC ch%d #%d = %d\n", ch + 1, cc, vv);
    return;
  }
  if (headLow == "pc") {
    int ch = popToken(l).toInt() - 1;
    int pc = popToken(l).toInt();
    if (ch < 0 || ch > 15 || pc < 0 || pc > 127) {
      dualPrint.println(F("[ERR] Usage: pc <ch 1-16> <pc 0-127>"));
      return;
    }
    sendPC(ch, pc);
    dualPrint.printf("[OK] PC ch%d = %d\n", ch + 1, pc);
    return;
  }
  if (headLow == "note") {
    int ch  = popToken(l).toInt() - 1;
    int n   = popToken(l).toInt();
    int vel = popToken(l).toInt();
    int ms  = l.length() ? l.toInt() : 200;
    if (ch < 0 || ch > 15 || n < 0 || n > 127 || vel < 1 || vel > 127) {
      dualPrint.println(F("[ERR] Usage: note <ch 1-16> <note 0-127> <vel 1-127> [ms]"));
      return;
    }
    if (ms < 10) ms = 10; if (ms > 4000) ms = 4000;
    sendNoteOn(ch, n, vel);
    delay(ms);
    sendNoteOff(ch, n, 0);
    dualPrint.printf("[OK] Note ch%d %d vel %d for %d ms\n", ch + 1, n, vel, ms);
    return;
  }

  // ---- SysEx ----
  if (headLow == "sysex") {
    String w = popToken(l); w.toLowerCase();
    if      (w == "gm")   { sysexGmOn();      dualPrint.println(F("[OK] GM On sent."));      return; }
    else if (w == "gm2")  { sysexGm2On();     dualPrint.println(F("[OK] GM2 On sent."));     return; }
    else if (w == "gs")   { sysexGsReset();   dualPrint.println(F("[OK] GS Reset sent."));   return; }
    else if (w == "xg")   { sysexXgOn();      dualPrint.println(F("[OK] XG On sent."));      return; }
    else if (w == "mt32") { sysexMt32Reset(); dualPrint.println(F("[OK] MT-32 Reset sent.")); return; }
    else if (w == "all") {
      dualPrint.println(F("[INFO] Sending GM On + GS Reset + XG On + MT-32 Reset (60ms gap)..."));
      sysexGmOn();    delay(60);
      sysexGsReset(); delay(60);
      sysexXgOn();    delay(60);
      sysexMt32Reset();
      dualPrint.println(F("[OK] All Init complete."));
      return;
    }
    dualPrint.println(F("[ERR] Usage: sysex {gm|gm2|gs|xg|mt32|all}"));
    return;
  }

  // ---- WiFi ----
  if (headLow == "wifi") {
    String w = popToken(l); w.toLowerCase();
    if (w == "status") {
      if (WiFi.status() == WL_CONNECTED) {
        dualPrint.printf("[WiFi] Connected to %s, IP %s, RSSI %d dBm, Ch %d\n",
                         WiFi.SSID().c_str(), WiFi.localIP().toString().c_str(),
                         WiFi.RSSI(), WiFi.channel());
      } else {
        dualPrint.println(F("[WiFi] Not connected."));
      }
      return;
    }
    if (w == "scan") {
      dualPrint.println(F("[WiFi] Scanning (this blocks for ~3 seconds)..."));
      int n = WiFi.scanNetworks();
      dualPrint.printf("[WiFi] %d networks found:\n", n);
      for (int i = 0; i < n; i++) {
        dualPrint.printf("  %2d. %-32s  %4d dBm  ch %2d  %s\n",
                         i + 1,
                         WiFi.SSID(i).c_str(),
                         WiFi.RSSI(i),
                         WiFi.channel(i),
                         WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "open" : "WPA");
      }
      WiFi.scanDelete();
      return;
    }
    if (w == "connect" || w == "reconnect") {
      Preferences p;
      String s, pwd;
      if (p.begin("wifi", true)) {
        s = p.getString("ssid", "");
        pwd = p.getString("pwd", "");
        p.end();
      }
      if (!s.length()) {
        dualPrint.println(F("[ERR] No saved WiFi credentials."));
        return;
      }
      WiFi.disconnect(); delay(100);
      WiFi.mode(WIFI_STA);
      WiFi.setSleep(false);
      WiFi.begin(s.c_str(), pwd.c_str());
      dualPrint.printf("[INFO] Connecting to '%s'...\n", s.c_str());
      return;
    }
    if (w == "disconnect") {
      WiFi.disconnect(false);
      dualPrint.println(F("[OK] WiFi disconnected."));
      return;
    }
    if (w == "forget") {
      Preferences p;
      if (p.begin("wifi", false)) { p.remove("ssid"); p.remove("pwd"); p.end(); }
      WiFi.disconnect(true);
      dualPrint.println(F("[OK] WiFi credentials erased."));
      return;
    }
    dualPrint.println(F("[ERR] Usage: wifi {status|scan|connect|disconnect|forget}"));
    return;
  }

  // ---- BLE ----
  if (headLow == "ble") {
    String w = popToken(l); w.toLowerCase();
    if (w == "status") {
      dualPrint.printf("[BLE] Name         : %s\n", bleDeviceName.c_str());
      dualPrint.printf("[BLE] TX power     : %d dBm\n", bleTxPower);
      dualPrint.printf("[BLE] Advertising  : %s\n", bleAdvActive ? "ON" : "OFF");
      dualPrint.printf("[BLE] Connection   : %s\n", deviceConnected ? "CONNECTED" : "no peer");
      dualPrint.printf("[BLE] MTU (ATT)    : %u B  (SysEx payload: %u B/packet)\n",
                       bleMtu, (bleMtu > 23) ? (bleMtu - 3) : BLE_MIDI_PAYLOAD_MAX);
      dualPrint.printf("[BLE] Service UUID : %s\n", SERVICE_UUID);
      dualPrint.printf("[BLE] Char UUID    : %s\n", CHARACTERISTIC_UUID);
      return;
    }
    if (w == "adv") {
      String v = popToken(l);
      if (parseOnOff(v))     { bleStartAdv(); dualPrint.println(F("[OK] BLE advertising ON.")); }
      else                    { bleStopAdv();  dualPrint.println(F("[OK] BLE advertising OFF.")); }
      return;
    }
    if (w == "disconnect") {
      if (pBleServer && deviceConnected) {
        // NimBLE: getPeerDevices() returns std::vector<uint16_t> of conn handles
        std::vector<uint16_t> peers = pBleServer->getPeerDevices();
        for (uint16_t handle : peers) pBleServer->disconnect(handle);
        dualPrint.println(F("[OK] BLE peer disconnected."));
      } else {
        dualPrint.println(F("[BLE] No peer connected."));
      }
      return;
    }
    if (w == "unbond") {
      // NimBLE: deleteAllBonds() removes all bonded peers atomically
      int n = NimBLEDevice::getNumBonds();
      NimBLEDevice::deleteAllBonds();
      dualPrint.printf("[OK] Removed %d bonded BLE peer(s).\n", n);
      return;
    }
    if (w == "restart") {
      bleRestartAdv();
      dualPrint.println(F("[OK] BLE advertising restarted."));
      return;
    }
    if (w == "scan") {
      bleCentralStartScan(8);
      dualPrint.println(F("[INFO] Scan started. Use 'ble list' after few seconds."));
      return;
    }
    if (w == "list") {
      dualPrint.printf("BLE scan results (%d device(s)):\n", bleScanCount);
      for (int i = 0; i < bleScanCount; i++) {
        dualPrint.printf("  [%d] %s  '%s'  RSSI=%d\n",
                         i + 1,
                         bleScanResults[i].mac.c_str(),
                         bleScanResults[i].name.c_str(),
                         bleScanResults[i].rssi);
      }
      if (bleSavedMac.length()) {
        dualPrint.printf("Saved MAC: %s\n", bleSavedMac.c_str());
      }
      return;
    }
    if (w == "connect") {
      // Optional argument: MAC address or scan-result index
      String arg = popToken(l);
      String mac;
      if (arg.length() == 0) {
        mac = bleSavedMac;
        if (mac.length() == 0) {
          dualPrint.println(F("[ERR] No saved MAC. Usage: ble connect <MAC|index>"));
          dualPrint.println(F("       or: ble connect              (uses saved MAC)"));
          return;
        }
      } else if (arg.indexOf(':') >= 0) {
        mac = arg;  // looks like MAC
      } else {
        // numeric index into scan results
        int idx = arg.toInt() - 1;
        if (idx < 0 || idx >= bleScanCount) {
          dualPrint.printf("[ERR] Index %d out of range (1..%d).\n", idx + 1, bleScanCount);
          return;
        }
        mac = bleScanResults[idx].mac;
      }
      bleCentralRequestConnect(mac);
      dualPrint.printf("[INFO] Connect queued for %s.\n", mac.c_str());
      return;
    }
    if (w == "forget") {
      bleCentralForget();
      return;
    }
    if (w == "central") {
      String v = popToken(l); v.toLowerCase();
      if (v == "status") {
        dualPrint.printf("[BLEC] Mode         : %s\n", bleModeName());
        dualPrint.printf("[BLEC] Central state: %s\n", bleCentralStateName());
        dualPrint.printf("[BLEC] Saved MAC    : %s\n", bleSavedMac.length() ? bleSavedMac.c_str() : "(none)");
        dualPrint.printf("[BLEC] Scan results : %d\n", bleScanCount);
        return;
      }
      dualPrint.println(F("[ERR] Usage: ble central status"));
      return;
    }
    dualPrint.println(F("[ERR] Usage: ble {status|adv on|off|disconnect|unbond|restart|scan|list|connect [MAC|index]|forget|central status}"));
    return;
  }

  // ---- Modules / patches ----
  if (headLow == "modules") {
    dualPrint.println(F("Supported modules:"));
    for (int i = 0; i < NUM_MODULES; i++) {
      uint8_t cnt = 0;
      getModulePatches(i, &cnt);
      dualPrint.printf("  %s   (%u patches)  keyword: ", moduleNames[i], cnt);
      switch (i) {
        case MOD_MT32:   dualPrint.println(F("mt32"));   break;
        case MOD_SC55:   dualPrint.println(F("sc55"));   break;
        case MOD_SC88:   dualPrint.println(F("sc88"));   break;
        case MOD_MU2000: dualPrint.println(F("mu2000")); break;
      }
    }
    return;
  }
  if (headLow == "patches") {
    String w = popToken(l); w.toLowerCase();
    if (w == "list") {
      int m = parseModuleName(popToken(l));
      if (m < 0) {
        dualPrint.println(F("[ERR] Usage: patches list {mt32|sc55|sc88|mu2000}"));
        return;
      }
      uint8_t cnt = 0;
      const ModulePatch* list = getModulePatches(m, &cnt);
      dualPrint.printf("Patches for %s (%u):\n", moduleNames[m], cnt);
      for (int i = 0; i < cnt; i++) {
        dualPrint.printf("  %3d. %-12s  PC %3d", i + 1, list[i].name, list[i].pc);
        if (list[i].msb != 0xFF) dualPrint.printf("  MSB %d", list[i].msb);
        if (list[i].lsb != 0xFF) dualPrint.printf("  LSB %d", list[i].lsb);
        dualPrint.println();
      }
      return;
    }
    dualPrint.println(F("[ERR] Usage: patches list <module>"));
    return;
  }
  if (headLow == "patch") {
    int m = parseModuleName(popToken(l));
    int idx = popToken(l).toInt() - 1;
    String dest = popToken(l); dest.toLowerCase();
    int destNum = popToken(l).toInt();
    if (m < 0) { dualPrint.println(F("[ERR] Module: mt32|sc55|sc88|mu2000.")); return; }
    uint8_t cnt = 0;
    const ModulePatch* list = getModulePatches(m, &cnt);
    if (idx < 0 || idx >= cnt) {
      dualPrint.printf("[ERR] Patch index 1..%u for %s.\n", cnt, moduleNames[m]);
      return;
    }
    if (dest == "ch") {
      if (destNum < 1 || destNum > 16) { dualPrint.println(F("[ERR] Channel 1..16.")); return; }
      sendBankProgram(destNum - 1, list[idx].msb, list[idx].lsb, list[idx].pc);
      dualPrint.printf("[OK] %s '%s' -> channel %d\n", moduleNames[m], list[idx].name, destNum);
      return;
    }
    if (dest == "track") {
      if (destNum < 1 || destNum > SEQ_TRACKS) { dualPrint.println(F("[ERR] Track 1..8.")); return; }
      SeqTrack& t = seqTracks[destNum - 1];
      t.bankMSB = list[idx].msb;
      t.bankLSB = list[idx].lsb;
      t.program = list[idx].pc;
      sendBankProgram(t.channel, t.bankMSB, t.bankLSB, t.program);
      dualPrint.printf("[OK] %s '%s' assigned to track %d (ch%d)\n",
                       moduleNames[m], list[idx].name, destNum, t.channel + 1);
      return;
    }
    dualPrint.println(F("[ERR] Usage: patch <module> <idx> ch <ch> | track <1-8>"));
    return;
  }

  // ---- Switch displayed mode (touch screen) ----
  if (headLow == "mode") {
    String w = popToken(l); w.toLowerCase();
    extern void enterMode(AppMode m);
    AppMode target = MENU;
    bool ok = true;
    if      (w == "menu")    target = MENU;
    else if (w == "seq" || w == "sequencer") target = SEQUENCER;
    else if (w == "mods" || w == "module" || w == "modules") target = MODULE_CONFIG;
    else if (w == "wifi")    target = WIFI_CONFIG;
    else if (w == "keys" || w == "keyboard") target = KEYBOARD;
    else if (w == "arp" || w == "arpeggiator") target = ARPEGGIATOR;
    else if (w == "chord" || w == "chords") target = AUTO_CHORD;
    else if (w == "grid")    target = GRID_PIANO;
    else if (w == "xy")      target = XY_PAD;
    else if (w == "lfo")     target = LFO;
    else if (w == "rng" || w == "random") target = RANDOM_GENERATOR;
    else if (w == "zen" || w == "ball") target = BOUNCING_BALL;
    else if (w == "drop")    target = PHYSICS_DROP;
    else ok = false;
    if (!ok) {
      dualPrint.println(F("[ERR] Usage: mode {menu|seq|mods|wifi|keys|arp|chord|grid|xy|lfo|rng|zen|drop}"));
      return;
    }
    if (target == MENU) {
      currentMode = MENU;
      dualPrint.println(F("[OK] Returning to menu."));
    } else {
      enterMode(target);
      dualPrint.printf("[OK] Switched to mode '%s'.\n", w.c_str());
    }
    return;
  }

  // ---- System ----
  if (headLow == "reboot") {
    dualPrint.println(F("[INFO] Rebooting..."));
    delay(300);
    ESP.restart();
    return;
  }
  if (headLow == "clear") {
    String w = popToken(l); w.toLowerCase();
    Preferences p;
    if (w == "config") {
      if (p.begin("seq", false))  { p.clear(); p.end(); }
      if (p.begin("wifi", false)) { p.clear(); p.end(); }
      if (p.begin("ble", false))  { p.clear(); p.end(); }
      dualPrint.println(F("[OK] All NVS cleared. Reboot to apply factory defaults."));
    } else if (w == "seq") {
      if (p.begin("seq", false)) { p.clear(); p.end(); }
      dualPrint.println(F("[OK] Sequencer NVS cleared."));
    } else if (w == "wifi") {
      if (p.begin("wifi", false)) { p.clear(); p.end(); }
      dualPrint.println(F("[OK] WiFi NVS cleared."));
    } else if (w == "ble") {
      if (p.begin("ble", false)) { p.clear(); p.end(); }
      dualPrint.println(F("[OK] BLE NVS cleared. Reboot to revert to default name/TX."));
    } else {
      dualPrint.println(F("[ERR] Usage: clear {config|seq|wifi|ble}"));
    }
    return;
  }
  if (headLow == "heap") {
    dualPrint.printf("Free heap     : %lu B\n", (unsigned long)ESP.getFreeHeap());
    dualPrint.printf("Min free heap : %lu B\n", (unsigned long)ESP.getMinFreeHeap());
    dualPrint.printf("Largest block : %lu B\n", (unsigned long)ESP.getMaxAllocHeap());
    return;
  }

  dualPrint.println(F("[ERR] Unknown command. Type 'help' for the command list."));
}

// Public wrapper: dispatches the command then marks the touch UI as dirty
// (unless the command is a pure read-only query, in which case nothing has
// changed and there's no point repainting).
void processCommand(String& line) {
  String trimmed = line; trimmed.trim();
  String low = trimmed; low.toLowerCase();

  // Read-only queries: no state mutation, no UI redraw needed
  bool readOnly =
        low == "help" || low == "status" || low == "heap" || low == "modules"
     || low.startsWith("show ")
     || low.startsWith("patches list ")
     || low == "wifi status" || low == "wifi scan" || low == "ble status";

  _processCommandImpl(line);

  if (!readOnly) uiDirty = true;
}

// ---------------------------------------------------------------------------
// Boot dump - call once from setup() AFTER all modes have been initialised
// ---------------------------------------------------------------------------
void diagBootDump() {
  printSep();
  dualPrint.println(F("  CYD MIDI CONTROLLER - boot"));
  printSep();
  esp_reset_reason_t rr = esp_reset_reason();
  const char* rrName = "UNKNOWN";
  switch (rr) {
    case ESP_RST_POWERON:   rrName = "POWER_ON";    break;
    case ESP_RST_SW:        rrName = "SOFTWARE";    break;
    case ESP_RST_PANIC:     rrName = "PANIC/CRASH"; break;
    case ESP_RST_INT_WDT:   rrName = "INT_WDT";     break;
    case ESP_RST_TASK_WDT:  rrName = "TASK_WDT";    break;
    case ESP_RST_WDT:       rrName = "WDT";         break;
    case ESP_RST_DEEPSLEEP: rrName = "DEEP_SLEEP";  break;
    case ESP_RST_BROWNOUT:  rrName = "BROWNOUT";    break;
    default: break;
  }
  dualPrint.printf("[BOOT] Reset reason: %s\n", rrName);
  dualPrint.printf("[BOOT] SDK %s, CPU %u MHz, flash %u MB\n",
                   ESP.getSdkVersion(), getCpuFrequencyMhz(),
                   ESP.getFlashChipSize() / (1024 * 1024));
  dualPrint.printf("[BOOT] Free heap at boot: %lu B\n", (unsigned long)ESP.getFreeHeap());
  dualPrint.println(F(""));

  // Dump NVS and runtime state. We don't print the full help text here
  // because together with config it overflows the 8 KB log ring buffer
  // and causes wrap-around garbling in the web Log tab. Type 'help' in
  // Serial or use the Console tab quick-button to see commands list.
  printConfig();
  dualPrint.println(F(""));
  dualPrint.println(F("[READY] Type 'help' on serial or use the web Console tab."));
}

// Pumps Serial input into processCommand line by line. Call from loop().
void diagSerialPoll() {
  static String buf;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      processCommand(buf);
      buf = "";
    } else if (c == 8 || c == 127) {
      if (buf.length()) buf.remove(buf.length() - 1);
    } else {
      buf += c;
    }
  }
}

// Watches WiFi state transitions and starts/stops the web server accordingly.
// Call from loop() — debounced internally so it only fires on transitions.
// This is what makes `wifi connect` from CLI actually bring up http://<ip>/ .
//
// Note: WiFi reconnect itself is handled by the ESP32 driver task via
// WiFi.setAutoReconnect(true) set in wifiTryAutoConnect(). We don't
// duplicate that with a manual loop because two reconnect agents racing
// (driver task + our 30s loop) was causing TCP flapping.
void diagWifiAutoWebHook() {
  static bool wasConnected = false;
  bool nowConnected = (WiFi.status() == WL_CONNECTED);

  if (nowConnected && !wasConnected) {
    // Just connected
    WiFi.setSleep(false);
    dualPrint.printf("[WiFi] Connected. IP: %s  RSSI: %d dBm\n",
                     WiFi.localIP().toString().c_str(), WiFi.RSSI());
    if (!webRunning) {
      webStart();
      dualPrint.printf("[WEB] Server started at http://%s/\n",
                       WiFi.localIP().toString().c_str());
    }
  } else if (!nowConnected && wasConnected) {
    dualPrint.println(F("[WiFi] Disconnected. Driver will auto-reconnect."));
    // Don't tear down the web server on every flap - it churns memory.
    // Only stop it after sustained disconnection (>30 s).
    static unsigned long disconnectedSince = 0;
    if (disconnectedSince == 0) disconnectedSince = millis();
    if (webRunning && millis() - disconnectedSince > 30000) {
      webStop();
      dualPrint.println(F("[WEB] Server stopped (sustained WiFi loss)."));
      disconnectedSince = 0;
    }
  }
  wasConnected = nowConnected;
}

#endif
