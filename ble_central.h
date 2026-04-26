#ifndef BLE_CENTRAL_H
#define BLE_CENTRAL_H

#include "common_definitions.h"
#include <WiFi.h>
#include <NimBLEDevice.h>
#include <Preferences.h>

// Forward declarations to web layer (defined in web_interface.h)
extern bool webRunning;
void webStart();
void webStop();
void webLoop();

// ---------------------------------------------------------------------------
// BLE Central mode for connecting to a remote BLE MIDI device (NimBLE).
//
// NimBLE-Arduino vs Bluedroid (ESP32 Arduino BLE):
//   - 2x less RAM usage (~10 KB heap saved)
//   - No memory leaks per scan (Bluedroid leaks ~700 B per scan)
//   - Scan response packets are delivered by default (no duplicate filter
//     hack needed)
//   - Cleaner C++ API with std::string instead of String everywhere internal
//   - Better BT/WiFi coexistence
//
// HOW IT WORKS:
// - Scan stores ALL nearby BT advertisers, user can filter by BLE MIDI
//   service UUID in UI.
// - User picks one by MAC. MAC saved to NVS.
// - On every reboot in central/both mode, firmware auto-tries reconnect
//   to saved MAC. Retries every 30s while disconnected.
//
// State machine:
//   BCS_IDLE       - central not active
//   BCS_SCANNING   - scanning for BT peripherals
//   BCS_CONNECTING - GATT connect in progress (in background task)
//   BCS_CONNECTED  - connected, MIDI characteristic ready
//
// Persisted in NVS namespace "blec":
//   "mode"   uint8   0=peripheral only (default), 1=central only, 2=both
//   "target" string  preferred device name (informational)
//   "mac"    string  saved peer MAC for auto-reconnect
// ---------------------------------------------------------------------------

enum BleCentralState {
  BCS_IDLE,
  BCS_SCANNING,
  BCS_CONNECTING,
  BCS_CONNECTED
};

uint8_t          bleMode = 0;
String           bleTargetName = "";
String           bleSavedMac = "";
uint8_t          bleSavedAddrType = 255;  // last successful addr type: 0=public, 1=random, 255=unknown
BleCentralState  bleCentralState = BCS_IDLE;

#define BLEC_MAX_RESULTS 32
struct BleScanEntry {
  String mac;
  String name;
  int    rssi;
  bool   isMidi;   // device advertises BLE MIDI service UUID
};
BleScanEntry bleScanResults[BLEC_MAX_RESULTS];
int          bleScanCount = 0;

static NimBLEClient*               g_client = nullptr;
static NimBLERemoteCharacteristic* g_remoteChar = nullptr;
static unsigned long               g_lastScanAt = 0;
static unsigned long               g_lastConnectAt = 0;
static bool                        g_connectRequested = false;
static String                      g_connectMac = "";

inline void bleCentralLoadConfig() {
  Preferences p;
  if (p.begin("blec", true)) {
    bleMode = p.getUChar("mode", 0);
    bleTargetName = p.getString("target", "");
    bleSavedMac = p.getString("mac", "");
    bleSavedAddrType = p.getUChar("addrType", 255);  // 255 = unknown
    p.end();
  }
  if (bleMode > 2) bleMode = 0;
}
inline void bleCentralSaveConfig() {
  Preferences p;
  if (p.begin("blec", false)) {
    p.putUChar("mode", bleMode);
    p.putString("target", bleTargetName);
    p.putString("mac", bleSavedMac);
    p.putUChar("addrType", bleSavedAddrType);
    p.end();
  }
}

// Cached lowercase representation of our own MAC. Computed once.
static String g_ownMacLow;

