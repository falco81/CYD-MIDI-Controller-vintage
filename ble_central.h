#ifndef BLE_CENTRAL_H
#define BLE_CENTRAL_H

#include "common_definitions.h"
#include <BLEDevice.h>
#include <BLEClient.h>
#include <BLEAdvertisedDevice.h>
#include <BLEScan.h>
#include <Preferences.h>

// ---------------------------------------------------------------------------
// BLE Central mode for connecting to a remote BLE MIDI device (WIDI Thru6 BT).
//
// SAFETY/STABILITY NOTES:
// - BLE scan and BLE connect are BLOCKING operations. Calling them from the
//   main loop() stalls the web server, sequencer timing, and touch input.
//   We therefore:
//     1. Run scan in NON-blocking mode (scan->start(N, false, true))
//        and check completion via scan->isScanning() / a timer.
//     2. Do connect() only on EXPLICIT user request (CLI 'ble connect' or
//        web button), never from the auto-poll. The auto-poll only triggers
//        scans and sets g_haveTarget; the actual connect happens on next
//        loop iteration after scan completes, with strict rate limiting.
//     3. Reuse scan-callback singleton (no malloc per scan).
//     4. Throttle scans to one per 30 s in 'both' mode to avoid hammering.
//
// State machine:
//   BCS_IDLE       - central not active
//   BCS_SCANNING   - actively scanning for BLE MIDI peripherals
//   BCS_CONNECTING - found target, connect deferred to non-blocking attempt
//   BCS_CONNECTED  - connected, MIDI characteristic discovered & ready
//
// Persisted in NVS namespace "blec":
//   "mode"   uint8  0=peripheral only (default), 1=central only, 2=both
//   "target" string optional preferred device name (e.g. "WIDI Thru6 BT")
// ---------------------------------------------------------------------------

enum BleCentralState {
  BCS_IDLE,
  BCS_SCANNING,
  BCS_CONNECTING,
  BCS_CONNECTED
};

uint8_t          bleMode = 0;             // 0=peripheral, 1=central, 2=both
String           bleTargetName = "";      // empty = first compatible device
BleCentralState  bleCentralState = BCS_IDLE;

static BLEClient*       g_client = nullptr;
static BLERemoteCharacteristic* g_remoteChar = nullptr;
static BLEAddress       g_targetAddr((uint8_t*)"\0\0\0\0\0\0");
static bool             g_haveTarget = false;
static unsigned long    g_lastScanAt = 0;
static unsigned long    g_lastConnectAt = 0;
static bool             g_connectRequested = false;  // user asked to connect
static bool             g_callbacksInitialized = false;

// We use Serial.* directly (not dualPrint) because the DualPrint class is
// defined in diagnostics.h which is included AFTER this header.

// ---------------------------------------------------------------------------
// Persistence
// ---------------------------------------------------------------------------
inline void bleCentralLoadConfig() {
  Preferences p;
  if (p.begin("blec", true)) {
    bleMode = p.getUChar("mode", 0);
    bleTargetName = p.getString("target", "");
    p.end();
  }
  if (bleMode > 2) bleMode = 0;
}
inline void bleCentralSaveConfig() {
  Preferences p;
  if (p.begin("blec", false)) {
    p.putUChar("mode", bleMode);
    p.putString("target", bleTargetName);
    p.end();
  }
}

// ---------------------------------------------------------------------------
// Scan callback - SINGLETON (no per-scan allocation -> no leak)
// ---------------------------------------------------------------------------
class BleCentralAdvCb : public BLEAdvertisedDeviceCallbacks {
public:
  void onResult(BLEAdvertisedDevice dev) override {
    bool match = false;
    if (dev.haveServiceUUID() && dev.isAdvertisingService(BLEUUID(SERVICE_UUID))) {
      match = true;
    }
    if (!match && bleTargetName.length() > 0 && dev.haveName()) {
      String nm = String(dev.getName().c_str());
      if (nm.equalsIgnoreCase(bleTargetName)) match = true;
    }
    if (match && !g_haveTarget) {  // first match wins
      g_targetAddr = dev.getAddress();
      g_haveTarget = true;
      Serial.printf("[BLEC] Found target: %s [%s]\n",
                    dev.getName().c_str(),
                    g_targetAddr.toString().c_str());
      // Don't call scan->stop() here - it can deadlock if called from the
      // BLE host task. Let the scan timeout naturally; the poll loop sees
      // g_haveTarget and proceeds.
    }
  }
};

// Global singleton instance - initialized once, reused for every scan
static BleCentralAdvCb g_advCb;

class BleCentralClientCb : public BLEClientCallbacks {
public:
  void onConnect(BLEClient* c) override {
    Serial.println(F("[BLEC] GATT connected."));
  }
  void onDisconnect(BLEClient* c) override {
    Serial.println(F("[BLEC] GATT disconnected."));
    bleCentralState = BCS_IDLE;
    g_remoteChar = nullptr;
  }
};
static BleCentralClientCb g_clientCb;

// Empty completion callback - we detect end-of-scan in the poll loop instead
static void bleCentralScanComplete(BLEScanResults results) {
  // intentionally empty
}

