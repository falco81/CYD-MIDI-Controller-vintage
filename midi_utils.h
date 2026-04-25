#ifndef MIDI_UTILS_H
#define MIDI_UTILS_H

#include "common_definitions.h"

// Scale definitions
Scale scales[] = {
  {"Major", {0, 2, 4, 5, 7, 9, 11, 0}, 7},
  {"Minor", {0, 2, 3, 5, 7, 8, 10, 0}, 7},
  {"Dorian", {0, 2, 3, 5, 7, 9, 10, 0}, 7},
  {"Penta", {0, 2, 4, 7, 9, 0, 0, 0}, 5},
  {"Blues", {0, 3, 5, 6, 7, 10, 0, 0}, 6},
  {"Chrome", {0, 1, 2, 3, 4, 5, 6, 7}, 8}
};
const int NUM_SCALES = 6;

// ---------------------------------------------------------------------------
// BLE MIDI low-level
//
// Packet format (BLE MIDI 1.0 spec):
//   Header byte:    1ttttttt   timestamp high (bit6 always 1, bits 0..5 = ms high)
//   Timestamp byte: 1ttttttt   timestamp low (bit7 = 1, bits 0..6 = ms low)
//   ... MIDI data ...
//
// For multi-packet SysEx, each subsequent packet starts with a header byte;
// data continuation packets contain raw SysEx bytes (no timestamp before data),
// the final packet has timestamp byte before 0xF7.
// ---------------------------------------------------------------------------

static inline uint8_t bleMidiHeaderByte() {
  // High 6 bits of timestamp from millis()
  uint16_t t = (uint16_t)(millis() & 0x1FFF);
  return 0x80 | ((t >> 7) & 0x3F);
}

static inline uint8_t bleMidiTimestampByte() {
  uint16_t t = (uint16_t)(millis() & 0x1FFF);
  return 0x80 | (t & 0x7F);
}

// Forward decls from ble_central.h - we don't include it here to avoid
// pulling in BLEScan everywhere, but the symbols exist when both .h are
// compiled together in the .ino translation unit.
extern bool bleCentralCanWrite();
extern void bleCentralWritePacket(const uint8_t* data, size_t len);

// Centralized send: route to peripheral notify, central GATT write, or both
static inline void bleMidiSendPacket(const uint8_t* pkt, size_t len) {
  bool sentSomewhere = false;
  if (deviceConnected && pCharacteristic) {
    pCharacteristic->setValue((uint8_t*)pkt, len);
    pCharacteristic->notify();
    sentSomewhere = true;
  }
  if (bleCentralCanWrite()) {
    bleCentralWritePacket(pkt, len);
    sentSomewhere = true;
  }
  (void)sentSomewhere;
}

// Send a 3-byte channel voice message (NoteOn, NoteOff, CC, PitchBend, etc.)
void sendMidi3(uint8_t status, uint8_t d1, uint8_t d2) {
  if (!deviceConnected && !bleCentralCanWrite()) return;
  uint8_t pkt[5];
  pkt[0] = bleMidiHeaderByte();
  pkt[1] = bleMidiTimestampByte();
  pkt[2] = status;
  pkt[3] = d1 & 0x7F;
  pkt[4] = d2 & 0x7F;
  bleMidiSendPacket(pkt, 5);
}

// Send a 2-byte channel voice message (Program Change, Channel Pressure)
void sendMidi2(uint8_t status, uint8_t d1) {
  if (!deviceConnected && !bleCentralCanWrite()) return;
  uint8_t pkt[4];
  pkt[0] = bleMidiHeaderByte();
  pkt[1] = bleMidiTimestampByte();
  pkt[2] = status;
  pkt[3] = d1 & 0x7F;
  bleMidiSendPacket(pkt, 4);
}

// Send a single-byte real-time message (Clock 0xF8, Start 0xFA, Stop 0xFC, Continue 0xFB)
void sendMidiRT(uint8_t status) {
  if (!deviceConnected && !bleCentralCanWrite()) return;
  uint8_t pkt[3];
  pkt[0] = bleMidiHeaderByte();
  pkt[1] = bleMidiTimestampByte();
  pkt[2] = status;
  bleMidiSendPacket(pkt, 3);
}

// ---- Convenience wrappers ----
inline void sendNoteOn(uint8_t ch, uint8_t note, uint8_t vel) {
  sendMidi3(0x90 | (ch & 0x0F), note, vel);
}
inline void sendNoteOff(uint8_t ch, uint8_t note, uint8_t vel = 0) {
  sendMidi3(0x80 | (ch & 0x0F), note, vel);
}
inline void sendCC(uint8_t ch, uint8_t cc, uint8_t val) {
  sendMidi3(0xB0 | (ch & 0x0F), cc, val);
}
inline void sendPC(uint8_t ch, uint8_t pc) {
  sendMidi2(0xC0 | (ch & 0x0F), pc);
}