// ----------------------- Scan callback (NimBLE) -----------------------------
// NimBLE scan callback API:
//   - onResult(NimBLEAdvertisedDevice* dev) - POINTER not value
//   - No duplicate filter problem - scan response data merged automatically
//   - dev->getName() returns std::string
class BleCentralScanCb : public NimBLEScanCallbacks {
public:
  void onResult(const NimBLEAdvertisedDevice* dev) override {
    String mac = String(dev->getAddress().toString().c_str());

    // Lazy-init own MAC cache
    if (g_ownMacLow.length() == 0) {
      g_ownMacLow = String(NimBLEDevice::getAddress().toString().c_str());
      g_ownMacLow.toLowerCase();
    }
    if (mac.length() == g_ownMacLow.length()) {
      bool same = true;
      for (size_t i = 0; i < mac.length(); i++) {
        char a = mac[i]; if (a >= 'A' && a <= 'Z') a += 32;
        if (a != g_ownMacLow[i]) { same = false; break; }
      }
      if (same) return;
    }

    String name = "";
    std::string n = dev->getName();
    if (n.length() > 0) name = String(n.c_str());
    if (name.length() == 0) name = "(unnamed)";

    bool isMidi = dev->isAdvertisingService(NimBLEUUID(SERVICE_UUID));

    int rssi = dev->getRSSI();

    // Existing entry? Update from new packet
    for (int i = 0; i < bleScanCount; i++) {
      if (bleScanResults[i].mac == mac) {
        if (name != "(unnamed)" && bleScanResults[i].name == "(unnamed)") {
          bleScanResults[i].name = name;
        }
        if (isMidi && !bleScanResults[i].isMidi) {
          bleScanResults[i].isMidi = true;
        }
        bleScanResults[i].rssi = rssi;
        return;
      }
    }

    if (bleScanCount >= BLEC_MAX_RESULTS) return;
    bleScanResults[bleScanCount].mac = mac;
    bleScanResults[bleScanCount].name = name;
    bleScanResults[bleScanCount].rssi = rssi;
    bleScanResults[bleScanCount].isMidi = isMidi;
    bleScanCount++;
  }

  void onScanEnd(const NimBLEScanResults& results, int reason) override {
    // Detected by main loop poll
  }
};
static BleCentralScanCb g_scanCb;

// ----------------------- Client callback (NimBLE) ---------------------------
class BleCentralClientCb : public NimBLEClientCallbacks {
public:
  void onConnect(NimBLEClient* c) override {
    Serial.println(F("[BLEC] GATT connected."));
  }
  void onDisconnect(NimBLEClient* c, int reason) override {
    Serial.printf("[BLEC] GATT disconnected (reason=%d).\n", reason);
    bleCentralState = BCS_IDLE;
    g_remoteChar = nullptr;
  }
};
static BleCentralClientCb g_clientCb;

// ============================================================================
// Background connect task (NimBLE)
// ============================================================================
static String         g_pendingConnectMac;
static volatile bool  g_connectTaskRunning = false;
static volatile bool  g_connectTaskDone    = false;
static volatile bool  g_connectTaskResult  = false;

// Persistent BLE client - allocated once at first use, reused for all
// future connect attempts. NEVER deleted at runtime.
//
// WHY: NimBLE-Arduino has a known bug where calling deleteClient() after
// a failed connect (timeout or peer not found) causes assert in
// heap_caps_free ("free() target pointer is outside heap areas"). The
// library's internal state references something that already got freed
// during the failed attempt, and our deleteClient() then double-frees.
//
// Solution: create one client at boot, reuse forever. NimBLE's connect()
// function itself handles cleanup of internal state from previous
// attempts on the same client object.
static NimBLEClient* getOrCreatePersistentClient() {
  if (!g_client) {
    g_client = NimBLEDevice::createClient();
    g_client->setClientCallbacks(&g_clientCb, false);
  }
  return g_client;
}

// Pause peripheral advertising during scan/connect
static bool g_advWasActive = false;

// First-time pair flag. Set after a successful pair on a previously
// unknown MAC. Triggers an automatic disconnect+reconnect cycle in the
// main poll loop, which is needed for some BLE MIDI hubs (notably WIDI
// Thru6 BT) - after first pair the GATT connection works but the device
// doesn't actually route MIDI to its DIN5 outputs until a fresh
// post-bond reconnect happens.
static volatile bool g_freshPairRebondNeeded = false;
static unsigned long g_freshPairRebondAt = 0;