// ---------------------------------------------------------------------------
// Scanning - NON-BLOCKING (returns immediately, scan runs async)
// ---------------------------------------------------------------------------
inline bool bleCentralStartScan(uint32_t scanSec = 5) {
  if (bleCentralState != BCS_IDLE) return false;
  g_haveTarget = false;
  BLEScan* scan = BLEDevice::getScan();
  if (!g_callbacksInitialized) {
    scan->setAdvertisedDeviceCallbacks(&g_advCb, false);
    scan->setActiveScan(true);
    scan->setInterval(100);
    scan->setWindow(99);
    g_callbacksInitialized = true;
  }
  bleCentralState = BCS_SCANNING;
  g_lastScanAt = millis();
  Serial.printf("[BLEC] Scanning for BLE MIDI device (%lus)%s%s...\n",
                (unsigned long)scanSec,
                bleTargetName.length() ? " name=" : "",
                bleTargetName.c_str());
  // Use the callback overload for ASYNC scan - returns immediately.
  // The blocking overload would freeze loop() for `scanSec` seconds!
  scan->start(scanSec, bleCentralScanComplete, false);
  return true;
}

// ---------------------------------------------------------------------------
// Connect - BLOCKING up to ~5s, only called when user requests it
// ---------------------------------------------------------------------------
inline bool bleCentralConnect() {
  if (!g_haveTarget) {
    Serial.println(F("[BLEC] No target found yet. Run 'ble scan' first."));
    return false;
  }
  if (bleCentralState == BCS_CONNECTED) {
    Serial.println(F("[BLEC] Already connected."));
    return true;
  }
  bleCentralState = BCS_CONNECTING;
  g_lastConnectAt = millis();
  if (g_client) { delete g_client; g_client = nullptr; }
  g_client = BLEDevice::createClient();
  g_client->setClientCallbacks(&g_clientCb);

  if (!g_client->connect(g_targetAddr)) {
    Serial.println(F("[BLEC] connect() failed (timeout/refused)."));
    delete g_client; g_client = nullptr;
    bleCentralState = BCS_IDLE;
    return false;
  }
  BLERemoteService* svc = g_client->getService(BLEUUID(SERVICE_UUID));
  if (!svc) {
    Serial.println(F("[BLEC] BLE MIDI service not found on peer."));
    g_client->disconnect();
    bleCentralState = BCS_IDLE;
    return false;
  }
  g_remoteChar = svc->getCharacteristic(BLEUUID(CHARACTERISTIC_UUID));
  if (!g_remoteChar) {
    Serial.println(F("[BLEC] MIDI characteristic not found."));
    g_client->disconnect();
    bleCentralState = BCS_IDLE;
    return false;
  }
  bleCentralState = BCS_CONNECTED;
  Serial.printf("[BLEC] Connected to %s, MIDI ready.\n",
                g_targetAddr.toString().c_str());
  return true;
}

inline void bleCentralDisconnect() {
  if (g_client && g_client->isConnected()) g_client->disconnect();
  bleCentralState = BCS_IDLE;
  g_remoteChar = nullptr;
}

// True if we have an active outgoing connection we can write to
inline bool bleCentralCanWrite() {
  return bleCentralState == BCS_CONNECTED && g_remoteChar
      && g_client && g_client->isConnected();
}

// Write raw BLE MIDI packet via central GATT
inline void bleCentralWritePacket(const uint8_t* data, size_t len) {
  if (!bleCentralCanWrite()) return;
  g_remoteChar->writeValue((uint8_t*)data, len, false);  // write w/o response
}

// Request a connect on next poll iteration (non-blocking caller)
inline void bleCentralRequestConnect() {
  g_connectRequested = true;
}

// ---------------------------------------------------------------------------
// State machine pump - call from loop()
//
// Important: this function NEVER blocks for more than ~5ms in the worst case.
// All long-running operations (scan, connect) are deferred or async.
// ---------------------------------------------------------------------------
inline void bleCentralPoll() {
  if (bleMode == 0) {
    if (bleCentralState != BCS_IDLE) bleCentralDisconnect();
    g_connectRequested = false;
    return;
  }

  // Handle deferred connect request from CLI/web
  if (g_connectRequested && g_haveTarget && bleCentralState == BCS_IDLE) {
    g_connectRequested = false;
    bleCentralConnect();   // blocks ~1-5s but only on explicit user action
    return;
  }
  // If user asked to connect but we have no target, kick off a scan first
  if (g_connectRequested && !g_haveTarget && bleCentralState == BCS_IDLE) {
    g_connectRequested = false;  // consume; user can press again after scan
    bleCentralStartScan(5);
    return;
  }

  // Detect end-of-scan (non-blocking check)
  if (bleCentralState == BCS_SCANNING) {
    BLEScan* scan = BLEDevice::getScan();
    bool stillScanning = scan->isScanning();
    bool timedOut = (millis() - g_lastScanAt > 8000);
    if (!stillScanning || timedOut) {
      if (timedOut && stillScanning) scan->stop();
      bleCentralState = BCS_IDLE;
      scan->clearResults();
      if (g_haveTarget) {
        Serial.println(F("[BLEC] Scan finished, target identified. Use 'ble connect' to attach."));
        // In 'both' mode (2) we DON'T auto-connect; user must opt-in to
        // avoid stealing connections from WIDI's own auto-pairing logic.
      } else {
        Serial.println(F("[BLEC] Scan finished, no compatible device found."));
      }
    }
    return;
  }

  // Idle in central-only mode -> auto re-scan every 60s (less aggressive)
  // Don't auto-scan in 'both' mode - that's user-initiated only.
  if (bleCentralState == BCS_IDLE && bleMode == 1) {
    if (millis() - g_lastScanAt > 60000) {
      bleCentralStartScan(5);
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