// Bank Select + Program Change combo (GM2/GS/XG style)
inline void sendBankProgram(uint8_t ch, uint8_t msb, uint8_t lsb, uint8_t pc) {
  if (msb != 0xFF) sendCC(ch, 0,  msb);
  if (lsb != 0xFF) sendCC(ch, 32, lsb);
  if (pc  != 0xFF) sendPC(ch, pc);
}

// ---------------------------------------------------------------------------
// SysEx with BLE MIDI chunking
//
// data should NOT include 0xF0 / 0xF7 - these are added automatically.
// Splits across multiple BLE packets if needed.
// ---------------------------------------------------------------------------
void sendSysEx(const uint8_t *data, size_t len) {
  if (!deviceConnected && !bleCentralCanWrite()) return;

  // Determine usable payload size from negotiated MTU (fallback 20)
  uint16_t maxPayload = (bleMtu > 23) ? (bleMtu - 3) : BLE_MIDI_PAYLOAD_MAX;
  if (maxPayload > 64) maxPayload = 64;  // sanity cap

  uint8_t buf[80];
  size_t total = len + 2;  // include F0 and F7
  size_t pos = 0;

  bool first = true;
  while (pos < total) {
    size_t bi = 0;
    buf[bi++] = bleMidiHeaderByte();

    if (first) {
      buf[bi++] = bleMidiTimestampByte();
      buf[bi++] = 0xF0;
      pos = 1;
      first = false;
    }

    while (pos < total && bi < maxPayload) {
      if (pos == total - 1) {
        if (bi + 2 > maxPayload) break;
        buf[bi++] = bleMidiTimestampByte();
        buf[bi++] = 0xF7;
        pos++;
      } else {
        buf[bi++] = data[pos - 1] & 0x7F;
        pos++;
      }
    }

    bleMidiSendPacket(buf, bi);
    delay(2);  // give BLE stack time between chunks
  }
}

// ---------------------------------------------------------------------------
// Common SysEx presets (universal + Roland GS + Yamaha XG + MT-32)
// ---------------------------------------------------------------------------
void sysexGmOn() {
  static const uint8_t d[] = {0x7E, 0x7F, 0x09, 0x01};
  sendSysEx(d, sizeof(d));
}

void sysexGm2On() {
  static const uint8_t d[] = {0x7E, 0x7F, 0x09, 0x03};
  sendSysEx(d, sizeof(d));
}

void sysexGsReset() {
  // Roland GS Reset: F0 41 10 42 12 40 00 7F 00 41 F7
  static const uint8_t d[] = {0x41, 0x10, 0x42, 0x12, 0x40, 0x00, 0x7F, 0x00, 0x41};
  sendSysEx(d, sizeof(d));
}

void sysexXgOn() {
  // Yamaha XG System On: F0 43 10 4C 00 00 7E 00 F7
  static const uint8_t d[] = {0x43, 0x10, 0x4C, 0x00, 0x00, 0x7E, 0x00};
  sendSysEx(d, sizeof(d));
}

void sysexMt32Reset() {
  // Roland MT-32 reset (All Parameters reset): F0 41 10 16 12 7F 00 00 01 01 F7
  // Address 0x7F0000 = ALL, data 01, checksum 01
  static const uint8_t d[] = {0x41, 0x10, 0x16, 0x12, 0x7F, 0x00, 0x00, 0x01, 0x01};
  sendSysEx(d, sizeof(d));
}

// All Notes Off + All Sound Off on a channel
void allNotesOff(uint8_t ch) {
  sendCC(ch, 120, 0);   // All Sound Off
  sendCC(ch, 123, 0);   // All Notes Off
}

void allNotesOffAll() {
  for (uint8_t ch = 0; ch < 16; ch++) allNotesOff(ch);
}

// ---------------------------------------------------------------------------
// Backward compatibility shim - some legacy mode files still call sendMIDI()
// with raw status (channel 0). New code should use sendNoteOn/Off/CC/etc.
// ---------------------------------------------------------------------------
void sendMIDI(uint8_t cmd, uint8_t note, uint8_t vel) {
  sendMidi3(cmd, note, vel);
}

int getNoteInScale(int scaleIndex, int degree, int octave) {
  if (scaleIndex >= NUM_SCALES) return 60;
  int actualDegree = degree % scales[scaleIndex].numNotes;
  int octaveOffset = degree / scales[scaleIndex].numNotes;
  int rootNote = 60;
  return rootNote + scales[scaleIndex].intervals[actualDegree] +
         ((octave - 4 + octaveOffset) * 12);
}

String getNoteNameFromMIDI(int midiNote) {
  static const char* noteNames[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
  int noteIndex = ((midiNote % 12) + 12) % 12;
  int octave = (midiNote / 12) - 1;
  return String(noteNames[noteIndex]) + String(octave);
}

void stopAllModes() {
  // Send All Notes Off on every channel - covers everything from any mode
  allNotesOffAll();
}

#endif