static void bleConnectTaskFn(void* arg) {
  String mac = g_pendingConnectMac;
  Serial.printf("[BLEC-TASK] Starting on core %d, heap=%u B, target=%s\n",
                xPortGetCoreID(), (unsigned)ESP.getFreeHeap(), mac.c_str());

  NimBLEClient* client = getOrCreatePersistentClient();
  // NimBLE 2.x: setConnectTimeout takes MILLISECONDS (not seconds!).
  // 8000 ms = 8s per attempt. Two attempts (public + random) = max 16s.
  client->setConnectTimeout(8000);

  if (client->isConnected()) {
    client->disconnect();
    delay(200);
  }

  // Choose first/second addr types based on what worked last time.
  // If unknown (first connect ever), default to PUBLIC first since most
  // BLE MIDI devices like WIDI Thru6 use public addresses.
  uint8_t firstType, secondType;
  if (bleSavedAddrType == 1) {        // last success was random
    firstType  = BLE_ADDR_RANDOM;
    secondType = BLE_ADDR_PUBLIC;
    Serial.println(F("[BLEC-TASK] Using last-known: random first."));
  } else {                            // public or unknown
    firstType  = BLE_ADDR_PUBLIC;
    secondType = BLE_ADDR_RANDOM;
    Serial.println(F("[BLEC-TASK] Using public first (default for BLE MIDI)."));
  }

  const char* firstName  = (firstType == BLE_ADDR_PUBLIC) ? "PUBLIC" : "RANDOM";
  const char* secondName = (secondType == BLE_ADDR_PUBLIC) ? "PUBLIC" : "RANDOM";

  NimBLEAddress addr1(mac.c_str(), firstType);
  Serial.printf("[BLEC-TASK] connect() with %s addr type...\n", firstName);
  uint32_t t0 = millis();
  bool ok = client->connect(addr1);
  Serial.printf("[BLEC-TASK] connect(%s) -> %s after %u ms\n",
                firstName, ok ? "OK" : "FAIL", (unsigned)(millis() - t0));

  uint8_t winningType = firstType;

  if (!ok) {
    delay(200);
    NimBLEAddress addr2(mac.c_str(), secondType);
    Serial.printf("[BLEC-TASK] Retrying with %s addr type...\n", secondName);
    t0 = millis();
    ok = client->connect(addr2);
    Serial.printf("[BLEC-TASK] connect(%s) -> %s after %u ms\n",
                  secondName, ok ? "OK" : "FAIL", (unsigned)(millis() - t0));
    if (ok) winningType = secondType;
  }

  if (ok) {
    Serial.println(F("[BLEC-TASK] GATT connected, discovering MIDI service..."));
    NimBLERemoteService* svc = client->getService(SERVICE_UUID);
    if (svc) {
      g_remoteChar = svc->getCharacteristic(CHARACTERISTIC_UUID);
      if (g_remoteChar) {
        // Detect "fresh pair": MAC was empty before this connect attempt.
        // After a fresh pair, WIDI Thru6 BT (and similar BLE MIDI hubs)
        // accepts GATT connection and acks writes but doesn't route MIDI
        // to its DIN5 outputs until the next reconnect. We trigger an
        // immediate disconnect+reconnect cycle to fix this.
        bool wasFreshPair = (bleSavedMac.length() == 0 || bleSavedMac != mac);

        bleCentralState = BCS_CONNECTED;
        bleSavedMac = mac;
        bleSavedAddrType = (winningType == BLE_ADDR_PUBLIC) ? 0 : 1;
        bleCentralSaveConfig();
        Serial.printf("[BLEC-TASK] CONNECTED via %s. MAC+type saved. Heap=%u B\n",
                      (winningType == BLE_ADDR_PUBLIC) ? "PUBLIC" : "RANDOM",
                      (unsigned)ESP.getFreeHeap());

        if (wasFreshPair) {
          Serial.println(F("[BLEC-TASK] Fresh pair detected - will trigger rebond cycle in 1s."));
          g_freshPairRebondAt = millis() + 1000;
          g_freshPairRebondNeeded = true;
        }
      } else {
        Serial.println(F("[BLEC-TASK] No MIDI characteristic on peer"));
        client->disconnect();
        ok = false;
      }
    } else {
      Serial.println(F("[BLEC-TASK] No MIDI service on peer"));
      client->disconnect();
      ok = false;
    }
  }

  if (!ok) {
    bleCentralState = BCS_IDLE;
    g_remoteChar = nullptr;
  }

  g_connectTaskResult  = ok;
  g_connectTaskDone    = true;
  g_connectTaskRunning = false;
  Serial.printf("[BLEC-TASK] Task ending (result=%s, heap=%u B)\n",
                ok ? "OK" : "FAIL", (unsigned)ESP.getFreeHeap());
  vTaskDelete(NULL);
}

inline bool bleCentralStartScan(uint32_t scanSec = 8) {
  if (bleCentralState != BCS_IDLE) {
    Serial.println(F("[BLEC] Cannot scan - state is not IDLE"));
    return false;
  }
  uint32_t heap = ESP.getFreeHeap();
  if (heap < 12000) {
    Serial.printf("[BLEC] Scan refused - heap %u B < 12000 B safety threshold.\n", heap);
    return false;
  }

  g_advWasActive = bleAdvActive;
  if (g_advWasActive && pBleAdvertising) {
    Serial.println(F("[BLEC] Pausing advertising for scan..."));
    pBleAdvertising->stop();
    bleAdvActive = false;
    delay(50);
  }

  bleScanCount = 0;
  for (int i = 0; i < BLEC_MAX_RESULTS; i++) {
    bleScanResults[i].mac = "";
    bleScanResults[i].name = "";
    bleScanResults[i].rssi = 0;
    bleScanResults[i].isMidi = false;
  }

  // NimBLE handles duplicates and scan response correctly out of the box -
  // no need for raw ESP-IDF hacks.
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(&g_scanCb, true /*wantDuplicates*/);
  scan->setActiveScan(true);
  scan->setInterval(160);   // 100 ms (units of 0.625 ms)
  scan->setWindow(30);      // 18 ms = ~18% duty (leaves 82% for WiFi)
  scan->setMaxResults(0);   // 0 = use only our callback, no internal store

  bleCentralState = BCS_SCANNING;
  g_lastScanAt = millis();
  Serial.printf("[BLEC] Starting active BT scan (%lus, heap=%u B)...\n",
                (unsigned long)scanSec, heap);
  // NimBLE: start(duration_ms, isContinue=false)
  scan->start(scanSec * 1000, false);
  return true;
}

static void bleCentralResumeAdv() {
  if (g_advWasActive && pBleAdvertising && !bleAdvActive) {
    delay(50);
    pBleAdvertising->start();
    bleAdvActive = true;
    g_advWasActive = false;
  }
}

inline void bleCentralStopScan() {
  if (bleCentralState == BCS_SCANNING) {
    NimBLEScan* scan = NimBLEDevice::getScan();
    scan->stop();
    delay(50);
    bleCentralState = BCS_IDLE;
    bleCentralResumeAdv();
  }
}

inline bool bleCentralConnectToMac(const String& macStr) {
  if (g_connectTaskRunning) {
    Serial.println(F("[BLEC] Connect already in progress, ignoring."));
    return false;
  }

  Serial.printf("[BLEC] Connecting to %s (heap=%u B)...\n",
                macStr.c_str(), (unsigned)ESP.getFreeHeap());

  if (ESP.getFreeHeap() < 16000) {
    Serial.printf("[BLEC] ABORT: heap too low (%u B). Need >=16 KB.\n",
                  (unsigned)ESP.getFreeHeap());
    return false;
  }

  // If client exists and is connected, disconnect cleanly before new
  // connect attempt. We do NOT call deleteClient - that triggers a known
  // heap_caps_free assert in NimBLE-Arduino. The persistent client
  // pattern is the safer approach.
  if (g_client && g_client->isConnected()) {
    Serial.println(F("[BLEC] Disconnecting existing connection..."));
    g_client->disconnect();
    delay(100);
    g_remoteChar = nullptr;
  }

  NimBLEScan* scan = NimBLEDevice::getScan();
  if (bleCentralState == BCS_SCANNING) {
    scan->stop();
    delay(20);
  }
  if (pBleAdvertising && bleAdvActive) {
    pBleAdvertising->stop();
    bleAdvActive = false;
    g_advWasActive = true;
  }

  bleCentralState  = BCS_CONNECTING;
  g_lastConnectAt  = millis();
  g_pendingConnectMac  = macStr;
  g_connectTaskDone    = false;
  g_connectTaskResult  = false;
  g_connectTaskRunning = true;

  BaseType_t r = xTaskCreatePinnedToCore(
    bleConnectTaskFn,
    "ble_connect",
    4096,
    NULL,
    1,
    NULL,
    0
  );
  if (r != pdPASS) {
    Serial.printf("[BLEC] xTaskCreatePinnedToCore FAILED (heap=%u B)\n",
                  (unsigned)ESP.getFreeHeap());
    g_connectTaskRunning = false;
    bleCentralState = BCS_IDLE;
    bleCentralResumeAdv();
    return false;
  }

  Serial.println(F("[BLEC] Connect task spawned on core 0, main loop continues."));
  return true;
}

inline void bleCentralDisconnect() {
  if (g_client && g_client->isConnected()) g_client->disconnect();
  bleCentralState = BCS_IDLE;
  g_remoteChar = nullptr;
}

inline bool bleCentralCanWrite() {
  return bleCentralState == BCS_CONNECTED && g_remoteChar
      && g_client && g_client->isConnected();
}

inline void bleCentralWritePacket(const uint8_t* data, size_t len) {
  if (!bleCentralCanWrite()) return;
  // NimBLE: writeValue(data, len, response=false). For BLE MIDI 1.0 spec,
  // write-without-response is standard. If a peer requires response, we
  // detect by checking properties.
  static bool s_useResponse = false;
  static bool s_propsChecked = false;
  static uint32_t s_writeCount = 0;
  static uint32_t s_writeFails = 0;

  if (!s_propsChecked) {
    s_propsChecked = true;
    bool canWriteNR = g_remoteChar->canWriteNoResponse();
    bool canWrite   = g_remoteChar->canWrite();
    Serial.printf("[BLEC] Remote MIDI char props: write=%d, write-no-resp=%d\n",
                  canWrite, canWriteNR);
    if (!canWriteNR && canWrite) {
      Serial.println(F("[BLEC] Peer requires write WITH response - using that mode."));
      s_useResponse = true;
    }
  }

  bool ok = g_remoteChar->writeValue(data, len, s_useResponse);
  s_writeCount++;
  if (!ok) s_writeFails++;

  // Log first few writes for debugging
  if (s_writeCount <= 3) {
    Serial.printf("[BLEC] writeValue(%u bytes, response=%d) -> %s\n",
                  (unsigned)len, s_useResponse ? 1 : 0, ok ? "OK" : "FAIL");
  } else if (s_writeCount % 1000 == 0) {
    Serial.printf("[BLEC] writes: %u total, %u failed\n",
                  (unsigned)s_writeCount, (unsigned)s_writeFails);
  }
}

inline void bleCentralRequestConnect(const String& mac = "") {
  g_connectRequested = true;
  g_connectMac = mac;
}

inline void bleCentralForget() {
  bleSavedMac = "";
  bleSavedAddrType = 255;
  bleCentralSaveConfig();
  if (bleCentralState == BCS_CONNECTED) bleCentralDisconnect();
  Serial.println(F("[BLEC] Saved MAC forgotten."));
}

inline void bleCentralPoll() {
  if (bleMode == 0) {
    if (bleCentralState != BCS_IDLE) bleCentralDisconnect();
    g_connectRequested = false;
    return;
  }

  // Fresh pair rebond cycle: disconnect, wait, then reconnect. Some BLE
  // MIDI hubs (WIDI Thru6 BT) only start routing MIDI after a post-bond
  // reconnect.
  if (g_freshPairRebondNeeded
      && bleCentralState == BCS_CONNECTED
      && millis() >= g_freshPairRebondAt
      && !g_connectTaskRunning) {
    g_freshPairRebondNeeded = false;
    Serial.println(F("[BLEC] Fresh-pair rebond: disconnecting to force reconnect..."));
    if (g_client && g_client->isConnected()) g_client->disconnect();
    delay(500);
    bleCentralState = BCS_IDLE;
    g_remoteChar = nullptr;
    // Trigger reconnect using saved MAC after short cooldown
    g_lastConnectAt = millis() - 25000;  // shorten cooldown to ~5s
    Serial.println(F("[BLEC] Fresh-pair rebond: reconnect will happen in ~5s."));
    return;
  }

  if (g_connectTaskDone) {
    g_connectTaskDone = false;
    if (g_connectTaskResult) {
      Serial.println(F("[BLEC] Connect task succeeded."));
    } else {
      Serial.println(F("[BLEC] Connect task failed - resuming advertising."));
      bleCentralResumeAdv();
    }
  }

  if (g_connectTaskRunning) return;

  if (g_connectRequested && bleCentralState == BCS_IDLE) {
    g_connectRequested = false;
    String mac = g_connectMac.length() ? g_connectMac : bleSavedMac;
    g_connectMac = "";
    if (mac.length()) {
      bleCentralConnectToMac(mac);
    } else {
      Serial.println(F("[BLEC] No MAC to connect to. Run 'ble scan' first."));
    }
    return;
  }

  if (bleCentralState == BCS_SCANNING) {
    NimBLEScan* scan = NimBLEDevice::getScan();
    bool stillScanning = scan->isScanning();
    bool timedOut = (millis() - g_lastScanAt > 12000);
    if (!stillScanning || timedOut) {
      if (timedOut && stillScanning) scan->stop();
      bleCentralState = BCS_IDLE;
      delay(50);

      bleCentralResumeAdv();

      uint32_t freeHeap = ESP.getFreeHeap();
      Serial.printf("[BLEC] Scan done: %d device(s). Heap=%u B.\n",
                    bleScanCount, freeHeap);
      int midiCount = 0, namedCount = 0;
      for (int i = 0; i < bleScanCount; i++) {
        if (bleScanResults[i].isMidi) midiCount++;
        if (bleScanResults[i].name != "(unnamed)") namedCount++;
      }
      Serial.printf("[BLEC]   Named: %d, BLE MIDI: %d\n", namedCount, midiCount);
      for (int i = 0; i < bleScanCount; i++) {
        if (bleScanResults[i].isMidi || bleScanResults[i].name != "(unnamed)") {
          Serial.printf("[BLEC]   [%d] %s '%s' rssi=%d%s\n",
                        i, bleScanResults[i].mac.c_str(),
                        bleScanResults[i].name.c_str(),
                        bleScanResults[i].rssi,
                        bleScanResults[i].isMidi ? " [BLE MIDI]" : "");
        }
      }

      // Heap watchdog (less critical with NimBLE - little leak)
      if (freeHeap < 8000) {
        Serial.printf("[BLEC] HEAP CRITICAL (%u B). Rebooting cleanly.\n",
                      freeHeap);
        delay(500);
        ESP.restart();
      }
    }
    return;
  }

  // Auto-reconnect to saved MAC. Wait at least 10 seconds after boot to
  // let WiFi/web/sequencer initialize first - immediate connect attempt
  // can race with NimBLE host task startup and crash. After a failed
  // connect, wait 60 seconds before retrying (was 30s) - gives the BLE
  // controller time to fully reset its scanning state and avoids the
  // rapid-retry crash loop we saw with WIDI Thru6.
  if (bleCentralState == BCS_IDLE
      && (bleMode == 1 || bleMode == 2)
      && bleSavedMac.length() > 0
      && millis() > 10000) {
    if (millis() - g_lastConnectAt > 60000) {
      g_lastConnectAt = millis();
      Serial.printf("[BLEC] Auto-reconnect to %s...\n", bleSavedMac.c_str());
      bleCentralConnectToMac(bleSavedMac);
    }
  }
}

inline const char* bleCentralStateName() {
  switch (bleCentralState) {
    case BCS_IDLE:       return "idle";
    case BCS_SCANNING:   return "scanning";
    case BCS_CONNECTING: return "connecting";
    case BCS_CONNECTED:  return "connected";
  }
  return "?";
}

inline const char* bleModeName() {
  switch (bleMode) {
    case 0: return "peripheral";
    case 1: return "central";
    case 2: return "both";
  }
  return "?";
}

#endif
