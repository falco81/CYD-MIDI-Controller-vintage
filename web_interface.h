#ifndef WEB_INTERFACE_H
#define WEB_INTERFACE_H

// ---------------------------------------------------------------------------
// Web UI for the sequencer.
//
// This version assumes the ESP32 is in WiFi STA (station) mode and is
// connected to an external WiFi network (set up via WIFI mode in the menu).
// The web server starts on whatever IP DHCP gave us; check that IP on the
// WIFI screen.
//
// webStart() / webStop() can be called any time.  webStart() refuses to
// run if WiFi.status() != WL_CONNECTED.
// ---------------------------------------------------------------------------

#include <WiFi.h>
#include <FS.h>
// In ESP32 core 3.3.x, WebServer.h uses unqualified `FS` but FS.h only
// declares `fs::FS`. Bring it into scope before WebServer.h is parsed.
using fs::FS;
#include <WebServer.h>
#include "common_definitions.h"

extern SeqTrack    seqTracks[SEQ_TRACKS];
extern SeqStepCell seqPatterns[SEQ_PATTERNS][SEQ_TRACKS][SEQ_STEPS];
extern uint8_t     songChain[16];
extern uint8_t     songLen;
extern bool        songMode;
extern uint8_t     editPattern;
extern int         bpm;
extern bool        sequencerPlaying;
extern bool        sendMidiClock;

WebServer webServer(80);
bool webRunning = false;

// Map AppMode enum to short string id (matches `mode <n>` CLI keyword)
static const char* appModeName(AppMode m) {
  switch (m) {
    case MENU:             return "menu";
    case KEYBOARD:         return "keys";
    case SEQUENCER:        return "seq";
    case BOUNCING_BALL:    return "zen";
    case PHYSICS_DROP:     return "drop";
    case RANDOM_GENERATOR: return "rng";
    case XY_PAD:           return "xy";
    case ARPEGGIATOR:      return "arp";
    case GRID_PIANO:       return "grid";
    case AUTO_CHORD:       return "chord";
    case LFO:              return "lfo";
    case MODULE_CONFIG:    return "mods";
    case WIFI_CONFIG:      return "wifi";
  }
  return "?";
}

static const char WEB_INDEX[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>CYD MIDI Controller</title>
<style>
*{box-sizing:border-box;margin:0;padding:0}
:root{
  --bg:#0d1117;--surface:#161b22;--border:#30363d;--border2:#21262d;
  --tx:#c9d1d9;--tx2:#8b949e;--tx3:#484f58;
  --blue:#58a6ff;--green:#3fb950;--red:#f85149;--accent:#79c0ff;
  --gbg:#238636;--rbg:#b62324;--bbg:#1f6feb;--gray:#21262d;
  --ghi:#2ea043;--rhi:#da3633;--bhi:#388bfd;--grhi:#30363d;
  --r:8px;--rs:5px;
}
html,body{height:100%;font-family:'Courier New',monospace;background:var(--bg);color:var(--tx)}
body{display:flex;flex-direction:column;padding:clamp(8px,2vw,20px);gap:clamp(6px,1.2vw,14px);min-height:100vh}
h1{color:var(--blue);font-size:clamp(1rem,2.5vw,1.4rem)}
.sub{color:var(--tx2);font-size:clamp(.7rem,1.5vw,.85rem)}
.tabs{display:flex;gap:4px;border-bottom:1px solid var(--border);flex-wrap:wrap}
.tab{padding:clamp(5px,1vw,9px) clamp(10px,2vw,20px);cursor:pointer;color:var(--tx2);border:1px solid transparent;border-bottom:none;border-radius:6px 6px 0 0;font-size:clamp(.75rem,1.5vw,.9rem);user-select:none;position:relative;bottom:-1px}
.tab.active{color:var(--tx);background:var(--surface);border-color:var(--border)}
.panel{display:none;flex-direction:column;gap:clamp(6px,1vw,12px);min-height:0}
.panel.active{display:flex}
.card{background:var(--surface);border:1px solid var(--border);border-radius:var(--r);padding:clamp(8px,1.5vw,16px)}
.ct{font-size:clamp(.68rem,1.3vw,.8rem);color:var(--tx2);text-transform:uppercase;letter-spacing:.06em;margin-bottom:clamp(6px,1vw,10px)}
.sbar{display:flex;align-items:center;gap:clamp(6px,1vw,10px);flex-wrap:wrap}
.badge{padding:2px clamp(6px,1vw,12px);border-radius:20px;font-size:clamp(.68rem,1.3vw,.8rem);font-weight:bold}
.badge.on{background:#1f4b2e;color:var(--green);border:1px solid var(--green)}
.badge.off{background:#3b1f1f;color:var(--red);border:1px solid var(--red)}
.badge.def{background:#1f3a5f;color:var(--blue);border:1px solid var(--bbg)}
.btn{display:inline-flex;align-items:center;gap:4px;padding:clamp(4px,.8vw,6px) clamp(8px,1.5vw,14px);border:none;border-radius:var(--rs);cursor:pointer;font-size:clamp(.7rem,1.3vw,.82rem);font-weight:bold;font-family:inherit;white-space:nowrap;transition:.12s}
.g{background:var(--gbg);color:#fff}.g:hover{background:var(--ghi)}
.r{background:var(--rbg);color:#fff}.r:hover{background:var(--rhi)}
.b{background:var(--bbg);color:#fff}.b:hover{background:var(--bhi)}
.gr{background:var(--gray);color:var(--tx);border:1px solid var(--border)}.gr:hover{background:var(--grhi)}
.yw{background:#7d4e17;color:#e3b341;border:1px solid #9e6a03}.yw:hover{background:#9e6a03}
.btn:disabled{opacity:.4;cursor:not-allowed}
.tb{display:flex;gap:clamp(4px,.8vw,8px);margin-bottom:clamp(6px,1vw,10px);flex-wrap:wrap;align-items:center}
.cfg-row{display:flex;align-items:center;gap:10px;margin-bottom:8px;flex-wrap:wrap}
.cfg-lbl{color:var(--tx2);font-size:clamp(.7rem,1.3vw,.82rem);white-space:nowrap;width:160px;min-width:160px}
.cfg-inp{flex:1;background:var(--bg);border:1px solid var(--border);border-radius:var(--rs);color:var(--tx);padding:clamp(4px,.7vw,7px) 10px;font-family:inherit;font-size:clamp(.75rem,1.4vw,.88rem);min-width:120px}
.cfg-inp:focus{outline:none;border-color:var(--blue)}
select.cfg-inp{cursor:pointer}
.si-tbl{width:100%;table-layout:auto;border-collapse:collapse;font-size:clamp(.72rem,1.4vw,.88rem)}
.si-tbl td{padding:clamp(3px,.6vw,6px) clamp(4px,.8vw,8px);border-bottom:1px solid var(--bg);vertical-align:top}
.si-tbl tr:last-child td{border-bottom:none}
.si-tbl td:first-child{color:var(--tx2);white-space:nowrap;width:1%;padding-right:clamp(12px,2vw,24px)}
.si-tbl td:last-child{color:var(--tx)}
.si-ok{color:var(--green)!important}
.si-err{color:var(--red)!important}
.si-warn{color:#e3b341!important}
.si-bar{height:6px;background:var(--border2);border-radius:3px;overflow:hidden;margin-top:3px}
.si-bar-i{height:100%;border-radius:3px;background:var(--bbg)}
.sp{display:none;width:13px;height:13px;border:2px solid var(--border);border-top-color:var(--blue);border-radius:50%;animation:spin .7s linear infinite;vertical-align:middle;margin-left:5px}
@keyframes spin{to{transform:rotate(360deg)}}
.tog{position:relative;display:inline-block;width:40px;height:22px;flex-shrink:0}
.tog input{opacity:0;width:0;height:0;position:absolute}
.tog-sl{position:absolute;inset:0;background:var(--border2);border-radius:11px;cursor:pointer;transition:.25s}
.tog-sl:before{content:"";position:absolute;width:16px;height:16px;left:3px;top:50%;transform:translateY(-50%);background:#fff;border-radius:50%;box-shadow:0 1px 3px rgba(0,0,0,.3);transition:.25s}
.tog input:checked+.tog-sl{background:var(--green)}
.tog input:checked+.tog-sl:before{transform:translateX(18px) translateY(-50%)}
/* Sequencer step grid */
.grid{display:grid;gap:2px;margin-top:8px;overflow-x:auto;padding-bottom:4px}
.grid.g16{grid-template-columns:60px repeat(16,minmax(20px,1fr))}
.grid.g64{grid-template-columns:60px repeat(64,minmax(11px,1fr));font-size:.65rem}
.grid .tname{padding:6px 4px;font-size:.78rem;color:var(--tx);background:var(--bg);border:1px solid var(--border);border-radius:3px;cursor:pointer;text-align:center;display:flex;align-items:center;justify-content:center;white-space:nowrap;overflow:hidden}
.grid .tname.muted{color:var(--tx3);background:#2a1212}
/* Cells: subtle dark background, NO border by default - cleaner look */
.grid .cell{aspect-ratio:1;background:#1a1f2a;border:1px solid transparent;border-radius:2px;cursor:pointer;transition:background .08s;min-height:18px}
.grid.g64 .cell{min-height:14px;border-radius:1px}
.grid .cell.on{background:var(--gbg);border-color:var(--ghi)}
/* Beat marker: every 4th step has a slightly brighter background tint */
.grid .cell.beat{background:#22293a}
.grid .cell.on.beat{background:var(--gbg)}
/* Playhead: bright yellow column highlight - prominent and easy to see */
.grid .cell.play{background:rgba(227,179,65,.35)!important;border-color:#e3b341!important;box-shadow:inset 0 0 0 2px #e3b341}
.grid .cell.on.play{background:#f5c84a!important;border-color:#fff!important;box-shadow:inset 0 0 0 2px #fff}
.grid .cell:hover{filter:brightness(1.5)}
.pgs{display:flex;gap:4px;margin:8px 0;flex-wrap:wrap}
.pg{background:var(--gray);color:var(--tx);border:1px solid var(--border);padding:5px 12px;border-radius:var(--rs);cursor:pointer;font-family:inherit;font-size:.85rem;font-weight:bold}
.pg.active{background:var(--bbg);border-color:var(--bhi);color:#fff}
.scrollarea{display:flex;flex-direction:column;gap:clamp(6px,1vw,12px);overflow-y:auto;flex:1;min-height:0}
#log{background:#010409;border:1px solid var(--border2);border-radius:var(--rs);padding:clamp(8px,1.5vw,14px);font-size:clamp(.72rem,1.4vw,.85rem);color:var(--green);min-height:300px;height:60vh;overflow-y:auto;font-family:monospace;white-space:pre-wrap;word-break:break-all}
#conOut{background:#010409;border:1px solid var(--border2);border-radius:var(--rs);padding:10px;font-size:.75rem;color:#9fa;min-height:200px;height:40vh;overflow:auto;font-family:'Courier New',monospace;white-space:pre;line-height:1.3;tab-size:4}
.muted-text{color:var(--tx2);font-size:.78rem;margin-top:4px}
.note{font-size:.75rem;color:var(--tx2);margin-left:8px}
.row-flex{display:flex;gap:8px;align-items:center;flex-wrap:wrap}
table.tk{width:100%;border-collapse:collapse;font-size:clamp(.72rem,1.3vw,.85rem)}
table.tk th{text-align:left;color:var(--tx2);font-weight:normal;padding:6px 4px;border-bottom:1px solid var(--border)}
table.tk td{padding:4px;border-bottom:1px solid var(--border2);vertical-align:middle}
table.tk input,table.tk select{background:var(--bg);border:1px solid var(--border);color:var(--tx);padding:3px 5px;border-radius:3px;font-family:inherit;font-size:.78rem;width:100%}
table.tk input.nm{width:80px}
table.tk input.num{width:55px;text-align:right}
.muted-row td{color:var(--tx3)}
/* Modal popup - CDROM-style (.mbg backdrop, .md card) */
.mbg{display:none;position:fixed;top:0;left:0;right:0;bottom:0;width:100vw;height:100vh;background:rgba(0,0,0,.75);z-index:9999;align-items:center;justify-content:center}
.mbg.show{display:flex!important}
.md{background:var(--surface);border:1px solid var(--border);border-radius:var(--r);padding:clamp(14px,2vw,22px);min-width:280px;max-width:480px;width:90%;box-shadow:0 10px 40px rgba(0,0,0,.6)}
.md h3{margin-bottom:12px;font-size:1.05rem;color:var(--blue)}
.mdb{display:flex;gap:8px;justify-content:flex-end;margin-top:14px}
</style>
</head>
<body>
<div>
  <h1>&#127925; CYD MIDI Controller</h1>
  <p class="sub">8-track BLE MIDI sequencer for vintage modules &mdash; MT-32 / SC-55 / SC-88 / MU2000ex</p>
</div>

<div class="tabs">
  <div class="tab active" data-tab="seq">&#127911; Sequencer</div>
  <div class="tab" data-tab="trk">&#127908; Tracks</div>
  <div class="tab" data-tab="sng">&#128214; Song</div>
  <div class="tab" data-tab="mod">&#127932; Modules</div>
  <div class="tab" data-tab="perf">&#127907; Modes</div>
  <div class="tab" data-tab="sts">&#128268; Status</div>
  <div class="tab" data-tab="cfg">&#9881; Config</div>
  <div class="tab" data-tab="log">&#128203; Log &amp; Console</div>
</div>

<div class="panel active" id="seq">
  <div class="card">
    <div class="ct">&#127908; Transport</div>
    <div class="sbar" id="hdr"></div>
    <div class="tb" style="margin-top:10px">
      <button id="pbtn" class="btn g" onclick="post('/api/play')">&#9654; Play</button>
      <button class="btn r" onclick="post('/api/panic')">&#9888; Panic</button>
      <button class="btn b" onclick="post('/api/save')">&#128190; Save</button>
      <button class="btn gr" onclick="post('/api/clear')">Clear pattern</button>
      <span class="cfg-lbl" style="width:auto">BPM</span>
      <input type="number" class="cfg-inp" id="bpm" min="40" max="240" style="width:80px;flex:0 0 80px" onchange="postVal('/api/bpm',this.value)">
    </div>
  </div>
  <div class="card">
    <div class="ct">&#127911; Pattern</div>
    <div class="row-flex">
      <span class="cfg-lbl" style="width:auto">Edit pattern</span>
      <div class="pgs" id="patSel">
        <button class="pg active" data-p="0">A</button>
        <button class="pg" data-p="1">B</button>
        <button class="pg" data-p="2">C</button>
        <button class="pg" data-p="3">D</button>
      </div>
      <span class="cfg-lbl" style="width:auto;margin-left:20px">View</span>
      <div class="pgs" id="viewSel">
        <button class="pg active" data-view="all">All 64</button>
        <button class="pg" data-view="follow">Follow 16</button>
      </div>
    </div>
    <div class="row-flex" id="pageRow" style="display:none;margin-top:6px">
      <span class="cfg-lbl" style="width:auto">Page</span>
      <div class="pgs" id="pageSel">
        <button class="pg active" data-pg="auto">Auto</button>
        <button class="pg" data-pg="0">1-16</button>
        <button class="pg" data-pg="1">17-32</button>
        <button class="pg" data-pg="2">33-48</button>
        <button class="pg" data-pg="3">49-64</button>
      </div>
      <span id="viewHint" style="font-size:.75rem;color:var(--tx2);margin-left:8px"></span>
    </div>
    <div id="grid"></div>
  </div>
  <div class="card">
    <div class="ct">&#127925; Import Standard MIDI File (.mid)</div>
    <div style="font-size:.85rem;color:var(--tx2);margin-bottom:10px">
      Upload a .mid file. Two playback modes available:
      <br><b>MIDI Player</b> (recommended): exact timeline playback with note durations,
      tempo changes, polyphony, all CCs. Works for any imported .mid file.
      <br><b>Step Grid</b>: classic 16th-note quantized 8&times;64 sequencer (manual edit, less accurate for imports).
    </div>
    <div class="row-flex" style="margin-bottom:10px">
      <span class="cfg-lbl" style="width:auto">Playback Mode</span>
      <div class="pgs" id="seqModeSel">
        <button class="pg" data-mode="0">Step Grid</button>
        <button class="pg active" data-mode="1">MIDI Player</button>
      </div>
      <span id="seqModeInfo" style="font-size:.78rem;color:var(--tx2);margin-left:10px"></span>
    </div>
    <div class="row-flex">
      <input type="file" id="midiFile" accept=".mid,.midi,audio/midi" style="flex:1">
      <button class="btn g" id="midiImportBtn" onclick="midiImport()">&#128229; Import</button>
    </div>
    <div id="midiStatus" style="margin-top:10px;padding:8px;border:1px solid var(--border);border-radius:6px;background:var(--bg);font-size:.82rem;font-family:monospace;color:var(--tx2);display:none;white-space:pre-wrap"></div>
    <div id="midiOverride" style="margin-top:10px;display:none"></div>
  </div>
</div>

<div class="panel" id="trk">
  <div class="card">
    <div class="ct">&#127908; 8 tracks &mdash; per-track configuration</div>
    <table class="tk"><thead>
      <tr><th>#</th><th>Name</th><th>Ch</th><th>Note</th><th>Vel</th><th>Gate</th><th>MSB</th><th>LSB</th><th>PC</th><th>Mute</th></tr>
    </thead><tbody id="trkBody"></tbody></table>
  </div>
</div>

<div class="panel" id="sng">
  <div class="card">
    <div class="ct">&#128214; Song chain</div>
    <div class="cfg-row">
      <label class="cfg-lbl">Song mode</label>
      <label class="tog"><input type="checkbox" id="songModeTog" onchange="postVal('/api/songmode',this.checked?1:0)"><span class="tog-sl"></span></label>
      <span class="note">When ON, sequencer plays patterns in the order below, then loops</span>
    </div>
    <div id="songBody"></div>
  </div>
</div>

<div class="panel" id="mod">
  <div class="scrollarea">
    <div class="card">
      <div class="ct">&#128227; SysEx resets</div>
      <div class="tb">
        <button class="btn b" onclick="post('/api/sysex/gm')">GM On</button>
        <button class="btn b" onclick="post('/api/sysex/gm2')">GM2 On</button>
        <button class="btn b" onclick="post('/api/sysex/gs')">GS Reset (SC-55/88)</button>
        <button class="btn b" onclick="post('/api/sysex/xg')">XG On (MU2000)</button>
        <button class="btn b" onclick="post('/api/sysex/mt32')">MT-32 Reset</button>
        <button class="btn yw" onclick="post('/api/sysex/all')">ALL INIT</button>
      </div>
      <div class="muted-text">Sends the corresponding SysEx via BLE MIDI to all connected modules.</div>
    </div>
    <div class="card">
      <div class="ct">&#127932; Patch picker</div>
      <div class="cfg-row">
        <label class="cfg-lbl">Module</label>
        <select class="cfg-inp" id="modSel" onchange="renderPatches()">
          <option value="0">Roland MT-32</option>
          <option value="1">Roland SC-55mk2</option>
          <option value="2">Roland SC-88 Pro</option>
          <option value="3">Yamaha MU2000ex</option>
        </select>
        <label class="cfg-lbl">Send to</label>
        <select class="cfg-inp" id="patchDest">
          <option value="ch:1">Channel 1</option><option value="ch:2">Channel 2</option><option value="ch:3">Channel 3</option><option value="ch:4">Channel 4</option>
          <option value="ch:5">Channel 5</option><option value="ch:6">Channel 6</option><option value="ch:7">Channel 7</option><option value="ch:8">Channel 8</option>
          <option value="ch:9">Channel 9</option><option value="ch:10">Channel 10 (drums)</option><option value="ch:11">Channel 11</option><option value="ch:12">Channel 12</option>
          <option value="ch:13">Channel 13</option><option value="ch:14">Channel 14</option><option value="ch:15">Channel 15</option><option value="ch:16">Channel 16</option>
          <option value="track:1">Track 1 (assign)</option><option value="track:2">Track 2</option><option value="track:3">Track 3</option><option value="track:4">Track 4</option>
          <option value="track:5">Track 5</option><option value="track:6">Track 6</option><option value="track:7">Track 7</option><option value="track:8">Track 8</option>
        </select>
      </div>
      <div id="patchList" style="max-height:400px;overflow-y:auto;border:1px solid var(--border);border-radius:var(--rs);padding:8px;background:var(--bg);font-size:.78rem"></div>
    </div>
  </div>
</div>

<!-- ===================== MODES (Performance) ===================== -->
<div class="panel" id="perf">
  <div class="scrollarea">
    <div class="card">
      <div class="ct">&#127907; Performance modes (touchscreen apps)</div>
      <div style="font-size:.78rem;color:var(--tx2);margin-bottom:10px">
        Click a mode to activate it on the touchscreen. Most modes are interactive (require touch input) - they keep the sequencer running in the background. Only one mode is active at a time.
      </div>
      <div id="modeGrid" style="display:grid;grid-template-columns:repeat(auto-fill,minmax(140px,1fr));gap:8px;margin-bottom:8px"></div>
      <div style="margin-top:10px;padding:10px;background:var(--bg);border-radius:var(--rs);border:1px solid var(--border)">
        <div style="font-size:.78rem;color:var(--tx2);margin-bottom:4px">Currently on touchscreen:</div>
        <div id="curModeText" style="font-family:monospace;color:var(--accent);font-size:.95rem">-</div>
      </div>
    </div>

    <!-- Per-mode parameter cards (visible based on active mode) -->
    <div class="card" id="modeKeysCard" style="display:none">
      <div class="ct">&#9000;&#65039; Keyboard mode</div>
      <div style="font-size:.78rem;color:var(--tx2)">
        Touchscreen shows a one-octave keyboard. Tap keys to play notes via BLE MIDI. Use the on-screen octave +/- to shift range.<br><br>
        <b>This mode is touchscreen-interactive only.</b> The sequencer keeps running in the background.
      </div>
    </div>

    <div class="card" id="modeArpCard" style="display:none">
      <div class="ct">&#127932; Arpeggiator mode</div>
      <div style="font-size:.78rem;color:var(--tx2)">
        Touchscreen lets you select a scale, hold notes, and the arpeggiator plays them in patterns. Tap-to-hold on the on-screen keys.<br><br>
        <b>Interactive on touchscreen.</b> Mode parameters (scale, octaves, pattern) are configured through the touchscreen UI.
      </div>
    </div>

    <div class="card" id="modeChordCard" style="display:none">
      <div class="ct">&#127907; Auto Chord mode</div>
      <div style="font-size:.78rem;color:var(--tx2)">
        Touchscreen displays chord buttons (I-vi-IV-V etc.) for the selected key. Tap a button to trigger the full chord via BLE MIDI.<br><br>
        <b>Interactive on touchscreen.</b>
      </div>
    </div>

    <div class="card" id="modeGridCard" style="display:none">
      <div class="ct">&#9783; Grid Piano mode</div>
      <div style="font-size:.78rem;color:var(--tx2)">
        Launchpad-style 8&times;8 note grid on the touchscreen. Tap cells to trigger notes. Layout follows a configurable scale.<br><br>
        <b>Interactive on touchscreen.</b>
      </div>
    </div>

    <div class="card" id="modeXyCard" style="display:none">
      <div class="ct">&#10010; XY Pad mode</div>
      <div style="font-size:.78rem;color:var(--tx2)">
        2D pad on the touchscreen. X axis = MIDI note (within scale), Y axis = velocity or modulation CC. Drag finger to perform.<br><br>
        <b>Interactive on touchscreen.</b>
      </div>
    </div>

    <div class="card" id="modeLfoCard" style="display:none">
      <div class="ct">&#8767; LFO mode</div>
      <div style="font-size:.78rem;color:var(--tx2)">
        Software-driven low-frequency oscillator that streams MIDI CC values to a target controller (e.g. CC 1 = mod wheel, CC 74 = filter cutoff).<br><br>
        Use this on vintage synths to modulate parameters without hardware LFO. Touchscreen has rate / depth / waveform controls.
      </div>
    </div>

    <div class="card" id="modeRngCard" style="display:none">
      <div class="ct">&#127922; Random Generator mode</div>
      <div style="font-size:.78rem;color:var(--tx2)">
        Random note generator that triggers notes within a scale at a configurable rate and density. Touchscreen has the scale/rate/density controls.<br><br>
        Useful for creating chaotic/generative MIDI streams to vintage modules.
      </div>
    </div>

    <div class="card" id="modeZenCard" style="display:none">
      <div class="ct">&#9899; Bouncing Ball (Zen)</div>
      <div style="font-size:.78rem;color:var(--tx2)">
        A ball bounces around the touchscreen. Each bounce triggers a note. Visual / generative MIDI source - just sit back and watch.<br><br>
        <b>Touchscreen visualization only.</b>
      </div>
    </div>

    <div class="card" id="modeDropCard" style="display:none">
      <div class="ct">&#128167; Physics Drop</div>
      <div style="font-size:.78rem;color:var(--tx2)">
        Tap to drop balls; gravity pulls them down through pegs. Each peg-collision plays a note. Plinko-style MIDI.<br><br>
        <b>Touchscreen-interactive only.</b>
      </div>
    </div>

    <div class="card" id="modeSeqCard" style="display:none">
      <div class="ct">&#127911; Sequencer mode</div>
      <div style="font-size:.78rem;color:var(--tx2)">
        Returns the touchscreen to the 8-track step sequencer view. The sequencer engine itself runs continuously regardless of which mode is active - this just selects what's drawn on screen.
      </div>
    </div>

    <div class="card" id="modeMenuCard" style="display:none">
      <div class="ct">&#128464;&#65039; Menu</div>
      <div style="font-size:.78rem;color:var(--tx2)">
        Touchscreen home screen with icons for all modes. Useful when you want to navigate manually on the device.
      </div>
    </div>
  </div>
</div>

<div class="panel" id="sts">
  <div style="display:flex;align-items:center;gap:8px;margin-bottom:2px">
    <button class="btn b" onclick="loadSysinfo()" id="siBtn">&#8635; Refresh</button>
    <span class="sp" id="siSp"></span>
    <span id="siTime" style="font-size:.75rem;color:var(--tx3)"></span>
  </div>
  <div class="scrollarea">
    <div class="card"><div class="ct">&#128246; WiFi</div><table class="si-tbl" id="siWifi"></table></div>
    <div class="card"><div class="ct">&#128249; BLE MIDI</div><table class="si-tbl" id="siBle"></table></div>
    <div class="card"><div class="ct">&#127911; Sequencer</div><table class="si-tbl" id="siSeq"></table></div>
    <div class="card"><div class="ct">&#9881; System</div><table class="si-tbl" id="siSys"></table></div>
  </div>
</div>

<div class="panel" id="cfg">
  <div class="scrollarea">
    <div class="card">
      <div class="ct">&#128246; WiFi</div>
      <div class="row-flex" style="margin-bottom:10px">
        <button class="btn b" onclick="cfgScanWifi()" id="scanBtn">&#128269; Scan networks</button>
        <span class="sp" id="scanSp"></span>
      </div>
      <div id="scanResults" style="margin-bottom:10px;display:none">
        <select id="ssidSelect" class="cfg-inp" style="width:100%" onchange="cfgPickSsid()">
          <option value="">-- select network --</option>
        </select>
      </div>
      <div class="cfg-row"><label class="cfg-lbl">SSID</label>
        <input class="cfg-inp" id="cfgSsid" type="text" placeholder="Network name" autocomplete="off">
      </div>
      <div class="cfg-row"><label class="cfg-lbl">Password</label>
        <input class="cfg-inp" id="cfgPass" type="password" placeholder="Leave empty to keep current" autocomplete="new-password">
      </div>
      <div class="cfg-row" style="margin-top:8px">
        <button class="btn g" onclick="cfgSaveWifi()">&#128190; Save and connect</button>
        <button class="btn gr" onclick="cfgWifiDisconnect()">Disconnect</button>
        <button class="btn r" onclick="cfgWifiForget()">Forget credentials</button>
      </div>
    </div>

    <div class="card">
      <div class="ct">&#128249; BLE MIDI</div>
      <div class="cfg-row"><label class="cfg-lbl">Device name</label>
        <input class="cfg-inp" id="cfgBleName" type="text" maxlength="28" placeholder="CYD MIDI">
      </div>
      <div class="cfg-row"><label class="cfg-lbl">TX power</label>
        <select class="cfg-inp" id="cfgBleTx">
          <option value="-12">-12 dBm (low)</option>
          <option value="-9">-9 dBm</option>
          <option value="-6">-6 dBm</option>
          <option value="-3">-3 dBm</option>
          <option value="0">0 dBm</option>
          <option value="3">+3 dBm</option>
          <option value="6">+6 dBm</option>
          <option value="9" selected>+9 dBm (max, default)</option>
        </select>
      </div>
      <div class="cfg-row"><label class="cfg-lbl">Mode</label>
        <select class="cfg-inp" id="cfgBleMode" onchange="cfgSaveBleMode()">
          <option value="peripheral" selected>Peripheral &mdash; WIDI connects to us (default)</option>
          <option value="central">Central &mdash; we connect to WIDI by MAC</option>
          <option value="both">Both &mdash; advertise + manual scan/connect</option>
        </select>
      </div>
      <div class="cfg-row"><label class="cfg-lbl">Saved peer (MAC)</label>
        <span id="cfgBleSavedMac" style="color:var(--accent);font-family:monospace;flex:1">(none)</span>
        <button class="btn r" onclick="bleForgetMac()">Forget MAC</button>
      </div>
      <div class="cfg-row" style="margin-top:8px">
        <button class="btn g" onclick="cfgSaveBle()">&#128190; Save name &amp; TX power</button>
        <button class="btn gr" onclick="bleDisconnect()">Disconnect</button>
        <button class="btn yw" onclick="bleUnbond()">Unbond peers</button>
        <button class="btn gr" onclick="bleRestart()">Restart adv</button>
      </div>

      <div style="margin-top:14px;border-top:1px solid var(--border);padding-top:10px">
        <div class="ct">&#128269; Pair with BLE MIDI peripheral (central mode)</div>
        <div class="row-flex" style="margin-bottom:8px">
          <button class="btn b" onclick="blecScan()" id="blecScanBtn">&#128269; Scan BT devices</button>
          <label style="display:inline-flex;align-items:center;gap:6px;font-size:.82rem;color:var(--tx)">
            <input type="checkbox" id="blecMidiOnly" checked onchange="renderBlecResults(window.lastBlecData||{results:[]})" style="margin:0">
            <span>Only BLE MIDI</span>
          </label>
          <span class="sp" id="blecSp"></span>
          <span id="blecStatus" style="font-size:.8rem;color:var(--tx2)"></span>
        </div>
        <div id="blecResults" style="background:var(--bg);border:1px solid var(--border);border-radius:var(--rs);min-height:80px;max-height:300px;overflow-y:auto;padding:6px"></div>
        <div class="muted-text" style="margin-top:6px">
          <b>Tips for finding WIDI Thru6 BT:</b><br>
          1. Make sure WIDI is powered on and NOT already connected to phone/iPad/Mac (disconnect it there first - peripherals don't advertise while connected)<br>
          2. WIDI must be in pairing mode (default after power-on for 60s; some models have a button)<br>
          3. Uncheck "Only BLE MIDI" if you want to see all nearby Bluetooth devices<br>
          4. If WIDI doesn't appear, click "Scan" again - some peripherals advertise slowly
        </div>
      </div>
    </div>

    <div class="card">
      <div class="ct">&#128253; Display (touchscreen)</div>
      <div class="cfg-row">
        <label class="cfg-lbl">Touchscreen</label>
        <label class="tog"><input type="checkbox" id="cfgDisplay" onchange="cfgSaveDisplay()"><span class="tog-sl"></span></label>
        <span class="note">OFF = headless mode (BLE/web/CLI still work)</span>
      </div>
    </div>

    <div class="card">
      <div class="ct">&#127911; Sequencer defaults</div>
      <div class="cfg-row"><label class="cfg-lbl">BPM</label>
        <input class="cfg-inp" id="cfgBpm" type="number" min="40" max="240" style="flex:0 0 90px">
      </div>
      <div class="cfg-row"><label class="cfg-lbl">Swing</label>
        <input class="cfg-inp" id="cfgSwing" type="number" min="0" max="30" style="flex:0 0 90px">
        <span class="note">% (0..30)</span>
      </div>
      <div class="cfg-row"><label class="cfg-lbl">MIDI Clock OUT</label>
        <label class="tog"><input type="checkbox" id="cfgClock"><span class="tog-sl"></span></label>
        <span class="note">24 PPQN clock to external sequencers</span>
      </div>
      <div class="cfg-row"><label class="cfg-lbl">Song mode</label>
        <label class="tog"><input type="checkbox" id="cfgSongMode"><span class="tog-sl"></span></label>
      </div>
      <div class="cfg-row" style="margin-top:8px">
        <button class="btn g" onclick="cfgSaveSeq()">&#128190; Save sequencer settings</button>
      </div>
    </div>

    <div class="card">
      <div class="ct">&#9881; System / NVS</div>
      <div class="row-flex">
        <button class="btn yw" onclick="cfgClearNvs('seq')">Clear sequencer NVS</button>
        <button class="btn yw" onclick="cfgClearNvs('wifi')">Clear WiFi NVS</button>
        <button class="btn yw" onclick="cfgClearNvs('ble')">Clear BLE NVS</button>
        <button class="btn r" onclick="cfgClearNvs('config')">Factory reset (all NVS)</button>
        <button class="btn r" onclick="cfgReboot()">&#9851; Reboot</button>
      </div>
      <div class="muted-text">Factory reset wipes ALL settings. You'll need to re-enter WiFi and BLE settings after reboot.</div>
    </div>
  </div>
</div>

<div class="panel" id="log">
  <div class="card">
    <div class="ct">&#128187; Serial command console</div>
    <div class="row-flex" style="margin-bottom:8px">
      <input id="cmdInput" class="cfg-inp" type="text" style="flex:1;min-width:200px" placeholder="Type 'help' for command list..." onkeypress="if(event.key=='Enter')sendCmd()">
      <button class="btn g" onclick="sendCmd()">Send</button>
    </div>
    <div class="row-flex" style="margin-bottom:6px;flex-wrap:wrap;gap:6px">
      <span class="cfg-lbl" style="width:auto">Quick:</span>
      <button class="btn gr" onclick="quickCmd('help')">help</button>
      <button class="btn gr" onclick="quickCmd('status')">status</button>
      <button class="btn gr" onclick="quickCmd('show config')">show config</button>
      <button class="btn gr" onclick="quickCmd('show tracks')">show tracks</button>
      <button class="btn gr" onclick="quickCmd('show pattern A')">show pattern A</button>
      <button class="btn gr" onclick="quickCmd('show song')">show song</button>
      <button class="btn gr" onclick="quickCmd('heap')">heap</button>
    </div>
    <div id="conOut"></div>
  </div>
  <div class="card" style="display:flex;flex-direction:column;flex:1;min-height:0">
    <div class="ct">&#128203; Firmware log (Serial mirror)</div>
    <div class="row-flex" style="margin-bottom:8px">
      <label class="row-flex"><input type="checkbox" id="livelog" checked> <span class="cfg-lbl" style="width:auto">Live update</span></label>
      <label class="row-flex"><input type="checkbox" id="autoscroll" checked> <span class="cfg-lbl" style="width:auto">Auto-scroll</span></label>
      <button class="btn gr" onclick="clearLog()">Clear view</button>
      <button class="btn b" onclick="pollLog()">&#8635; Refresh</button>
    </div>
    <div id="logBody" style="background:#010409;border:1px solid var(--border2);border-radius:var(--rs);padding:14px;font-size:.85rem;color:var(--green);min-height:300px;height:60vh;overflow:auto;font-family:'Courier New',monospace;white-space:pre;line-height:1.3;tab-size:4"></div>
  </div>
</div>

<!-- ===================== MODAL POPUP (CDROM-style) ===================== -->
<div class="mbg" id="modalBg">
  <div class="md">
    <h3 id="modalTitle"></h3>
    <div id="modalBody" style="margin-bottom:14px;color:var(--tx);font-size:.9rem;line-height:1.5"></div>
    <div class="mdb" id="modalButtons"></div>
  </div>
</div>

<!-- ===================== REBOOT COUNTDOWN OVERLAY (CDROM-style) ===================== -->
<div id="rebootProgress" style="display:none;position:fixed;top:0;left:0;right:0;bottom:0;width:100vw;height:100vh;background:rgba(0,0,0,.85);z-index:9998;align-items:center;justify-content:center">
  <div style="background:var(--surface);border:1px solid var(--border);border-radius:var(--r);padding:28px 32px;min-width:260px;max-width:360px;width:90%;text-align:center;box-shadow:0 10px 40px rgba(0,0,0,.6)">
    <div style="font-size:2.8rem;font-weight:bold;color:#e3b341;line-height:1;margin-bottom:8px" id="rebootProgressTxt">12s</div>
    <div style="font-size:.85rem;color:var(--tx2);margin-bottom:16px" id="rebootProgressSub">Rebooting&hellip;</div>
    <div style="height:6px;background:var(--border2);border-radius:3px;overflow:hidden">
      <div id="rebootProgressBar" style="height:100%;width:0%;background:#e3b341;border-radius:3px;transition:width .9s linear"></div>
    </div>
  </div>
</div>

<!-- BLE GATT connecting overlay - shows while firmware is in middle of pairing -->
<div id="bleConnectOverlay" style="display:none;position:fixed;top:0;left:0;right:0;bottom:0;width:100vw;height:100vh;background:rgba(0,0,0,.75);z-index:9997;align-items:center;justify-content:center">
  <div style="background:var(--surface);border:1px solid var(--border);border-radius:var(--r);padding:28px 32px;min-width:280px;max-width:420px;width:90%;text-align:center;box-shadow:0 10px 40px rgba(0,0,0,.6)">
    <div style="font-size:2.4rem;margin-bottom:10px" id="bleOvlIcon">&#128279;</div>
    <div style="font-size:1.1rem;font-weight:bold;color:var(--blue);margin-bottom:6px" id="bleOvlTitle">BLE Pairing</div>
    <div style="font-size:.85rem;color:var(--tx2);margin-bottom:14px" id="bleOvlBody">Connecting to BLE peripheral. Web UI is paused to free network bandwidth. This usually takes 3&ndash;15 seconds.</div>
    <div style="height:6px;background:var(--border2);border-radius:3px;overflow:hidden">
      <div style="height:100%;width:60%;background:linear-gradient(90deg,transparent,var(--blue),transparent);background-size:200% 100%;animation:bleConnAnim 1.5s linear infinite"></div>
    </div>
    <div style="font-size:.75rem;color:var(--tx3);margin-top:10px" id="bleOvlSub">Please don't refresh during this operation.</div>
  </div>
</div>
<style>@keyframes bleConnAnim{0%{background-position:200% 0}100%{background-position:-200% 0}}</style>

<!-- ===================== TOAST (transient) ===================== -->
<div id="toast" style="display:none;position:fixed;bottom:20px;left:50%;transform:translateX(-50%);background:var(--surface);border:1px solid var(--border);border-radius:var(--rs);padding:10px 16px;color:var(--tx);font-size:.85rem;z-index:90;box-shadow:0 4px 12px rgba(0,0,0,.5)"></div>

<script>
const $=(id)=>document.getElementById(id);
let curPage=0,state=null,sysinfo=null;

// CRITICAL: ESP32 WebServer has only ONE client slot. Browser allows up to
// 6 parallel HTTP/1.1 requests per origin. If we fire all of them at once,
// 5 sit in the browser queue, 1 is processed by ESP, others time out and
// return ERR_EMPTY_RESPONSE - which the user perceives as "WiFi died".
//
// Solution: wrap window.fetch with a generous timeout (15s). When BLE scan
// is running on the firmware, individual /api/state responses can take
// 5-8 seconds. We need to be patient or we'll abort legitimate-but-slow
// requests and never see scan results. Pending requests that take longer
// than 15s do get aborted to free the browser slot.
const _origFetch = window.fetch.bind(window);
function tFetch(url, opts, timeoutMs){
  const tm = timeoutMs || 15000;
  const ctrl = new AbortController();
  const t = setTimeout(()=>ctrl.abort(), tm);
  const o = Object.assign({}, opts || {}, {signal: ctrl.signal});
  return _origFetch(url, o).finally(()=>clearTimeout(t));
}
window.fetch = function(url, opts){ return tFetch(url, opts, 15000); };
let viewMode='all';   // 'all' = render 64 steps, 'follow' = 16-step page
let pageMode='auto';  // 'auto' = follow playhead, 'manual' = user-selected page (in follow view)
let logHead=0,logTimer=null;
let patternData=null,patternDataFor=-1;
let patches={};

// ===== MODAL POPUP HELPER (CDROM-style) =====
// Usage:
//   showModal({title:'Confirm', body:'Are you sure?', buttons:[
//     {label:'Cancel', cls:'gr'},
//     {label:'OK', cls:'r', onClick:()=>{...}}
//   ]});
function showModal(opts){
  $('modalTitle').textContent=opts.title||'';
  $('modalBody').innerHTML=opts.body||'';
  const bb=$('modalButtons'); bb.innerHTML='';
  (opts.buttons||[{label:'OK',cls:'b'}]).forEach(b=>{
    const btn=document.createElement('button');
    btn.className='btn '+(b.cls||'gr');
    btn.textContent=b.label;
    btn.onclick=()=>{ closeModal(); if(b.onClick) b.onClick(); };
    bb.appendChild(btn);
  });
  $('modalBg').classList.add('show');
}
function closeModal(){ $('modalBg').classList.remove('show'); }
$('modalBg').addEventListener('click',e=>{ if(e.target===$('modalBg')) closeModal(); });
function showToast(msg,ms){
  const t=$('toast'); t.textContent=msg; t.style.display='block';
  clearTimeout(t._tmr); t._tmr=setTimeout(()=>{t.style.display='none';}, ms||2500);
}

document.querySelectorAll('.tab').forEach(t=>{
  t.addEventListener('click',()=>showTab(t.dataset.tab));
});
function showTab(id){
  document.querySelectorAll('.tab').forEach(t=>t.classList.toggle('active',t.dataset.tab===id));
  document.querySelectorAll('.panel').forEach(p=>p.classList.toggle('active',p.id===id));
  // Stop log polling when leaving the Log tab to free up the WebServer slot
  if(id!=='log' && logTimer){ clearInterval(logTimer); logTimer=null; }
  if(id==='trk') renderTracks();
  if(id==='sng') renderSong();
  if(id==='mod') renderPatches();
  if(id==='perf') renderModes();
  if(id==='sts') loadSysinfo();
  if(id==='cfg'){
    cfgLoad();
    // Re-fetch any cached BLE scan results from firmware so user sees
    // them without having to scan again (works after F5 too).
    fetch('/api/blec/results').then(r=>r.json()).then(d=>{
      if(d && d.results && d.results.length){
        window.lastBlecData = d;
        if($('blecResults')) renderBlecResults(d);
      }
    }).catch(()=>{});
  }
  if(id==='log'){
    pollLog();
    if(!logTimer) logTimer=setInterval(()=>{
      // Suspend log polling during ANY long radio operation so the
      // WebServer's single client slot stays available for the active
      // scan/connect status endpoint.
      if(state && (state.ble_connecting || state.ble_scanning || state.wifi_scanning)) return;
      if($('livelog')&&$('livelog').checked && $('log').classList.contains('active')) pollLog();
    }, 2500);
  }
}

function post(u){
  fetch(u,{method:'POST'}).then(r=>r.json()).then(s=>{
    if (u.indexOf('/api/clear')>=0 || u.indexOf('/api/sysex')>=0) patternDataFor=-1;
    refresh(s);
  }).catch(()=>{});
}
function postVal(u,v){
  fetch(u+'?v='+encodeURIComponent(v),{method:'POST'}).then(r=>r.json()).then(s=>{
    if (u.indexOf('/api/pattern')>=0) patternDataFor=-1;
    refresh(s);
  }).catch(()=>{});
}

// =====================================================================
// Standard MIDI File (SMF) parser & importer
// =====================================================================
// Parses .mid file in browser (Format 0 or 1), quantizes to 16th notes,
// maps MIDI channels to our 8 sequencer tracks, and posts compact JSON
// to firmware /api/seq/import.
// =====================================================================
function midiLog(msg){
  const el = document.getElementById('midiStatus');
  if(!el) return;
  el.style.display='block';
  el.textContent += msg + '\n';
}
function midiClearLog(){
  const el = document.getElementById('midiStatus');
  if(el){ el.textContent=''; el.style.display='none'; }
}

// Read variable-length quantity (MIDI VLQ)
function readVLQ(buf, pos){
  let v = 0, b;
  do {
    if(pos >= buf.length) return [0, pos];
    b = buf[pos++];
    v = (v << 7) | (b & 0x7F);
  } while(b & 0x80);
  return [v, pos];
}

function midiParse(arrayBuffer){
  const buf = new Uint8Array(arrayBuffer);
  if(buf.length < 14) throw new Error('File too short');
  if(buf[0]!==0x4D || buf[1]!==0x54 || buf[2]!==0x68 || buf[3]!==0x64)
    throw new Error('Not a MIDI file (no MThd header)');
  const format = (buf[8]<<8) | buf[9];
  const ntrks = (buf[10]<<8) | buf[11];
  const division = (buf[12]<<8) | buf[13];
  if(division & 0x8000) throw new Error('SMPTE timing not supported');
  midiLog(`Format ${format}, ${ntrks} track(s), division ${division} ticks/qtr`);

  let pos = 14;
  const tracks = [];
  let tempoBPM = 120;
  // Global SysEx events (before first note in any track)
  const globalSysEx = [];
  // FULL timeline of all dispatchable events for MIDI Player mode
  const timeline = [];   // {tick, status, d1, d2, flags, sysexHex?}
  // Tempo changes for MIDI Player
  const tempos = [];     // {tick, us}

  for(let trkIdx = 0; trkIdx < ntrks; trkIdx++){
    if(pos+8 > buf.length) break;
    if(buf[pos]!==0x4D || buf[pos+1]!==0x54 || buf[pos+2]!==0x72 || buf[pos+3]!==0x6B){
      const len = (buf[pos+4]<<24)|(buf[pos+5]<<16)|(buf[pos+6]<<8)|buf[pos+7];
      pos += 8 + len;
      continue;
    }
    const trkLen = (buf[pos+4]<<24)|(buf[pos+5]<<16)|(buf[pos+6]<<8)|buf[pos+7];
    const trkEnd = pos + 8 + trkLen;
    pos += 8;
    let absTick = 0;
    let runningStatus = 0;
    const events = [];
    const ccEvents = [];
    const sysexEvents = [];
    let trackName = '';

    while(pos < trkEnd){
      let dt;
      [dt, pos] = readVLQ(buf, pos);
      absTick += dt;
      let status = buf[pos];
      if(status < 0x80){
        status = runningStatus;
      } else {
        pos++;
        runningStatus = status;
      }
      if(status === 0xFF){
        const meta = buf[pos++];
        let mlen;
        [mlen, pos] = readVLQ(buf, pos);
        if(meta === 0x51 && mlen === 3){
          const usec = (buf[pos]<<16)|(buf[pos+1]<<8)|buf[pos+2];
          if(usec > 0){
            tempoBPM = Math.round(60000000 / usec);
            tempos.push({tick: absTick, us: usec});
          }
        } else if(meta === 0x03){
          let s = '';
          for(let i=0;i<mlen;i++) s += String.fromCharCode(buf[pos+i]);
          trackName = s.trim();
        }
        pos += mlen;
      } else if(status === 0xF0 || status === 0xF7){
        let mlen;
        [mlen, pos] = readVLQ(buf, pos);
        const sxBytes = [];
        if(status === 0xF0) sxBytes.push(0xF0);
        for(let i = 0; i < mlen; i++) sxBytes.push(buf[pos+i]);
        if(sxBytes[sxBytes.length-1] !== 0xF7) sxBytes.push(0xF7);
        sysexEvents.push({tick: absTick, data: sxBytes});
        pos += mlen;
      } else {
        const cmd = status & 0xF0;
        const ch = (status & 0x0F) + 1;
        if(cmd === 0x80 || cmd === 0x90){
          const note = buf[pos++];
          const vel = buf[pos++];
          const isOn = (cmd === 0x90 && vel > 0);
          if(isOn){
            events.push({tick: absTick, ch: ch, note: note, vel: vel});
          }
          // Add to timeline regardless (note off needs to be there)
          timeline.push({tick: absTick, status: status, d1: note, d2: vel, flags: 0});
        } else if(cmd === 0xB0){
          const cc = buf[pos++];
          const val = buf[pos++];
          ccEvents.push({tick: absTick, ch: ch, cc: cc, val: val});
          timeline.push({tick: absTick, status: status, d1: cc, d2: val, flags: 0});
        } else if(cmd === 0xC0){
          const pc = buf[pos++];
          ccEvents.push({tick: absTick, ch: ch, cc: -1, val: pc});
          timeline.push({tick: absTick, status: status, d1: pc, d2: 0, flags: 0});
        } else if(cmd === 0xE0){
          // Pitch bend - 2 bytes
          const lsb = buf[pos++];
          const msb = buf[pos++];
          timeline.push({tick: absTick, status: status, d1: lsb, d2: msb, flags: 0});
        } else if(cmd === 0xA0){
          // Polyphonic aftertouch - 2 bytes
          const note = buf[pos++];
          const val = buf[pos++];
          timeline.push({tick: absTick, status: status, d1: note, d2: val, flags: 0});
        } else if(cmd === 0xD0){
          // Channel aftertouch - 1 byte
          const val = buf[pos++];
          timeline.push({tick: absTick, status: status, d1: val, d2: 0, flags: 0});
        } else {
          pos++;
        }
      }
    }
    pos = trkEnd;
    if(events.length > 0 || ccEvents.length > 0 || sysexEvents.length > 0){
      tracks.push({name: trackName, events: events, ccEvents: ccEvents, sysexEvents: sysexEvents});
    }
  }

  if(tracks.length === 0) throw new Error('No note events found');

  // Sort timeline by tick (events from different tracks may interleave)
  timeline.sort((a,b) => a.tick - b.tick);
  // Sort tempos by tick
  tempos.sort((a,b) => a.tick - b.tick);

  let maxTick = 0;
  for(const t of tracks) for(const e of t.events) if(e.tick > maxTick) maxTick = e.tick;
  midiLog(`Total length: ${maxTick} ticks (${(maxTick/division).toFixed(1)} quarter notes)`);
  midiLog(`Detected tempo: ${tempoBPM} BPM, ${tempos.length} tempo change(s)`);
  midiLog(`Timeline: ${timeline.length} dispatchable events`);

  const byChannel = {};
  for(const t of tracks){
    for(const e of t.events){
      if(!byChannel[e.ch]) byChannel[e.ch] = {ch: e.ch, name: t.name || ('Ch'+e.ch), events: [], ccEvents: []};
      byChannel[e.ch].events.push(e);
    }
    for(const cc of t.ccEvents){
      if(!byChannel[cc.ch]) byChannel[cc.ch] = {ch: cc.ch, name: t.name || ('Ch'+cc.ch), events: [], ccEvents: []};
      byChannel[cc.ch].ccEvents.push(cc);
    }
  }
  let firstNoteTick = Infinity;
  for(const t of tracks) for(const e of t.events) if(e.tick < firstNoteTick) firstNoteTick = e.tick;
  for(const t of tracks){
    for(const sx of t.sysexEvents){
      if(sx.tick <= firstNoteTick){
        globalSysEx.push({tick: sx.tick, data: sx.data});
      }
    }
  }
  globalSysEx.sort((a,b) => a.tick - b.tick);
  midiLog(`Pre-play SysEx events: ${globalSysEx.length}`);

  const channels = Object.values(byChannel);
  channels.sort((a,b)=> a.ch - b.ch);
  midiLog(`Found ${channels.length} active MIDI channel(s): ${channels.map(c=>c.ch).join(', ')}`);

  // Auto-detect MIDI standard from first SysEx
  let detectedStd = 0;
  let detectedStdName = 'GM';
  for(const sx of globalSysEx){
    const d = sx.data;
    if(d[0]===0xF0 && d[1]===0x7E && d[3]===0x09 && d[4]===0x01){ detectedStd=0; detectedStdName='GM'; break; }
    if(d[0]===0xF0 && d[1]===0x7E && d[3]===0x09 && d[4]===0x03){ detectedStd=1; detectedStdName='GM2'; break; }
    if(d[0]===0xF0 && d[1]===0x43 && d[3]===0x4C){ detectedStd=2; detectedStdName='XG'; break; }
    if(d[0]===0xF0 && d[1]===0x41 && d[3]===0x42 && d[5]===0x40){ detectedStd=3; detectedStdName='GS'; break; }
    if(d[0]===0xF0 && d[1]===0x41 && d[3]===0x16){ detectedStd=4; detectedStdName='MT-32'; break; }
  }
  midiLog(`Detected MIDI standard: ${detectedStdName}`);

  // Step grid mapping (legacy quantized 16th, kept for visual UI)
  const ticksPer16th = division / 4;
  const totalSteps = 4 * 64;
  const stepsPerPattern = 64;

  const slots = [];
  for(let i = 0; i < 8 && i < channels.length; i++){
    const c = channels[i];
    let minNote = 127;
    for(const e of c.events) if(e.note < minNote) minNote = e.note;

    const cells = new Array(totalSteps).fill(0);
    for(const e of c.events){
      const step = Math.round(e.tick / ticksPer16th);
      if(step < 0 || step >= totalSteps) continue;
      const v = Math.max(1, Math.min(127, e.vel));
      cells[step] = v;
    }

    let name = c.name.replace(/[^A-Za-z0-9]/g,'').substring(0,8) || ('Ch'+c.ch);

    let bankMSB=255, bankLSB=255, program=255;
    let volume=255, pan=255, reverb=255, chorus=255;
    for(const cc of c.ccEvents){
      if(cc.cc === -1 && program === 255) program = cc.val;
      else if(cc.cc === 0  && bankMSB === 255) bankMSB = cc.val;
      else if(cc.cc === 32 && bankLSB === 255) bankLSB = cc.val;
      else if(cc.cc === 7  && volume  === 255) volume  = cc.val;
      else if(cc.cc === 10 && pan     === 255) pan     = cc.val;
      else if(cc.cc === 91 && reverb  === 255) reverb  = cc.val;
      else if(cc.cc === 93 && chorus  === 255) chorus  = cc.val;
    }

    slots.push({
      slot: i, channel: c.ch, name: name, baseNote: minNote, cells: cells,
      bankMSB, bankLSB, program, volume, pan, reverb, chorus,
      standard: detectedStd
    });
  }

  if(channels.length > 8){
    midiLog(`Note: ${channels.length - 8} extra channel(s) ignored from step grid view (timeline preserves all).`);
  }

  const patterns = [[],[],[],[]];
  for(let p = 0; p < 4; p++){
    for(let t = 0; t < 8; t++){
      if(t < slots.length){
        const start = p * stepsPerPattern;
        const end = start + stepsPerPattern;
        patterns[p].push(slots[t].cells.slice(start, end));
      } else {
        patterns[p].push(new Array(stepsPerPattern).fill(0));
      }
    }
  }

  return {
    bpm: tempoBPM,
    division: division,
    slots: slots,
    patterns: patterns,
    sysex: globalSysEx.slice(0, 16),
    detectedStandard: detectedStd,
    timeline: timeline,
    tempos: tempos
  };
}

// Map standard ID to display name
const MSTD_NAMES = {0:'GM', 1:'GM2', 2:'XG', 3:'GS', 4:'MT-32', 255:'None'};

// =====================================================================
// Sequencer playback mode (0=step grid, 1=MIDI timeline player)
// =====================================================================
function seqSetMode(mode){
  fetch('/api/seq/mode?v='+mode, {method:'POST'}).then(r=>r.json()).then(s=>{
    refresh(s);
    seqModeUpdateUI();
  });
}
function seqModeUpdateUI(){
  if(!state) return;
  const mode = state.seq_mode || 0;
  document.querySelectorAll('#seqModeSel .pg').forEach(b => {
    b.classList.toggle('active', parseInt(b.dataset.mode) === mode);
  });
  const info = $('seqModeInfo');
  if(info){
    if(mode === 1){
      info.textContent = `Timeline: ${state.midi_events||0} events`;
    } else {
      info.textContent = 'Step grid mode (16th note quantized)';
    }
  }
}

// Wire mode toggle buttons after DOM ready
(function(){
  const setupModeBtns = () => {
    document.querySelectorAll('#seqModeSel .pg').forEach(b => {
      b.onclick = () => seqSetMode(parseInt(b.dataset.mode));
    });
  };
  if(document.readyState === 'loading') document.addEventListener('DOMContentLoaded', setupModeBtns);
  else setupModeBtns();
})();

// =====================================================================
// Full MIDI timeline export (for MIDI Player mode)
// Walks the parsed track events and produces a flat sorted timeline of
// MIDI events suitable for the firmware timeline scheduler.
// =====================================================================
function midiBuildTimeline(parsed){
  // parsed is the result of midiParse() with raw track structures.
  // Re-parse the buffer to get FULL events including note-off, all CCs,
  // pitch bend, sysex with their absolute ticks.
  // We already have it from the extended parser - return events array.
  return parsed.timeline || [];
}

function midiImport(){
  const fInput = document.getElementById('midiFile');
  if(!fInput.files || fInput.files.length === 0){
    showToast('Please select a .mid file first.');
    return;
  }
  const file = fInput.files[0];
  const btn = document.getElementById('midiImportBtn');
  midiClearLog();
  midiLog(`Reading ${file.name} (${file.size} bytes)...`);
  btn.disabled = true; btn.textContent = 'Parsing...';

  const reader = new FileReader();
  reader.onload = function(e){
    try {
      const data = midiParse(e.target.result);
      window.lastMidiParse = data;   // keep for override UI
      let activeBefore = 0;
      for(const p of data.patterns) for(const t of p) for(const v of t) if(v > 0) activeBefore++;
      midiLog(`Parsed ${data.slots.length} slot(s), ${activeBefore} active steps.`);

      // Show override UI before sending
      midiShowOverrideUI(data);
      btn.disabled = false; btn.textContent = '\u{1F4E5} Import';
    } catch(err){
      midiLog('Parse error: ' + err.message);
      btn.disabled = false; btn.textContent = '\u{1F4E5} Import';
    }
  };
  reader.onerror = function(){
    midiLog('File read error.');
    btn.disabled = false; btn.textContent = '\u{1F4E5} Import';
  };
  reader.readAsArrayBuffer(file);
}

function midiShowOverrideUI(data){
  const wrap = document.getElementById('midiOverride');
  if(!wrap) return;
  wrap.style.display = 'block';
  let html = '<div style="font-size:.8rem;color:var(--tx2);margin-bottom:8px">'
           + 'Per-track standard override (which module type interprets this track). '
           + 'Detected: <b>' + (MSTD_NAMES[data.detectedStandard] || 'unknown') + '</b>. '
           + 'You can override per slot before sending to ESP.</div>';
  html += '<table class="tk" style="width:100%"><thead><tr>'
        + '<th>#</th><th>Name</th><th>Ch</th><th>Note</th>'
        + '<th>Bank</th><th>PC</th><th>Vol</th><th>Pan</th>'
        + '<th>Standard</th></tr></thead><tbody>';
  for(const s of data.slots){
    const fmt = v => (v === 255 || v === 0xFF) ? '-' : v;
    const bank = (s.bankMSB === 255 ? '-' : s.bankMSB) + '/' + (s.bankLSB === 255 ? '-' : s.bankLSB);
    let stdSel = '<select data-slot="'+s.slot+'" class="midiStdSel" style="font-size:.8rem">';
    for(const k of [0,1,2,3,4,255]){
      const sel = (k === s.standard) ? ' selected' : '';
      stdSel += '<option value="'+k+'"'+sel+'>'+MSTD_NAMES[k]+'</option>';
    }
    stdSel += '</select>';
    html += '<tr><td>'+(s.slot+1)+'</td><td>'+s.name+'</td>'
          + '<td>'+s.channel+'</td><td>'+s.baseNote+'</td>'
          + '<td>'+bank+'</td><td>'+fmt(s.program)+'</td>'
          + '<td>'+fmt(s.volume)+'</td><td>'+fmt(s.pan)+'</td>'
          + '<td>'+stdSel+'</td></tr>';
  }
  html += '</tbody></table>';
  html += '<div style="margin-top:8px;font-size:.8rem;color:var(--tx2)">'
        + 'SysEx events extracted: ' + data.sysex.length + '</div>';
  html += '<div class="row-flex" style="margin-top:10px;gap:8px">'
        + '<button class="btn g" onclick="midiSendImport()">Send to ESP</button>'
        + '<button class="btn gr" onclick="midiCancelImport()">Cancel</button>'
        + '</div>';
  wrap.innerHTML = html;
}

function midiCancelImport(){
  const wrap = document.getElementById('midiOverride');
  if(wrap){ wrap.style.display='none'; wrap.innerHTML=''; }
  window.lastMidiParse = null;
  midiLog('Import cancelled.');
}

async function midiUploadTimelineChunked(timeline, division, tempos, sysexJson){
  const total = timeline.length;
  midiLog(`Timeline: ${total} events, ${tempos.length} tempo change(s)`);

  // PRE-FLIGHT CHECK: ask ESP how many events it can fit RIGHT NOW
  midiLog('Step 0/3: pre-flight check (asking ESP for max capacity)...');
  let info = await fetch('/api/midi/info').then(r => r.json()).catch(() => null);
  if(info){
    midiLog(`  ESP heap=${info.heap} B, dynamic max=${info.maxEvents}, hard cap=${info.hardCap}`);
    if(total > info.maxEvents){
      midiLog(`  WARNING: Song has ${total} events but ESP can only fit ${info.maxEvents} right now.`);
      midiLog(`  Last ${total - info.maxEvents} events will be truncated (end of song will be cut off).`);
      midiLog(`  Tip: reboot ESP before import to free maximum heap (~${info.hardCap} possible).`);
    }
  }

  // Step 1: BEGIN
  const beginBody = {
    division: division,
    count: total,
    tempos: tempos,
    sysex: sysexJson
  };
  midiLog('Step 1/3: /api/midi/begin (allocating buffer on ESP)...');
  let r = await fetch('/api/midi/begin', {
    method: 'POST',
    headers: {'Content-Type': 'application/json'},
    body: JSON.stringify(beginBody)
  });
  let j = await r.json();
  if(!j.ok){ throw new Error('begin failed: ' + (j.err||'unknown')); }
  midiLog(`  Capacity allocated: ${j.capacity} events, heap remaining=${j.heap} B`);

  // Server returns the actual capacity it allocated. If smaller than total,
  // we truncate the timeline (drops trailing events but keeps start of song).
  const cap = j.capacity;
  let uploadCount = total;
  if (cap < total) {
    uploadCount = cap;
  }

  // Step 2: CHUNKS - 100 events per chunk (~3 KB JSON, well under 7 KB limit)
  const chunkSize = 100;
  midiLog(`Step 2/3: uploading ${Math.ceil(uploadCount/chunkSize)} chunk(s) of ${chunkSize} events...`);
  for(let from = 0; from < uploadCount; from += chunkSize){
    const sliceEnd = Math.min(from + chunkSize, uploadCount);
    const slice = timeline.slice(from, sliceEnd);
    const chunkBody = {
      events: slice.map(e => ({t: e.tick, s: e.status, d1: e.d1, d2: e.d2, f: e.flags||0}))
    };
    const json = JSON.stringify(chunkBody);
    let r2 = await fetch('/api/midi/chunk?from=' + from, {
      method: 'POST',
      headers: {'Content-Type': 'application/json'},
      body: json
    });
    let j2 = await r2.json();
    if(!j2.ok){ throw new Error('chunk@' + from + ' failed: ' + (j2.err||'unknown')); }
    if(from % 1000 === 0 || sliceEnd >= uploadCount){
      midiLog(`  Uploaded ${j2.total}/${uploadCount} events`);
    }
  }

  // Step 3: END
  midiLog('Step 3/3: /api/midi/end (finalizing)...');
  r = await fetch('/api/midi/end', {method: 'POST'});
  j = await r.json();
  if(!j.ok){ throw new Error('end failed'); }
  midiLog(`Timeline ready: ${j.events} events, duration=${(j.durationMs/1000).toFixed(1)}s, heap=${j.heap} B`);
  return j;
}

function midiSendImport(){
  const data = window.lastMidiParse;
  if(!data){ showToast('No parsed data.'); return; }
  document.querySelectorAll('.midiStdSel').forEach(sel => {
    const slot = parseInt(sel.dataset.slot);
    const v = parseInt(sel.value);
    if(slot >= 0 && slot < data.slots.length) data.slots[slot].standard = v;
  });

  const sysexJson = data.sysex.map(sx => ({
    channel: 0,
    data: sx.data.map(b => b.toString(16).padStart(2,'0')).join('')
  }));
  const tracks = data.slots.map(s => ({
    slot: s.slot, channel: s.channel, name: s.name, baseNote: s.baseNote,
    bankMSB: s.bankMSB, bankLSB: s.bankLSB, program: s.program,
    volume: s.volume, pan: s.pan, reverb: s.reverb, chorus: s.chorus,
    standard: s.standard
  }));

  // Phase A: track config + step grid (small, single POST)
  const stepBody = {
    bpm: data.bpm, tracks: tracks, sysex: sysexJson, patterns: data.patterns
  };
  midiLog('=== Phase A: track config + step grid ===');
  fetch('/api/seq/import', {
    method: 'POST',
    headers: {'Content-Type': 'application/json'},
    body: JSON.stringify(stepBody)
  }).then(r => r.json()).then(j => {
    midiLog(`Step grid: ok=${j.ok}, activeSteps=${j.activeSteps}, BPM=${j.bpm}`);

    // Phase B: full timeline via chunked upload
    if(data.timeline && data.timeline.length > 0){
      midiLog('=== Phase B: timeline (chunked) ===');
      midiUploadTimelineChunked(data.timeline, data.division, data.tempos, sysexJson)
        .then(() => {
          midiLog('Done! Press Play. Mode auto-switched to MIDI Player.');
          midiCancelImport();
          patternDataFor = -1;
          poll();
          fetchPatternGrid();
        })
        .catch(err => {
          midiLog('Timeline upload error: ' + err.message);
          midiLog('Step grid is loaded - use Step Grid mode for partial playback.');
          midiCancelImport();
          poll();
        });
    } else {
      midiLog('Done! No timeline events extracted.');
      midiCancelImport();
      poll();
      fetchPatternGrid();
    }
  }).catch(err => {
    midiLog('Step grid upload failed: ' + err);
  });
}
function fetchPatternGrid(){
  fetch('/api/pattern_grid').then(r=>r.json()).then(d=>{
    patternData=d.pattern; patternDataFor=d.editPattern; renderGrid();
  }).catch(()=>{});
}
function poll(){ fetch('/api/state').then(r=>r.json()).then(s=>{state=s;refresh()}).catch(()=>{}); }

function refresh(s){
  if(s)state=s;
  if(!state)return;
  // Note: BLE overlay is controlled directly by user actions (Pair button,
  // Scan button) via showBleOverlay() - we do NOT auto-show it from
  // ble_connecting flag because that would pop up during firmware-initiated
  // auto-reconnect on boot, which is not user-driven.
  const ep='ABCD'[state.editPattern], ap='ABCD'[state.activePattern];
  $('hdr').innerHTML='<span class="badge def">Pattern '+ep+'</span> <span class="badge '+(state.playing?'on':'off')+'">'+(state.playing?'PLAYING':'STOPPED')+' '+ap+'</span> <span class="badge def">BPM '+state.bpm+'</span> <span class="badge def">8 tracks &times; 64 steps</span>';
  $('bpm').value=state.bpm;
  $('pbtn').textContent=state.playing?'\u23F8 Stop':'\u25B6 Play';
  $('pbtn').className='btn '+(state.playing?'r':'g');
  document.querySelectorAll('#patSel .pg').forEach(b=>b.classList.toggle('active',parseInt(b.dataset.p)===state.editPattern));
  if(patternDataFor!==state.editPattern || !patternData) fetchPatternGrid();
  else renderGrid();
  if($('trk').classList.contains('active')) renderTracks();
  if($('sng').classList.contains('active')) renderSong();
  if($('perf').classList.contains('active')) renderModes();
  seqModeUpdateUI();
}
function renderGrid(){
  if(!state||!patternData)return;
  const g=$('grid');
  const cur = (typeof state.currentStep==='number') ? state.currentStep : -1;
  // Page logic in Follow mode:
  //   pageMode='auto': auto-follow playhead while playing, freeze otherwise
  //   pageMode=0..3:   manual override - user chose specific page
  if(viewMode==='follow' && pageMode==='auto' && state.playing && cur>=0){
    curPage = Math.floor(cur/16);
  }
  const stepsPerPage = (viewMode==='all') ? 64 : 16;
  const startStep = (viewMode==='all') ? 0 : curPage*16;
  g.className = (viewMode==='all') ? 'grid g64' : 'grid g16';
  let h='';
  for(let t=0;t<8;t++){
    const tr=state.tracks[t];
    h+='<div class="tname'+(tr.muted?' muted':'')+'" onclick="toggleMute('+t+')" title="Click to toggle mute">'+(t+1)+' '+tr.name.trim()+'</div>';
    for(let s=0;s<stepsPerPage;s++){
      const real=startStep+s;
      const on=(patternData[t][real]&0x80)?' on':'';
      const beat=(real%4===0)?' beat':'';
      const play=(state.playing && real===cur)?' play':'';
      h+='<div class="cell'+on+beat+play+'" onclick="tog('+t+','+real+')"></div>';
    }
  }
  g.innerHTML=h;
  // Page row visibility + hint
  const pageRow=$('pageRow');
  if(pageRow) pageRow.style.display = (viewMode==='follow') ? 'flex' : 'none';
  // Sync page button highlight
  document.querySelectorAll('#pageSel .pg').forEach(b=>{
    const v=b.dataset.pg;
    const active = (pageMode==='auto' && v==='auto') || (v!=='auto' && parseInt(v)===curPage);
    b.classList.toggle('active', active);
  });
  const hint=$('viewHint');
  if(hint){
    if(viewMode==='all') hint.textContent='';
    else if(pageMode==='auto') hint.textContent='Auto: page follows playhead. Page '+(curPage+1)+'/4 (steps '+(curPage*16+1)+'-'+((curPage+1)*16)+')';
    else hint.textContent='Manual: editing page '+(curPage+1)+'/4. Click Auto to resume follow.';
  }
}
document.querySelectorAll('#patSel .pg').forEach(b=>b.addEventListener('click',()=>{
  const p=parseInt(b.dataset.p);
  postVal('/api/pattern',p);
  document.querySelectorAll('#patSel .pg').forEach(x=>x.classList.toggle('active',x===b));
}));
document.querySelectorAll('#viewSel .pg').forEach(b=>b.addEventListener('click',()=>{
  viewMode = b.dataset.view;
  document.querySelectorAll('#viewSel .pg').forEach(x=>x.classList.toggle('active',x===b));
  renderGrid();
}));
document.querySelectorAll('#pageSel .pg').forEach(b=>b.addEventListener('click',()=>{
  const v=b.dataset.pg;
  if(v==='auto'){ pageMode='auto'; }
  else { pageMode='manual'; curPage=parseInt(v); }
  renderGrid();
}));
function tog(t,s){
  fetch('/api/step?p='+state.editPattern+'&t='+t+'&s='+s,{method:'POST'}).then(r=>r.json()).then(s2=>{
    state=s2;
    if(patternData && patternDataFor===state.editPattern){
      patternData[t][s]=patternData[t][s]^0x80;
      renderGrid();
    } else fetchPatternGrid();
    refresh();
  }).catch(()=>{});
}
function toggleMute(t){const cur=state.tracks[t].muted?0:1;setTr(t,'muted',cur)}

function renderTracks(){
  if(!state)return;
  let h='';
  for(let i=0;i<8;i++){
    const t=state.tracks[i];
    h+='<tr'+(t.muted?' class="muted-row"':'')+'>';
    h+='<td>'+(i+1)+'</td>';
    h+='<td><input class="nm" type="text" maxlength="8" value="'+t.name.trim()+'" onchange="setName('+i+',this.value)"></td>';
    h+='<td><input class="num" type="number" min="1" max="16" value="'+(t.channel+1)+'" onchange="setTr('+i+",'channel',+this.value-1)"+'"></td>';
    h+='<td><input class="num" type="number" min="0" max="127" value="'+t.baseNote+'" onchange="setTr('+i+",'baseNote',+this.value)"+'"></td>';
    h+='<td><input class="num" type="number" min="1" max="127" value="'+t.velocity+'" onchange="setTr('+i+",'velocity',+this.value)"+'"></td>';
    h+='<td><input class="num" type="number" min="20" max="4000" value="'+t.gateMs+'" onchange="setTr('+i+",'gateMs',+this.value)"+'"></td>';
    h+='<td><input class="num" type="number" min="-1" max="127" value="'+t.bankMSB+'" onchange="setTr('+i+",'bankMSB',+this.value)"+'"></td>';
    h+='<td><input class="num" type="number" min="-1" max="127" value="'+t.bankLSB+'" onchange="setTr('+i+",'bankLSB',+this.value)"+'"></td>';
    h+='<td><input class="num" type="number" min="-1" max="127" value="'+t.program+'" onchange="setTr('+i+",'program',+this.value)"+'"></td>';
    h+='<td><label class="tog"><input type="checkbox" '+(t.muted?'checked':'')+' onchange="setTr('+i+",'muted',this.checked?1:0)"+'"><span class="tog-sl"></span></label></td>';
    h+='</tr>';
  }
  $('trkBody').innerHTML=h;
}
function setName(i,v){fetch('/api/track?i='+i+'&name='+encodeURIComponent(v),{method:'POST'}).then(r=>r.json()).then(refresh).catch(()=>{})}
function setTr(i,k,v){fetch('/api/track?i='+i+'&'+k+'='+v,{method:'POST'}).then(r=>r.json()).then(refresh).catch(()=>{})}

function renderSong(){
  if(!state)return;
  let h='<table class="tk"><thead><tr><th>Slot</th><th>Pattern</th><th></th></tr></thead><tbody>';
  for(let i=0;i<16;i++){
    const v=state.song[i];
    h+='<tr><td>'+(i+1)+'</td><td><select onchange="setSong('+i+',this.value)" style="width:140px">';
    h+='<option value="-1"'+((v<0||v>3)?' selected':'')+'>(empty)</option>';
    for(let p=0;p<4;p++) h+='<option value="'+p+'"'+(v===p?' selected':'')+'>'+'ABCD'[p]+'</option>';
    h+='</select></td><td><button class="btn gr" onclick="setSong('+i+',-1)">Clear</button></td></tr>';
  }
  h+='</tbody></table>';
  $('songBody').innerHTML=h;
  if($('songModeTog')) $('songModeTog').checked=state.songMode;
}
function setSong(i,v){fetch('/api/song?i='+i+'&v='+v,{method:'POST'}).then(r=>r.json()).then(refresh).catch(()=>{})}

function renderPatches(){
  const m=parseInt($('modSel').value);
  if(patches[m]){ drawPatches(m); return; }
  fetch('/api/patches?m='+m).then(r=>r.json()).then(d=>{patches[m]=d;drawPatches(m)}).catch(()=>{});
}
function drawPatches(m){
  const list=patches[m]; if(!list){ $('patchList').textContent='Loading...'; return; }
  let h='<table class="tk"><thead><tr><th>#</th><th>Name</th><th>MSB</th><th>LSB</th><th>PC</th><th></th></tr></thead><tbody>';
  list.forEach((p,i)=>{
    h+='<tr><td>'+(i+1)+'</td><td>'+p.n+'</td><td>'+(p.msb<0?'-':p.msb)+'</td><td>'+(p.lsb<0?'-':p.lsb)+'</td><td>'+p.pc+'</td>';
    h+='<td><button class="btn b" onclick="sendPatch('+m+','+i+')">Send</button></td></tr>';
  });
  h+='</tbody></table>';
  $('patchList').innerHTML=h;
}
function sendPatch(m,idx){
  const dest=$('patchDest').value;
  const cmd='patch '+['mt32','sc55','sc88','mu2000'][m]+' '+(idx+1)+' '+dest.replace(':',' ');
  apiCmd(cmd);
}

// ===== Performance modes (touchscreen apps) =====
const MODES = [
  {id:'menu',  label:'Menu',         icon:'\u{1F5C2}\uFE0F', desc:'Touchscreen home with all icons'},
  {id:'seq',   label:'Sequencer',    icon:'\u{1F3B9}',       desc:'8-track step sequencer (default)'},
  {id:'keys',  label:'Keyboard',     icon:'\u{2328}\uFE0F',  desc:'Virtual one-octave keyboard'},
  {id:'arp',   label:'Arpeggiator',  icon:'\u{1F3B7}',       desc:'Hold notes, plays patterns'},
  {id:'chord', label:'Auto Chord',   icon:'\u{1F3BC}',       desc:'One-tap chord triggers'},
  {id:'grid',  label:'Grid Piano',   icon:'\u{2638}',        desc:'Launchpad-style 8\u00D78 grid'},
  {id:'xy',    label:'XY Pad',       icon:'\u{271A}',        desc:'2D performance pad'},
  {id:'lfo',   label:'LFO',          icon:'\u{223F}',        desc:'CC modulation LFO'},
  {id:'rng',   label:'Random Gen',   icon:'\u{1F3B2}',       desc:'Random note generator'},
  {id:'zen',   label:'Zen Ball',     icon:'\u26AB',          desc:'Bouncing ball MIDI'},
  {id:'drop',  label:'Physics Drop', icon:'\u{1F4A7}',       desc:'Plinko-style notes'},
];
function renderModes(){
  if(!state) return;
  const cur = state.current_mode || '?';
  const grid = $('modeGrid');
  if(grid && grid.childElementCount === 0){
    let h = '';
    MODES.forEach(m=>{
      h += '<button class="modeBtn" data-mid="'+m.id+'" style="display:flex;flex-direction:column;align-items:flex-start;gap:2px;padding:10px 12px;background:var(--gray);border:1px solid var(--border);border-radius:var(--rs);cursor:pointer;font-family:inherit;color:var(--tx);text-align:left;transition:.12s">'
           + '<span style="font-size:1.2rem;line-height:1">'+m.icon+'</span>'
           + '<span style="font-size:.85rem;font-weight:bold;color:var(--blue)">'+m.label+'</span>'
           + '<span style="font-size:.7rem;color:var(--tx2)">'+m.desc+'</span>'
           + '</button>';
    });
    grid.innerHTML = h;
    grid.querySelectorAll('.modeBtn').forEach(b=>{
      b.addEventListener('click', ()=>{
        const mid = b.dataset.mid;
        apiCmdSilent('mode '+mid).then(()=>{
          showToast('Switched touchscreen to: '+mid);
          // Force state refresh so card highlight updates
          poll();
        });
      });
    });
  }
  // Highlight currently active mode button
  if(grid){
    grid.querySelectorAll('.modeBtn').forEach(b=>{
      const isActive = (b.dataset.mid===cur);
      b.style.background = isActive ? 'var(--gbg)' : 'var(--gray)';
      b.style.borderColor = isActive ? 'var(--ghi)' : 'var(--border)';
    });
  }
  // Update "currently on touchscreen" text
  const ct = $('curModeText');
  if(ct){
    const m = MODES.find(x=>x.id===cur);
    ct.textContent = m ? (m.icon + '  ' + m.label + '  (' + cur + ')') : cur;
  }
  // Show/hide per-mode parameter card based on active mode
  const cardMap = {
    keys:'modeKeysCard', arp:'modeArpCard', chord:'modeChordCard', grid:'modeGridCard',
    xy:'modeXyCard', lfo:'modeLfoCard', rng:'modeRngCard',
    zen:'modeZenCard', drop:'modeDropCard', seq:'modeSeqCard', menu:'modeMenuCard'
  };
  Object.values(cardMap).forEach(cid=>{ const c=$(cid); if(c) c.style.display='none'; });
  const showCard = cardMap[cur];
  if(showCard){ const c=$(showCard); if(c) c.style.display='block'; }
}

function spin(id,on){$(id).style.display=on?'inline-block':'none';}
function siRow(tbl,label,val,cls){
  const tr=document.createElement('tr');
  const t1=document.createElement('td'); t1.textContent=label;
  const t2=document.createElement('td'); if(cls)t2.className=cls; t2.innerHTML=val;
  tbl.appendChild(tr); tr.append(t1,t2);
}
function siBar(pct){return '<div class="si-bar"><div class="si-bar-i" style="width:'+Math.min(100,pct)+'%;background:'+(pct>85?'var(--red)':pct>65?'#e3b341':'var(--bbg)')+'"></div></div>';}
function rssiBar(rssi){const pct=Math.max(0,Math.min(100,(rssi+100)*2));return '<div class="si-bar"><div class="si-bar-i" style="width:'+pct+'%"></div></div>';}
function fmtUp(s){const h=Math.floor(s/3600),m=Math.floor((s%3600)/60),sec=s%60;return (h?h+'h ':'')+(m?m+'m ':'')+sec+'s';}
function loadSysinfo(){
  spin('siSp',true); $('siBtn').disabled=true;
  fetch('/api/sysinfo').then(r=>r.json()).then(s=>{
    spin('siSp',false); $('siBtn').disabled=false;
    sysinfo=s; $('siTime').textContent='Updated: '+new Date().toTimeString().slice(0,8);
    const tw=$('siWifi'); tw.innerHTML='';
    if(s.wifi_connected){
      const qcls=s.wifi_quality==='Excellent'?'si-ok':s.wifi_quality==='Good'?'si-ok':s.wifi_quality==='Fair'?'si-warn':'si-err';
      siRow(tw,'Status','Connected','si-ok');
      siRow(tw,'SSID',s.wifi_ssid);
      siRow(tw,'Channel',String(s.wifi_channel));
      siRow(tw,'Signal',s.wifi_quality+' ('+s.wifi_rssi+' dBm)'+rssiBar(s.wifi_rssi),qcls);
      siRow(tw,'IP address',s.wifi_ip);
      siRow(tw,'Gateway',s.wifi_gw);
      siRow(tw,'BSSID',s.wifi_bssid);
    } else { siRow(tw,'Status','Not connected','si-err'); }
    const tb=$('siBle'); tb.innerHTML='';
    siRow(tb,'Device name',s.ble_name);
    siRow(tb,'TX power',s.ble_tx_power+' dBm');
    siRow(tb,'Mode',s.ble_mode);
    siRow(tb,'Advertising',s.ble_advertising?'<span class="si-ok">ON</span>':'<span class="si-warn">OFF</span>');
    siRow(tb,'Peripheral',s.ble_connected?'<span class="si-ok">CONNECTED</span> ('+s.ble_peer+')':'<span class="si-warn">no peer</span>');
    siRow(tb,'Central',s.ble_central_state);
    if(s.ble_target) siRow(tb,'Target',s.ble_target);
    siRow(tb,'MTU',s.ble_mtu+' B  (SysEx payload '+s.ble_payload+' B)');
    const tq=$('siSeq'); tq.innerHTML='';
    siRow(tq,'Playing',s.seq_playing?'<span class="si-ok">YES</span>':'NO');
    siRow(tq,'BPM',String(s.bpm));
    siRow(tq,'Swing',s.swing+' %');
    siRow(tq,'Active pattern','ABCD'[s.active_pattern]);
    siRow(tq,'Edit pattern','ABCD'[s.edit_pattern]);
    siRow(tq,'Song mode',s.song_mode?'<span class="si-ok">ON</span>':'OFF');
    siRow(tq,'Song length',String(s.song_len));
    siRow(tq,'Pattern steps',(s.pattern_steps||[]).map((c,i)=>'ABCD'[i]+':'+c).join(' &nbsp; '));
    const sy=$('siSys'); sy.innerHTML='';
    const heap=s.free_heap;
    const heapCls=heap<50000?'si-err':heap<80000?'si-warn':'si-ok';
    siRow(sy,'Free heap',heap+' B',heapCls);
    siRow(sy,'Min free heap',s.min_free_heap+' B (lifetime low)');
    siRow(sy,'Max alloc',s.max_alloc_heap+' B');
    siRow(sy,'Uptime',fmtUp(s.uptime_s));
    siRow(sy,'CPU',s.cpu_mhz+' MHz');
    siRow(sy,'Flash',s.flash_mb+' MB');
    siRow(sy,'SDK',s.sdk);
    siRow(sy,'Reset reason',s.reset_reason);
    siRow(sy,'Touchscreen',s.display_on?'<span class="si-ok">ON</span>':'<span class="si-warn">OFF (headless)</span>');
  }).catch(()=>{spin('siSp',false); $('siBtn').disabled=false;});
}

function cfgLoad(){
  fetch('/api/sysinfo').then(r=>r.json()).then(s=>{
    sysinfo=s;
    if(s.wifi_connected) $('cfgSsid').value=s.wifi_ssid; else $('cfgSsid').value='';
    $('cfgPass').value='';
    $('cfgBleName').value=s.ble_name||'';
    $('cfgBleTx').value=String(s.ble_tx_power||9);
    $('cfgBleMode').value=s.ble_mode||'peripheral';
    $('cfgDisplay').checked=!!s.display_on;
    $('cfgBpm').value=s.bpm||120;
    $('cfgSwing').value=s.swing||0;
    if($('cfgSongMode')) $('cfgSongMode').checked=!!s.song_mode;
    if($('cfgClock')) $('cfgClock').checked=!!s.midi_clock_out;
    // Saved MAC display
    const macEl=$('cfgBleSavedMac');
    if(macEl) macEl.textContent = s.ble_saved_mac && s.ble_saved_mac.length ? s.ble_saved_mac : '(none)';
  }).catch(()=>{});
}
function cfgSaveWifi(){
  const ssid=$('cfgSsid').value.trim();
  const pwd=$('cfgPass').value;
  if(!ssid){
    showModal({title:'SSID required',body:'Please enter an SSID or pick one from the scan dropdown.',buttons:[{label:'OK',cls:'b'}]});
    return;
  }
  showToast('Saving and reconnecting...', 4000);
  apiCmdSilent('set wifi-ssid '+ssid).then(()=>{
    if(pwd) return apiCmdSilent('set wifi-pass '+pwd);
  }).then(()=>apiCmdSilent('set wifi-save')).then(()=>{
    setTimeout(()=>{ cfgLoad(); showToast('WiFi credentials saved. Connecting...'); },3000);
  });
}
function cfgWifiDisconnect(){ apiCmdSilent('wifi disconnect').then(()=>{ cfgLoad(); showToast('WiFi disconnected.'); }); }
function cfgWifiForget(){
  showModal({
    title:'Forget WiFi credentials?',
    body:'This will erase the saved SSID and password from NVS. The device will disconnect immediately.',
    buttons:[
      {label:'Cancel',cls:'gr'},
      {label:'Forget',cls:'r',onClick:()=>{
        apiCmdSilent('wifi forget').then(()=>{ cfgLoad(); showToast('WiFi credentials erased.'); });
      }}
    ]
  });
}
function cfgScanWifi(){
  spin('scanSp',true); $('scanBtn').disabled=true; $('scanResults').style.display='none';
  showBleOverlay(true, {
    icon: '&#128246;',
    title: 'Scanning WiFi',
    body: 'Looking for nearby WiFi networks. Web UI is paused while ESP32 radio scans all 2.4 GHz channels. This takes about 5 seconds.',
    sub: 'Results will appear when scan completes.'
  });
  if(pollTimer){ clearTimeout(pollTimer); pollTimer=null; }
  fetch('/api/wifi/scan').then(r=>r.json()).then(d=>{
    if(d.status==='running' || d.status==='started'){
      setTimeout(()=>{
        fetch('/api/wifi/scan_results').then(r=>r.json()).then(rd=>{
          spin('scanSp',false); $('scanBtn').disabled=false;
          showBleOverlay(false);
          schedulePoll();
          if(rd.status==='running'){
            setTimeout(()=>{
              fetch('/api/wifi/scan_results').then(r=>r.json()).then(rd2=>{
                renderWifiScanResults(rd2);
              }).catch(()=>showToast('WiFi scan timed out.'));
            }, 3000);
            return;
          }
          renderWifiScanResults(rd);
        }).catch(()=>{
          spin('scanSp',false); $('scanBtn').disabled=false;
          showBleOverlay(false);
          schedulePoll();
          showToast('WiFi scan poll failed.');
        });
      }, 5000);
    } else {
      spin('scanSp',false); $('scanBtn').disabled=false;
      showBleOverlay(false);
      schedulePoll();
      showToast('WiFi scan failed to start.');
    }
  }).catch(()=>{
    spin('scanSp',false); $('scanBtn').disabled=false;
    showBleOverlay(false);
    schedulePoll();
    showToast('WiFi scan request failed.');
  });
}

function renderWifiScanResults(rd){
  if(rd.status!=='done'){
    showToast('WiFi scan failed.');
    return;
  }
  const nets = rd.results || [];
  const sel=$('ssidSelect');
  sel.innerHTML='<option value="">-- select network --</option>';
  nets.sort((a,b)=>{
    if(a.ssid===b.ssid) return b.rssi-a.rssi;
    return (a.ssid||'').localeCompare(b.ssid||'');
  });
  nets.forEach(n=>{
    const opt=document.createElement('option');
    opt.value=n.ssid;
    const bars=n.rssi>-50?'\u2588\u2588\u2588\u2588':n.rssi>-65?'\u2588\u2588\u2588_':n.rssi>-75?'\u2588\u2588__':'\u2588___';
    opt.textContent=(n.ssid||'(hidden)')+' ['+n.band+' ch'+n.ch+'] '+bars+' '+n.rssi+' dBm'+(n.enc?' \uD83D\uDD12':'');
    sel.appendChild(opt);
  });
  $('scanResults').style.display='block';
  showToast(nets.length+' network(s) found.');
}
function cfgPickSsid(){ const v=$('ssidSelect').value; if(v) $('cfgSsid').value=v; }
function cfgSaveBle(){
  const nm=$('cfgBleName').value.trim();
  const tx=$('cfgBleTx').value;
  apiCmdSilent('set ble-name '+nm).then(()=>apiCmdSilent('set ble-tx '+tx))
    .then(()=>apiCmdSilent('ble restart'))
    .then(()=>{ showModal({title:'Saved',body:'BLE settings saved and advertising restarted.',buttons:[{label:'OK',cls:'b'}]}); cfgLoad(); });
}
function cfgSaveBleMode(){
  const md=$('cfgBleMode').value;
  apiCmdSilent('set ble-mode '+md).then(()=>cfgLoad());
}

// BLE central scan + pair flow
let blecPollTimer=null;
function blecScan(){
  spin('blecSp',true); $('blecScanBtn').disabled=true;
  $('blecResults').innerHTML='<div style="padding:8px;color:var(--accent)">Scanning... please wait 8 seconds. Web UI is paused to free Bluetooth/WiFi radio bandwidth on the ESP32.</div>';
  $('blecStatus').textContent='Scanning (8s)...';
  // Show overlay immediately so user sees feedback
  showBleOverlay(true, {
    icon: '&#128269;',
    title: 'Scanning Bluetooth',
    body: 'Looking for nearby BLE devices. Web UI is paused to free Bluetooth/WiFi radio bandwidth. This takes about 8 seconds.',
    sub: 'Results will appear when scan completes.'
  });
  if(pollTimer){ clearTimeout(pollTimer); pollTimer=null; }
  fetch('/api/blec/scan',{method:'POST'}).then(r=>r.json()).then(()=>{
    setTimeout(()=>{
      fetch('/api/blec/results').then(r=>r.json()).then(d=>{
        window.lastBlecData = d;
        renderBlecResults(d);
        const named = d.results.filter(r=>r.name && r.name!=='(unnamed)').length;
        const midi = d.results.filter(r=>r.midi).length;
        $('blecStatus').textContent=d.results.length+' device(s), '+named+' named, '+midi+' BLE MIDI';
        spin('blecSp',false); $('blecScanBtn').disabled=false;
        showBleOverlay(false);
        schedulePoll();
      }).catch(()=>{
        $('blecStatus').textContent='Failed to fetch results.';
        spin('blecSp',false); $('blecScanBtn').disabled=false;
        showBleOverlay(false);
        schedulePoll();
      });
    }, 9500);
  }).catch(()=>{
    spin('blecSp',false); $('blecScanBtn').disabled=false;
    $('blecStatus').textContent='Scan request failed.';
    showBleOverlay(false);
    schedulePoll();
  });
}

// Legacy polling helper - no longer used, kept as no-op for safety
function blecStartPolling(){}

function renderBlecResults(d){
  const box=$('blecResults');
  if(!d.results || d.results.length===0){
    box.innerHTML='<div style="padding:8px;color:var(--tx2)">No devices found yet... ('+(d.state||'idle')+')</div>';
    return;
  }
  // Sort: BLE MIDI devices first, then by RSSI descending
  let list = [...d.results].sort((a,b)=>{
    if(a.midi && !b.midi) return -1;
    if(!a.midi && b.midi) return 1;
    return b.rssi-a.rssi;
  });
  const midiCount = list.filter(r=>r.midi).length;
  const namedCount = list.filter(r=>r.name && r.name!=='(unnamed)').length;
  // Apply filter
  const midiOnly = $('blecMidiOnly') && $('blecMidiOnly').checked;
  if(midiOnly) list = list.filter(r=>r.midi);

  let h = '';
  // Summary header
  h += '<div style="padding:6px 10px;background:var(--gray);border-radius:var(--rs);margin-bottom:8px;font-size:.78rem;color:var(--tx2);display:flex;gap:14px;flex-wrap:wrap">'
     + '<span><b style="color:var(--blue)">'+d.results.length+'</b> total</span>'
     + '<span><b style="color:var(--green)">'+namedCount+'</b> named</span>'
     + '<span><b style="color:'+(midiCount>0?'var(--green)':'var(--tx3)')+'">'+midiCount+'</b> BLE MIDI</span>'
     + (midiOnly ? '<span style="color:var(--accent)">(filtered to MIDI only)</span>' : '')
     + '</div>';
  if(midiCount>0){
    h += '<div style="padding:6px 10px;background:#1f4b2e;color:var(--green);border-radius:var(--rs);margin-bottom:8px;font-size:.82rem">&#127925; '+midiCount+' BLE MIDI device(s) found - highlighted green below</div>';
  } else if(d.results.length > 5){
    h += '<div style="padding:6px 10px;background:#3d2a13;color:#e3b341;border-radius:var(--rs);margin-bottom:8px;font-size:.82rem">&#9888;&#65039; No BLE MIDI devices in scan. WIDI may be off, out of range, or already connected to phone/iPad. Try Continuous mode.</div>';
  }
  if(list.length === 0){
    h += '<div style="padding:8px;color:var(--tx2)">No devices match filter.</div>';
    box.innerHTML = h;
    return;
  }
  h+='<table class="tk"><thead><tr><th>MAC</th><th>Name</th><th style="text-align:right">RSSI</th><th></th></tr></thead><tbody>';
  list.forEach(r=>{
    const isSaved = (r.mac===d.saved_mac);
    const rowStyle = r.midi ? ' style="background:rgba(35,134,54,.12)"' : '';
    h+='<tr'+rowStyle+'>';
    h+='<td style="font-family:monospace;font-size:.78rem">'+r.mac+(isSaved?' <span class="badge def">SAVED</span>':'')+(r.midi?' <span class="badge on">BLE MIDI</span>':'')+'</td>';
    h+='<td>'+r.name+'</td>';
    h+='<td style="text-align:right">'+r.rssi+' dBm</td>';
    h+='<td><button class="btn '+(r.midi?'g':'gr')+'" onclick="blecPair(\''+r.mac+'\')">Pair</button></td>';
    h+='</tr>';
  });
  h+='</tbody></table>';
  box.innerHTML=h;
}
let blecPairing = false;
function showBleOverlay(show, opts){
  const o = $('bleConnectOverlay');
  if(!o) return;
  if(show && opts){
    if(opts.icon)  $('bleOvlIcon').innerHTML = opts.icon;
    if(opts.title) $('bleOvlTitle').textContent = opts.title;
    if(opts.body)  $('bleOvlBody').textContent = opts.body;
    if(opts.sub)   $('bleOvlSub').textContent = opts.sub;
  }
  o.style.display = show ? 'flex' : 'none';
}
function blecPair(mac){
  if(blecPairing){
    showToast('Pair already in progress, please wait...');
    return;
  }
  showModal({
    title:'Pair with BLE device?',
    body:'<div style="font-family:monospace;color:var(--accent);margin-bottom:10px">'+mac+'</div>'
       +'If this device supports BLE MIDI, its MAC will be saved and the firmware will auto-reconnect after every reboot. If it does NOT support BLE MIDI, the connection will fail and nothing will be saved.',
    buttons:[
      {label:'Cancel',cls:'gr'},
      {label:'Pair',cls:'g',onClick:()=>{
        blecPairing = true;
        // Show overlay IMMEDIATELY - don't wait for state polling to
        // observe ble_connecting=true, which can take 3-5 seconds.
        showBleOverlay(true, {
          icon: '&#128279;',
          title: 'BLE Pairing',
          body: 'Connecting to '+mac+'. Web UI is paused to free Bluetooth/WiFi radio bandwidth. This usually takes 3-15 seconds.',
          sub: 'Please don\'t refresh during this operation.'
        });
        // Disable ALL pair buttons immediately - prevents heap-fragmenting
        // multi-clicks if user gets impatient. Each click leaks ~3 KB of
        // BLEClient internals on firmware side; multiple clicks -> Bluedroid
        // OOM crash.
        document.querySelectorAll('button').forEach(b=>{
          if(b.textContent==='Pair') b.disabled=true;
        });
        $('blecStatus').textContent='Connecting to '+mac+'... (web UI paused)';
        // Pause state polling while connect is in flight
        if(pollTimer){ clearTimeout(pollTimer); pollTimer=null; }
        fetch('/api/blec/connect?mac='+encodeURIComponent(mac),{method:'POST'}).then(r=>r.json()).then(d=>{
          $('blecStatus').textContent='Connect requested. Watch Log tab. Web will resume after 15s.';
          setTimeout(()=>{
            blecPairing = false;
            showBleOverlay(false);
            document.querySelectorAll('button').forEach(b=>{
              if(b.textContent==='Pair') b.disabled=false;
            });
            blecRefreshState();
            cfgLoad();
            schedulePoll();
          }, 15000);
        }).catch(()=>{
          blecPairing = false;
          showBleOverlay(false);
          document.querySelectorAll('button').forEach(b=>{
            if(b.textContent==='Pair') b.disabled=false;
          });
          $('blecStatus').textContent='Connect request failed.';
          schedulePoll();
        });
      }}
    ]
  });
}
function blecRefreshState(){
  fetch('/api/blec/results').then(r=>r.json()).then(d=>renderBlecResults(d)).catch(()=>{});
}
function bleForgetMac(){
  showModal({
    title:'Forget saved MAC?',
    body:'Firmware will no longer auto-reconnect on boot.',
    buttons:[
      {label:'Cancel',cls:'gr'},
      {label:'Forget',cls:'r',onClick:()=>{
        fetch('/api/blec/forget',{method:'POST'}).then(()=>{ cfgLoad(); showToast('Saved MAC erased.'); });
      }}
    ]
  });
}
function bleDisconnect(){ apiCmdSilent('ble disconnect').then(()=>showToast('BLE disconnect requested.')); }
function bleUnbond(){
  showModal({
    title:'Erase all bonded BLE peers?',
    body:'This removes all stored bonding info. Connected peer will need to re-pair.',
    buttons:[
      {label:'Cancel',cls:'gr'},
      {label:'Unbond all',cls:'yw',onClick:()=>{ apiCmdSilent('ble unbond').then(()=>showToast('All BLE bonds erased.')); }}
    ]
  });
}
function bleRestart(){ apiCmdSilent('ble restart').then(()=>showToast('Advertising restarted.')); }
function cfgSaveDisplay(){ apiCmdSilent('set display '+($('cfgDisplay').checked?'on':'off')).then(()=>showToast('Display setting saved.')); }
function cfgSaveSeq(){
  const bpm=$('cfgBpm').value, swing=$('cfgSwing').value;
  const clock=$('cfgClock').checked?'on':'off';
  const sm=$('cfgSongMode').checked?'on':'off';
  apiCmdSilent('set bpm '+bpm).then(()=>apiCmdSilent('set swing '+swing))
    .then(()=>apiCmdSilent('set clock '+clock))
    .then(()=>apiCmdSilent('set songmode '+sm))
    .then(()=>apiCmdSilent('save'))
    .then(()=>showToast('Sequencer settings saved to NVS.'));
}
function cfgClearNvs(what){
  const labels={seq:'sequencer state (patterns, song, BPM)',
                wifi:'WiFi credentials',
                ble:'BLE name + saved MAC + mode',
                config:'<strong style="color:var(--red)">ALL configuration (factory reset)</strong>'};
  const isFactory=(what==='config');
  showModal({
    title:isFactory?'\u26A0 Factory Reset':'Clear NVS: '+what,
    body:'This will erase: '+(labels[what]||what)+'<br><br>'+(isFactory?'The device will <b>reboot</b> after reset.':'This action cannot be undone.'),
    buttons:[
      {label:'Cancel',cls:'gr'},
      {label:isFactory?'\u26A0 Factory reset':'Clear',cls:'r',onClick:()=>{
        apiCmdSilent('clear '+what).then(()=>{
          if(isFactory){
            // Factory reset clears everything, but we also need to reboot
            apiCmdSilent('reboot').catch(()=>{});
            rebootShowCountdown();
          } else {
            showToast(what+' NVS erased. Reboot to reload defaults.');
          }
        });
      }}
    ]
  });
}
function cfgReboot(){
  showModal({
    title:'Reboot device?',
    body:'The ESP32 will restart. WebUI will be unreachable for ~10 seconds.',
    buttons:[
      {label:'Cancel',cls:'gr'},
      {label:'\u21BB Reboot',cls:'r',onClick:()=>{
        // Trigger reboot, then show CDROM-style countdown overlay with
        // progress bar and live "Connecting..." status.
        apiCmdSilent('reboot').catch(()=>{});
        rebootShowCountdown();
      }}
    ]
  });
}
function rebootShowCountdown(){
  const total=12; let elapsed=0;
  const ovl=$('rebootProgress');
  const txt=$('rebootProgressTxt');
  const bar=$('rebootProgressBar');
  const sub=$('rebootProgressSub');
  ovl.style.display='flex';
  function tick(){
    elapsed++;
    const left=Math.max(0,total-elapsed);
    if(txt) txt.textContent=left+'s';
    if(bar) bar.style.width=Math.min(100,Math.round(elapsed/total*100))+'%';
    if(elapsed>=4){
      // After initial wait, start polling for device coming back
      if(sub) sub.textContent='Connecting\u2026';
      fetch('/api/state',{cache:'no-store'}).then(r=>{
        if(r.ok){ location.reload(); return; }
        if(elapsed<total) setTimeout(tick,1000);
        else location.reload();
      }).catch(()=>{
        if(elapsed<total) setTimeout(tick,1000);
        else location.reload();
      });
    } else {
      if(sub) sub.textContent='Rebooting\u2026';
      setTimeout(tick,1000);
    }
  }
  setTimeout(tick,1000);
}

function pollLog(){
  const pre=$('logBody');
  if(!pre){ console.error('logBody element missing'); return; }
  fetch('/api/log?since='+logHead)
    .then(r=>{
      if(!r.ok) throw new Error('HTTP '+r.status+' '+r.statusText);
      return r.text();
    })
    .then(txt=>{
      // First-load empty buffer: still show something useful
      if(!txt || txt.length < 2){
        if(logHead===0 && pre.textContent==='') pre.textContent='[empty server log buffer]\n';
        return;
      }
      let d;
      try { d = JSON.parse(txt); }
      catch(e){
        pre.textContent='[parse error: '+e.message+']\n'+txt.substring(0,200)+'\n'+pre.textContent;
        return;
      }
      if(typeof d.head !== 'number'){
        pre.textContent='[bad response shape: no head]\n'+pre.textContent;
        return;
      }
      // Overrun: ring buffer ate our 'since' pointer. Replace content
      // instead of appending so we don't get a Frankenstein mix of old
      // wrapped data and new bytes.
      if(d.overrun){
        pre.textContent='[ring buffer overrun - older log lines lost]\n'+(d.log||'');
        logHead=d.head;
        if($('autoscroll')&&$('autoscroll').checked) pre.scrollTop=pre.scrollHeight;
        return;
      }
      if(d.head>logHead || logHead===0){
        if(logHead===0) pre.textContent=d.log||'';
        else            pre.textContent+=(d.log||'');
        logHead=d.head;
        if($('autoscroll')&&$('autoscroll').checked) pre.scrollTop=pre.scrollHeight;
      }
    })
    .catch(err=>{
      pre.textContent='[fetch /api/log failed: '+err.message+']\n'+pre.textContent;
    });
}
function clearLog(){ $('logBody').textContent=''; logHead=0; pollLog(); }

function apiCmd(cmd){
  // Send the command both in the query string and the body. WebServer.h on
  // ESP32 sometimes drops POST bodies depending on Content-Type negotiation;
  // having the cmd in the URL too means the server always sees it.
  return fetch('/api/cmd?cmd='+encodeURIComponent(cmd),{method:'POST',headers:{'Content-Type':'text/plain'},body:cmd})
    .then(r=>{
      if(!r.ok) throw new Error('HTTP '+r.status);
      return r.text();
    })
    .then(t=>{
      const out=$('conOut');
      if(out){ out.textContent += '> '+cmd+'\n'+(t||'(empty response)')+'\n\n'; out.scrollTop=out.scrollHeight; }
      return t;
    })
    .catch(err=>{
      const out=$('conOut');
      if(out){ out.textContent += '> '+cmd+'\n[error: '+err.message+']\n\n'; out.scrollTop=out.scrollHeight; }
      throw err;
    });
}
function apiCmdSilent(cmd){
  return fetch('/api/cmd?cmd='+encodeURIComponent(cmd),{method:'POST',headers:{'Content-Type':'text/plain'},body:cmd})
    .then(r=>r.text());
}
function sendCmd(){ const c=$('cmdInput').value.trim(); if(!c)return; $('cmdInput').value=''; apiCmd(c); }
function quickCmd(c){ $('cmdInput').value=c; sendCmd(); }

poll();
// Adaptive polling: faster cadence while playing so the playhead moves
// smoothly, slower when idle to avoid hammering the WebServer + WiFi
// stack on a heap-tight ESP32.
let pollTimer=null;
function schedulePoll(){
  if(pollTimer) clearTimeout(pollTimer);
  // While ANY long-running radio operation is in progress on the firmware
  // side (BLE scan, BLE connect, WiFi scan), suspend rapid polling. The
  // WebServer/radio cannot service multiple concurrent requests reliably.
  // We still poll at a reduced rate just to detect when the operation
  // finishes.
  const busy = state && (state.ble_connecting || state.ble_scanning || state.wifi_scanning);
  if(busy){
    pollTimer = setTimeout(()=>{ poll(); schedulePoll(); }, 5000);
    return;
  }
  const interval = (state && state.playing) ? 700 : 3000;
  pollTimer = setTimeout(()=>{ poll(); schedulePoll(); }, interval);
}
schedulePoll();

// On page load (or F5), restore last BLE scan results from firmware so
// the user sees the device list they had before refresh. We delay the
// request 500ms to let the page finish loading (HTML, CSS, JS) and the
// initial /api/state poll complete - otherwise we fight for the single
// WebServer client slot. Also retry once if the first attempt fails.
window.addEventListener('load', ()=>{
  setTimeout(()=>{
    const tryRestore = (attempt)=>{
      fetch('/api/blec/results').then(r=>r.json()).then(d=>{
        if(d && d.results && d.results.length){
          window.lastBlecData = d;
          if($('blecResults')) renderBlecResults(d);
          console.log('[bootstrap] Restored '+d.results.length+' BLE scan result(s) from firmware.');
        } else {
          console.log('[bootstrap] No prior BLE scan results in firmware memory.');
        }
      }).catch(err=>{
        if(attempt < 2){
          console.log('[bootstrap] BLE restore attempt '+attempt+' failed, retrying in 1s...');
          setTimeout(()=>tryRestore(attempt+1), 1000);
        }
      });
    };
    tryRestore(1);
  }, 500);
});
</script>
</body></html>
)HTML";

// ---------------------------------------------------------------------------
// State JSON
// ---------------------------------------------------------------------------
// Lightweight polling state (~800 B). The pattern grid is fetched separately
// via /api/pattern_grid only when the client needs it (after a step toggle
// or pattern switch). This keeps the 1.5 s poll loop heap-friendly.
static String webStateJson() {
  String s;
  s.reserve(1200);
  s += "{\"bpm\":";   s += bpm;
  s += ",\"playing\":"; s += sequencerPlaying ? "true" : "false";
  s += ",\"editPattern\":"; s += editPattern;
  s += ",\"activePattern\":"; s += activePattern;
  s += ",\"currentStep\":"; s += currentStep;
  s += ",\"current_mode\":\""; s += appModeName(currentMode); s += "\"";
  // Sequencer playback mode: 0 = step grid, 1 = MIDI timeline player
  s += ",\"seq_mode\":"; s += (int)seqPlaybackMode;
  s += ",\"midi_events\":"; s += (int)midiEventCount;
  s += ",\"midi_play_pos\":"; s += (int)midiPlayPos;
  // Frontend uses these flags to suspend OTHER polling while one of the
  // long-running operations is in progress. The ESP32 WebServer has only
  // one client slot, BT/WiFi share the radio, and the BT host task on
  // core 0 hogs CPU during scans/connects. Concurrent HTTP polling would
  // saturate everything and make the UI appear frozen ("WiFi died").
  s += ",\"ble_connecting\":"; s += g_connectTaskRunning ? "true" : "false";
  s += ",\"ble_scanning\":";   s += (bleCentralState == BCS_SCANNING) ? "true" : "false";
  // WiFi scan is asynchronous; -1 = WIFI_SCAN_RUNNING, -2 = FAILED, >=0 = result count
  {
    int wfs = WiFi.scanComplete();
    s += ",\"wifi_scanning\":"; s += (wfs == WIFI_SCAN_RUNNING) ? "true" : "false";
  }
  s += ",\"songMode\":"; s += songMode ? "true" : "false";
  s += ",\"swing\":"; s += swing;
  s += ",\"tracks\":[";
  for (int i = 0; i < SEQ_TRACKS; i++) {
    if (i) s += ",";
    SeqTrack &t = seqTracks[i];
    s += "{\"name\":\""; s += t.name; s += "\"";
    s += ",\"channel\":";  s += t.channel;
    s += ",\"baseNote\":"; s += t.baseNote;
    s += ",\"velocity\":"; s += t.velocity;
    s += ",\"gateMs\":";   s += t.gateMs;
    s += ",\"bankMSB\":";  s += (int)t.bankMSB;
    s += ",\"bankLSB\":";  s += (int)t.bankLSB;
    s += ",\"program\":";  s += (int)t.program;
    s += ",\"muted\":";    s += t.muted ? "true" : "false";
    s += "}";
  }
  s += "],\"song\":[";
  for (int i = 0; i < 16; i++) {
    if (i) s += ",";
    s += (int)songChain[i];
  }
  s += "]}";
  return s;
}

// Separate endpoint: just the pattern grid for `editPattern`. ~2 KB.
// Client fetches this only on demand: page load, after a step toggle, or
// after switching `editPattern`. Not part of the polling loop.
static String webPatternGridJson() {
  String s;
  s.reserve(2200);
  s += "{\"editPattern\":"; s += editPattern;
  s += ",\"pattern\":[";
  uint8_t p = editPattern;
  for (int t = 0; t < SEQ_TRACKS; t++) {
    if (t) s += ",";
    s += "[";
    for (int st = 0; st < SEQ_STEPS; st++) {
      if (st) s += ",";
      s += (int)seqPatterns[p][t][st];
    }
    s += "]";
  }
  s += "]}";
  return s;
}

// ---------------------------------------------------------------------------
// Handlers
// ---------------------------------------------------------------------------
static void webHandleRoot() {
  // Chunked transfer to avoid Content-Length mismatch on large PROGMEM strings.
  // Critical: check client connection in every iteration. F5 in browser
  // aborts the previous request mid-transfer; without this check, we keep
  // calling sendContent() on a dead socket which exhausts internal buffers
  // and eventually deadlocks the TCP stack -> WiFi appears to "die".
  const size_t total = strlen_P(WEB_INDEX);
  const size_t CHUNK = 512;
  webServer.setContentLength(total);
  webServer.send(200, "text/html", "");
  WiFiClient client = webServer.client();
  char* buf = (char*)malloc(CHUNK + 1);
  if (!buf) {
    webServer.sendContent("");
    return;
  }
  for (size_t off = 0; off < total; off += CHUNK) {
    if (!client.connected()) {
      // Browser aborted (F5, navigated away). Stop writing immediately.
      break;
    }
    size_t n = total - off;
    if (n > CHUNK) n = CHUNK;
    memcpy_P(buf, WEB_INDEX + off, n);
    buf[n] = 0;
    webServer.sendContent(buf, n);
    // Yield every 4 KB so WiFi/BLE tasks aren't starved during transfer
    if ((off & 0x0FFF) == 0) yield();
  }
  free(buf);
  if (client.connected()) webServer.sendContent("");
}
static void webHandleState() { webServer.send(200, "application/json", webStateJson()); }

static void webHandlePlay() {
  bool wasPlaying = sequencerPlaying;
  sequencerPlaying = !sequencerPlaying;

  if (seqPlaybackMode == SEQ_MODE_MIDI_PLAYER) {
    // Timeline-based MIDI playback
    if (sequencerPlaying && !wasPlaying) {
      midiPlayerStart();
    } else if (!sequencerPlaying && wasPlaying) {
      midiPlayerStop();
    }
  } else {
    // Step-grid sequencer
    if (!sequencerPlaying) {
      stopAllPlayingNotes();
    } else if (!wasPlaying) {
      seqSendInitMidi();
    }
  }
  uiDirty = true;
  webServer.send(200, "application/json", webStateJson());
}

static void webHandleStep() {
  uint8_t p = webServer.arg("p").toInt();
  uint8_t t = webServer.arg("t").toInt();
  uint8_t s = webServer.arg("s").toInt();
  seqWebToggleStep(p, t, s);
  uiDirty = true;
  webServer.send(200, "application/json", webStateJson());
}

static void webHandleClear() {
  memset(seqPatterns[editPattern], 0, sizeof(seqPatterns[editPattern]));
  uiDirty = true;
  webServer.send(200, "application/json", webStateJson());
}

static void webHandleSave() {
  Serial.println(F("[WEB] /api/save called from web UI"));
  seqSaveToNVS();
  webServer.send(200, "application/json", webStateJson());
}

// ----------------------------------------------------------------------
// MIDI import (POST /api/seq/import)
// ----------------------------------------------------------------------
// Body is a compact JSON produced by frontend MIDI parser:
//
// {
//   "bpm": 120,
//   "tracks": [
//     {"slot":0, "channel":1, "name":"Lead", "baseNote":60, "patches":[0,255,...]},
//     ...
//   ],
//   "patterns": [
//     // pattern 0..3, each is array of 8 tracks, each is array of 64 cells
//     [[0,0,127,0,...],[0,0,...],...],
//     ...
//   ]
// }
//
// Cell value: 0 = step off; 1..127 = step ON with this velocity; 128 = step
// ON with track default velocity.
// ----------------------------------------------------------------------

// POST /api/seq/mode?v=0|1   - switch playback mode (0=step grid, 1=midi player)
static void webHandleSeqMode() {
  int v = webServer.arg("v").toInt();
  if (v != 0 && v != 1) {
    webServer.send(400, "application/json", "{\"ok\":false,\"err\":\"v must be 0 or 1\"}");
    return;
  }
  // Stop playback first so we don't leave hanging notes
  if (sequencerPlaying) {
    sequencerPlaying = false;
    if (seqPlaybackMode == SEQ_MODE_MIDI_PLAYER) midiPanicAllNotes();
    else stopAllPlayingNotes();
  }
  seqPlaybackMode = (SeqPlaybackMode)v;
  Serial.printf("[WEB] Playback mode -> %s\n",
                v == 0 ? "STEP_GRID" : "MIDI_PLAYER");
  uiDirty = true;
  webServer.send(200, "application/json", webStateJson());
}

// ----------------------------------------------------------------------
// MIDI Timeline import - chunked protocol (POST /api/midi/begin, /chunk, /end)
// ----------------------------------------------------------------------
// ESP32 WebServer has a small max body size (~7 KB). Full timeline can be
// 100+ KB so we split into chunks. Protocol:
//   1. POST /api/midi/begin  - body has metadata + total event count
//                              ESP allocates timeline buffer
//   2. POST /api/midi/chunk?from=N - body has 100-200 events as JSON array
//                              ESP writes them to midiTimeline[N..N+len]
//   3. POST /api/midi/end    - finalizes the import (auto-switch mode etc.)
// ----------------------------------------------------------------------

// GET /api/midi/info - pre-flight check: tells frontend how many events
// can fit right now (based on current free heap and safety reserve).
static void webHandleMidiInfo() {
  uint16_t maxEvents = midiCalculateMaxEvents();
  String resp = "{\"maxEvents\":";
  resp += maxEvents;
  resp += ",\"hardCap\":";
  resp += MIDI_MAX_EVENTS;
  resp += ",\"loaded\":";
  resp += midiEventCount;
  resp += ",\"capacity\":";
  resp += midiEventCap;
  resp += ",\"heap\":";
  resp += ESP.getFreeHeap();
  resp += "}";
  webServer.send(200, "application/json", resp);
}

static void webHandleMidiBegin() {
  if (!webServer.hasArg("plain")) {
    webServer.send(400, "application/json", "{\"ok\":false,\"err\":\"no body\"}");
    return;
  }
  String body = webServer.arg("plain");
  Serial.printf("[MIDI] /api/midi/begin: body=%u B, heap=%u B\n",
                (unsigned)body.length(), (unsigned)ESP.getFreeHeap());

  // Stop playback first
  if (sequencerPlaying) {
    sequencerPlaying = false;
    if (seqPlaybackMode == SEQ_MODE_MIDI_PLAYER) midiPanicAllNotes();
    else stopAllPlayingNotes();
  }

  int p;
  // Division
  p = body.indexOf("\"division\":");
  if (p < 0) {
    webServer.send(400, "application/json", "{\"ok\":false,\"err\":\"no division\"}");
    return;
  }
  midiDivision = body.substring(p + 11, body.indexOf(',', p)).toInt();
  if (midiDivision < 24 || midiDivision > 4800) midiDivision = 480;

  // Event count for malloc sizing
  p = body.indexOf("\"count\":");
  if (p < 0) {
    webServer.send(400, "application/json", "{\"ok\":false,\"err\":\"no count\"}");
    return;
  }
  int evCount = body.substring(p + 8, body.indexOf(',', p)).toInt();
  if (evCount < 0) evCount = 0;
  if (evCount > MIDI_MAX_EVENTS) {
    Serial.printf("[MIDI] WARN: %d > MAX_EVENTS=%d, truncating\n", evCount, MIDI_MAX_EVENTS);
    evCount = MIDI_MAX_EVENTS;
  }
  if (!midiTimelineAlloc(evCount)) {
    webServer.send(500, "application/json", "{\"ok\":false,\"err\":\"malloc failed\"}");
    return;
  }
  midiEventCount = 0;  // grows as chunks arrive

  // Tempos
  midiTempoCount = 0;
  p = body.indexOf("\"tempos\":[");
  if (p > 0) {
    int cur = p + 10;
    while (midiTempoCount < MIDI_MAX_TEMPO_CHANGES) {
      int o1 = body.indexOf('{', cur);
      int arrEnd = body.indexOf(']', cur);
      if (o1 < 0 || (arrEnd > 0 && o1 > arrEnd)) break;
      int o2 = body.indexOf('}', o1);
      if (o2 < 0) break;
      String entry = body.substring(o1, o2 + 1);
      int tp = entry.indexOf("\"tick\":");
      int up = entry.indexOf("\"us\":");
      if (tp >= 0 && up >= 0) {
        midiTempos[midiTempoCount].tick = entry.substring(tp + 7, entry.indexOf(',', tp)).toInt();
        midiTempos[midiTempoCount].usecPerQuarter = entry.substring(up + 5, entry.indexOf('}', up)).toInt();
        midiTempoCount++;
      }
      cur = o2 + 1;
    }
  }
  if (midiTempoCount == 0) {
    midiTempos[0].tick = 0;
    midiTempos[0].usecPerQuarter = 500000;
    midiTempoCount = 1;
  }

  // SysEx blobs
  memset(seqSysExInit, 0, sizeof(seqSysExInit));
  p = body.indexOf("\"sysex\":[");
  uint8_t sysexCount = 0;
  if (p > 0) {
    int cur = p + 9;
    while (sysexCount < SEQ_MAX_SYSEX) {
      int o1 = body.indexOf('{', cur);
      int arrEnd = body.indexOf(']', cur);
      if (o1 < 0 || (arrEnd > 0 && o1 > arrEnd)) break;
      int o2 = body.indexOf('}', o1);
      if (o2 < 0) break;
      String entry = body.substring(o1, o2 + 1);
      int dp = entry.indexOf("\"data\":\"");
      if (dp < 0) { cur = o2 + 1; continue; }
      int de = entry.indexOf('"', dp + 8);
      if (de < 0) { cur = o2 + 1; continue; }
      String hex = entry.substring(dp + 8, de);
      int byteCount = 0;
      auto hv = [](char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return 0;
      };
      for (int i = 0; i + 1 < (int)hex.length() && byteCount < SEQ_SYSEX_MAX; i += 2) {
        seqSysExInit[sysexCount].data[byteCount++] =
          (uint8_t)((hv(hex[i]) << 4) | hv(hex[i+1]));
      }
      seqSysExInit[sysexCount].len = byteCount;
      sysexCount++;
      cur = o2 + 1;
    }
  }

  Serial.printf("[MIDI] Begin OK: capacity=%d events, %d tempo(s), %d sysex, heap=%u\n",
                evCount, midiTempoCount, sysexCount, (unsigned)ESP.getFreeHeap());

  String resp = "{\"ok\":true,\"capacity\":";
  resp += evCount;
  resp += ",\"heap\":";
  resp += ESP.getFreeHeap();
  resp += "}";
  webServer.send(200, "application/json", resp);
}

static void webHandleMidiChunk() {
  if (!midiTimeline) {
    webServer.send(400, "application/json", "{\"ok\":false,\"err\":\"no timeline allocated - call /begin first\"}");
    return;
  }
  if (!webServer.hasArg("plain")) {
    webServer.send(400, "application/json", "{\"ok\":false,\"err\":\"no body\"}");
    return;
  }
  int fromIdx = webServer.arg("from").toInt();
  if (fromIdx < 0 || fromIdx >= midiEventCap) {
    webServer.send(400, "application/json", "{\"ok\":false,\"err\":\"from out of range\"}");
    return;
  }
  String body = webServer.arg("plain");

  // Parse events array - body is like {"events":[{"t":..,"s":..,"d1":..,"d2":..,"f":..},...]}
  int p = body.indexOf("\"events\":[");
  if (p < 0) {
    webServer.send(400, "application/json", "{\"ok\":false,\"err\":\"no events\"}");
    return;
  }
  int cur = p + 10;
  int idx = fromIdx;
  int parsedCount = 0;
  while (idx < midiEventCap) {
    int o1 = body.indexOf('{', cur);
    if (o1 < 0) break;
    int o2 = body.indexOf('}', o1);
    if (o2 < 0) break;
    String e = body.substring(o1, o2 + 1);
    MidiTimelineEvent& ev = midiTimeline[idx];
    ev.tick = 0; ev.status = 0; ev.data1 = 0; ev.data2 = 0; ev.flags = 0;

    int tp = e.indexOf("\"t\":");
    if (tp >= 0) ev.tick = e.substring(tp + 4, e.indexOf(',', tp)).toInt();
    int sp = e.indexOf("\"s\":");
    if (sp >= 0) ev.status = (uint8_t)e.substring(sp + 4, e.indexOf(',', sp)).toInt();
    int d1p = e.indexOf("\"d1\":");
    if (d1p >= 0) ev.data1 = (uint8_t)e.substring(d1p + 5, e.indexOf(',', d1p)).toInt();
    int d2p = e.indexOf("\"d2\":");
    if (d2p >= 0) {
      int end = e.indexOf(',', d2p);
      if (end < 0) end = e.indexOf('}', d2p);
      ev.data2 = (uint8_t)e.substring(d2p + 5, end).toInt();
    }
    int fp = e.indexOf("\"f\":");
    if (fp >= 0) {
      int end = e.indexOf(',', fp);
      if (end < 0) end = e.indexOf('}', fp);
      ev.flags = (uint8_t)e.substring(fp + 4, end).toInt();
    }
    idx++;
    parsedCount++;
    cur = o2 + 1;
  }
  if (idx > midiEventCount) midiEventCount = idx;

  String resp = "{\"ok\":true,\"parsed\":";
  resp += parsedCount;
  resp += ",\"total\":";
  resp += midiEventCount;
  resp += "}";
  webServer.send(200, "application/json", resp);
}

static void webHandleMidiEnd() {
  Serial.printf("[MIDI] /api/midi/end: %u events loaded, division=%u, %u tempo change(s)\n",
                (unsigned)midiEventCount, (unsigned)midiDivision, (unsigned)midiTempoCount);

  // Auto-switch to MIDI Player mode
  seqPlaybackMode = SEQ_MODE_MIDI_PLAYER;
  midiPlayPos = 0;

  // Compute song duration
  uint32_t totalMs = 0;
  if (midiEventCount > 0) {
    totalMs = midiTickToMs(midiTimeline[midiEventCount - 1].tick);
  }

  String resp = "{\"ok\":true,\"events\":";
  resp += midiEventCount;
  resp += ",\"durationMs\":";
  resp += totalMs;
  resp += ",\"heap\":";
  resp += ESP.getFreeHeap();
  resp += "}";
  uiDirty = true;
  webServer.send(200, "application/json", resp);
}

// Old single-shot endpoint kept for backwards compat (only works for tiny files)
static void webHandleMidiTimelineImport() {
  if (!webServer.hasArg("plain")) {
    webServer.send(400, "application/json", "{\"ok\":false,\"err\":\"no body\"}");
    return;
  }
  String body = webServer.arg("plain");
  Serial.printf("[WEB] /api/midi/import: body=%u bytes (heap=%u)\n",
                (unsigned)body.length(), (unsigned)ESP.getFreeHeap());

  // Stop playback
  if (sequencerPlaying) {
    sequencerPlaying = false;
    if (seqPlaybackMode == SEQ_MODE_MIDI_PLAYER) midiPanicAllNotes();
    else stopAllPlayingNotes();
  }

  // Parse division
  int p = body.indexOf("\"division\":");
  if (p < 0) {
    webServer.send(400, "application/json", "{\"ok\":false,\"err\":\"no division\"}");
    return;
  }
  midiDivision = body.substring(p + 11, body.indexOf(',', p)).toInt();
  if (midiDivision < 24 || midiDivision > 4800) midiDivision = 480;

  // Parse tempos
  midiTempoCount = 0;
  p = body.indexOf("\"tempos\":[");
  if (p > 0) {
    int cur = p + 10;
    while (midiTempoCount < MIDI_MAX_TEMPO_CHANGES) {
      int o1 = body.indexOf('{', cur);
      int arrEnd = body.indexOf(']', cur);
      if (o1 < 0 || (arrEnd > 0 && o1 > arrEnd)) break;
      int o2 = body.indexOf('}', o1);
      if (o2 < 0) break;
      String entry = body.substring(o1, o2 + 1);
      int tp = entry.indexOf("\"tick\":");
      int up = entry.indexOf("\"us\":");
      if (tp >= 0 && up >= 0) {
        midiTempos[midiTempoCount].tick = entry.substring(tp + 7, entry.indexOf(',', tp)).toInt();
        midiTempos[midiTempoCount].usecPerQuarter = entry.substring(up + 5, entry.indexOf('}', up)).toInt();
        midiTempoCount++;
      }
      cur = o2 + 1;
    }
  }
  if (midiTempoCount == 0) {
    // Default 120 BPM
    midiTempos[0].tick = 0;
    midiTempos[0].usecPerQuarter = 500000;
    midiTempoCount = 1;
  }
  Serial.printf("[MIDI] %u tempo change(s), division=%u\n",
                (unsigned)midiTempoCount, (unsigned)midiDivision);

  // Parse SysEx blobs (same format as seq import)
  memset(seqSysExInit, 0, sizeof(seqSysExInit));
  p = body.indexOf("\"sysex\":[");
  uint8_t sysexCount = 0;
  if (p > 0) {
    int cur = p + 9;
    while (sysexCount < SEQ_MAX_SYSEX) {
      int o1 = body.indexOf('{', cur);
      int arrEnd = body.indexOf(']', cur);
      if (o1 < 0 || (arrEnd > 0 && o1 > arrEnd)) break;
      int o2 = body.indexOf('}', o1);
      if (o2 < 0) break;
      String entry = body.substring(o1, o2 + 1);
      int dp = entry.indexOf("\"data\":\"");
      if (dp < 0) { cur = o2 + 1; continue; }
      int de = entry.indexOf('"', dp + 8);
      if (de < 0) { cur = o2 + 1; continue; }
      String hex = entry.substring(dp + 8, de);
      int byteCount = 0;
      auto hv = [](char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return 0;
      };
      for (int i = 0; i + 1 < (int)hex.length() && byteCount < SEQ_SYSEX_MAX; i += 2) {
        seqSysExInit[sysexCount].data[byteCount++] =
          (uint8_t)((hv(hex[i]) << 4) | hv(hex[i+1]));
      }
      seqSysExInit[sysexCount].len = byteCount;
      sysexCount++;
      cur = o2 + 1;
    }
  }

  // Count events first (for malloc sizing) then parse them
  p = body.indexOf("\"events\":[");
  if (p < 0) {
    webServer.send(400, "application/json", "{\"ok\":false,\"err\":\"no events\"}");
    return;
  }
  int eventsStart = p + 10;
  int eventsEnd = body.indexOf("]", eventsStart);
  // Quick scan: count opening braces
  int evCount = 0;
  for (int i = eventsStart; i < eventsEnd; i++) if (body[i] == '{') evCount++;
  if (evCount == 0) evCount = 0;
  if (evCount > MIDI_MAX_EVENTS) {
    Serial.printf("[MIDI] WARN: %d events exceeds MIDI_MAX_EVENTS=%d, truncating.\n",
                  evCount, MIDI_MAX_EVENTS);
    evCount = MIDI_MAX_EVENTS;
  }
  if (!midiTimelineAlloc(evCount)) {
    webServer.send(500, "application/json", "{\"ok\":false,\"err\":\"malloc failed\"}");
    return;
  }

  // Second pass: actually parse events
  int cur = eventsStart;
  while (cur < eventsEnd && midiEventCount < midiEventCap) {
    int o1 = body.indexOf('{', cur);
    if (o1 < 0 || o1 > eventsEnd) break;
    int o2 = body.indexOf('}', o1);
    if (o2 < 0) break;
    String e = body.substring(o1, o2 + 1);
    MidiTimelineEvent& ev = midiTimeline[midiEventCount];
    ev.tick = 0; ev.status = 0; ev.data1 = 0; ev.data2 = 0; ev.flags = 0;

    int tp = e.indexOf("\"t\":");
    if (tp >= 0) ev.tick = e.substring(tp + 4, e.indexOf(',', tp)).toInt();
    int sp = e.indexOf("\"s\":");
    if (sp >= 0) ev.status = (uint8_t)e.substring(sp + 4, e.indexOf(',', sp)).toInt();
    int d1p = e.indexOf("\"d1\":");
    if (d1p >= 0) ev.data1 = (uint8_t)e.substring(d1p + 5, e.indexOf(',', d1p)).toInt();
    int d2p = e.indexOf("\"d2\":");
    if (d2p >= 0) {
      int end = e.indexOf(',', d2p);
      if (end < 0) end = e.indexOf('}', d2p);
      ev.data2 = (uint8_t)e.substring(d2p + 5, end).toInt();
    }
    int fp = e.indexOf("\"f\":");
    if (fp >= 0) {
      int end = e.indexOf(',', fp);
      if (end < 0) end = e.indexOf('}', fp);
      ev.flags = (uint8_t)e.substring(fp + 4, end).toInt();
    }
    midiEventCount++;
    cur = o2 + 1;
  }

  Serial.printf("[MIDI] Imported %u events, %u SysEx blobs. Heap=%u B\n",
                (unsigned)midiEventCount, (unsigned)sysexCount,
                (unsigned)ESP.getFreeHeap());

  // Auto-switch to MIDI Player mode
  seqPlaybackMode = SEQ_MODE_MIDI_PLAYER;
  midiPlayPos = 0;

  // Compute song duration in ms
  uint32_t totalMs = 0;
  if (midiEventCount > 0) {
    totalMs = midiTickToMs(midiTimeline[midiEventCount - 1].tick);
  }

  String resp = "{\"ok\":true,\"events\":";
  resp += midiEventCount;
  resp += ",\"tempos\":";
  resp += midiTempoCount;
  resp += ",\"sysex\":";
  resp += sysexCount;
  resp += ",\"durationMs\":";
  resp += totalMs;
  resp += ",\"heap\":";
  resp += ESP.getFreeHeap();
  resp += "}";
  uiDirty = true;
  webServer.send(200, "application/json", resp);
}

// ----------------------------------------------------------------------
// Step-grid MIDI import (POST /api/seq/import) - quantized 16th notes
// ----------------------------------------------------------------------
static void webHandleSeqImport() {
  if (!webServer.hasArg("plain")) {
    webServer.send(400, "application/json", "{\"ok\":false,\"err\":\"no body\"}");
    return;
  }
  String body = webServer.arg("plain");
  Serial.printf("[WEB] /api/seq/import called, body=%u bytes\n", (unsigned)body.length());

  // Stop sequencer to avoid concurrent mutation
  bool wasPlaying = sequencerPlaying;
  sequencerPlaying = false;
  delay(20);

  // Naive JSON parser - we know the structure exactly
  int p;

  // BPM
  p = body.indexOf("\"bpm\":");
  if (p > 0) {
    int v = body.substring(p + 6, body.indexOf(',', p)).toInt();
    if (v >= 40 && v <= 240) bpm = v;
  }

  // Clear all patterns first
  for (int pat = 0; pat < SEQ_PATTERNS; pat++) {
    memset(seqPatterns[pat], 0, sizeof(seqPatterns[pat]));
  }

  // Tracks block
  p = body.indexOf("\"tracks\":[");
  if (p > 0) {
    int end = body.indexOf("],\"patterns", p);
    if (end < 0) end = body.length();
    int cur = p + 10;  // after [
    while (cur < end) {
      int o1 = body.indexOf('{', cur);
      if (o1 < 0 || o1 > end) break;
      int o2 = body.indexOf('}', o1);
      if (o2 < 0) break;
      String trk = body.substring(o1, o2 + 1);
      int slot = -1, ch = 1, baseNote = 60;
      String name = "";
      int sp;
      sp = trk.indexOf("\"slot\":");
      if (sp >= 0) slot = trk.substring(sp + 7, trk.indexOf(',', sp)).toInt();
      sp = trk.indexOf("\"channel\":");
      if (sp >= 0) ch = trk.substring(sp + 10, trk.indexOf(',', sp)).toInt();
      sp = trk.indexOf("\"baseNote\":");
      if (sp >= 0) baseNote = trk.substring(sp + 11, trk.indexOf(',', sp)).toInt();
      sp = trk.indexOf("\"name\":\"");
      if (sp >= 0) {
        int e = trk.indexOf('"', sp + 8);
        if (e > 0) name = trk.substring(sp + 8, e);
      }
      // Optional fields - if present in JSON, set the corresponding init
      auto extractByte = [&](const char* key, uint8_t& dest) {
        int kp = trk.indexOf(key);
        if (kp >= 0) {
          int v = trk.substring(kp + strlen(key), trk.indexOf(',', kp)).toInt();
          if (v >= 0 && v <= 127) dest = (uint8_t)v;
          else if (v == 255) dest = 0xFF;
        }
      };
      if (slot >= 0 && slot < SEQ_TRACKS) {
        if (ch < 1) ch = 1; if (ch > 16) ch = 16;
        if (baseNote < 0) baseNote = 0; if (baseNote > 127) baseNote = 127;
        seqTracks[slot].channel = ch;
        seqTracks[slot].baseNote = baseNote;
        if (name.length() > 0) {
          strncpy(seqTracks[slot].name, name.c_str(), 8);
          seqTracks[slot].name[8] = 0;
        }
        // Optional init data
        extractByte("\"bankMSB\":", seqTracks[slot].bankMSB);
        extractByte("\"bankLSB\":", seqTracks[slot].bankLSB);
        extractByte("\"program\":", seqTracks[slot].program);
        extractByte("\"volume\":",  seqTrackInitVolume[slot]);
        extractByte("\"pan\":",     seqTrackInitPan[slot]);
        extractByte("\"reverb\":",  seqTrackInitReverb[slot]);
        extractByte("\"chorus\":",  seqTrackInitChorus[slot]);
        // Standard - special: 0..4 valid, 255 = none
        int kp = trk.indexOf("\"standard\":");
        if (kp >= 0) {
          int v = trk.substring(kp + 11, trk.indexOf(',', kp)).toInt();
          if (v <= 4) seqTrackStandard[slot] = (uint8_t)v;
          else seqTrackStandard[slot] = MSTD_NONE;
        }
      }
      cur = o2 + 1;
    }
  }

  // SysEx block: array of { "channel": N, "data": "F0..F7" hex }
  // Clear old SysEx slots first
  memset(seqSysExInit, 0, sizeof(seqSysExInit));
  p = body.indexOf("\"sysex\":[");
  if (p > 0) {
    int cur = p + 9;
    int slotIdx = 0;
    while (slotIdx < SEQ_MAX_SYSEX) {
      int o1 = body.indexOf('{', cur);
      if (o1 < 0) break;
      int o2 = body.indexOf('}', o1);
      if (o2 < 0) break;
      String entry = body.substring(o1, o2 + 1);
      int chp = entry.indexOf("\"channel\":");
      uint8_t ch = 0;
      if (chp >= 0) ch = entry.substring(chp + 10, entry.indexOf(',', chp)).toInt() & 0x0F;
      int dp = entry.indexOf("\"data\":\"");
      if (dp < 0) { cur = o2 + 1; continue; }
      int de = entry.indexOf('"', dp + 8);
      if (de < 0) { cur = o2 + 1; continue; }
      String hex = entry.substring(dp + 8, de);
      // Decode hex pairs into seqSysExInit[slotIdx].data
      int byteCount = 0;
      for (int i = 0; i + 1 < (int)hex.length() && byteCount < SEQ_SYSEX_MAX; i += 2) {
        char c1 = hex[i], c2 = hex[i+1];
        auto hv = [](char c) {
          if (c >= '0' && c <= '9') return c - '0';
          if (c >= 'A' && c <= 'F') return c - 'A' + 10;
          if (c >= 'a' && c <= 'f') return c - 'a' + 10;
          return 0;
        };
        seqSysExInit[slotIdx].data[byteCount++] = (uint8_t)((hv(c1) << 4) | hv(c2));
      }
      seqSysExInit[slotIdx].len = byteCount;
      seqSysExInit[slotIdx].channel = ch;
      slotIdx++;
      cur = o2 + 1;
      // Check end of array
      int next = body.indexOf('{', cur);
      int arrEnd = body.indexOf(']', cur);
      if (arrEnd >= 0 && (next < 0 || arrEnd < next)) break;
    }
    Serial.printf("[WEB] Imported %d SysEx blob(s)\n", slotIdx);
  }

  // Patterns block: 4 patterns, each [8 tracks of [64 cells]]
  p = body.indexOf("\"patterns\":[");
  if (p > 0) {
    int cur = p + 12;
    for (int pat = 0; pat < SEQ_PATTERNS && cur < (int)body.length(); pat++) {
      // Find pattern start [
      int patStart = body.indexOf('[', cur);
      if (patStart < 0) break;
      cur = patStart + 1;
      for (int t = 0; t < SEQ_TRACKS && cur < (int)body.length(); t++) {
        int trkStart = body.indexOf('[', cur);
        if (trkStart < 0) break;
        int trkEnd = body.indexOf(']', trkStart);
        if (trkEnd < 0) break;
        // Parse comma-separated cells
        String cells = body.substring(trkStart + 1, trkEnd);
        int s = 0, prev = 0;
        for (int i = 0; i <= (int)cells.length() && s < SEQ_STEPS; i++) {
          if (i == (int)cells.length() || cells[i] == ',') {
            int v = cells.substring(prev, i).toInt();
            SeqStepCell cell = 0;
            if (v == 128) {
              // Use track default velocity (encoded as 0x80 + 0)
              cell = 0x80;
            } else if (v > 0 && v <= 127) {
              cell = 0x80 | (v & 0x7F);
            }
            seqPatterns[pat][t][s++] = cell;
            prev = i + 1;
          }
        }
        cur = trkEnd + 1;
      }
      // Skip to next pattern's [
      cur = body.indexOf(']', cur) + 1;
    }
  }

  // Save to NVS
  seqSaveToNVS();
  uiDirty = true;
  if (wasPlaying) sequencerPlaying = true;

  // Count what we got
  int activeSteps = 0;
  for (int pat = 0; pat < SEQ_PATTERNS; pat++)
    for (int t = 0; t < SEQ_TRACKS; t++)
      for (int s = 0; s < SEQ_STEPS; s++)
        if (seqPatterns[pat][t][s] & 0x80) activeSteps++;

  Serial.printf("[WEB] MIDI import done: BPM=%d, %d active steps total\n",
                bpm, activeSteps);

  String resp = "{\"ok\":true,\"activeSteps\":";
  resp += activeSteps;
  resp += ",\"bpm\":";
  resp += bpm;
  resp += "}";
  webServer.send(200, "application/json", resp);
}

static void webHandlePattern() {
  int v = webServer.arg("v").toInt();
  if (v >= 0 && v < SEQ_PATTERNS) {
    editPattern = v;
    if (!sequencerPlaying || !songMode) activePattern = v;
  }
  uiDirty = true;
  webServer.send(200, "application/json", webStateJson());
}

static void webHandleBpm() {
  int v = webServer.arg("v").toInt();
  if (v >= 40 && v <= 240) {
    bpm = v;
    recalcStepInterval();
  }
  uiDirty = true;
  webServer.send(200, "application/json", webStateJson());
}

static void webHandleTrack() {
  int i = webServer.arg("i").toInt();
  if (i < 0 || i >= SEQ_TRACKS) {
    webServer.send(400, "text/plain", "bad track");
    return;
  }
  SeqTrack &t = seqTracks[i];
  if (webServer.hasArg("name")) {
    String n = webServer.arg("name");
    n = n.substring(0, 8);
    strncpy(t.name, n.c_str(), 8);
    t.name[8] = 0;
  }
  if (webServer.hasArg("channel"))   t.channel  = constrain(webServer.arg("channel").toInt(), 0, 15);
  if (webServer.hasArg("baseNote"))  t.baseNote = constrain(webServer.arg("baseNote").toInt(), 0, 127);
  if (webServer.hasArg("velocity"))  t.velocity = constrain(webServer.arg("velocity").toInt(), 1, 127);
  if (webServer.hasArg("gateMs"))    t.gateMs   = constrain(webServer.arg("gateMs").toInt(), 20, 4000);
  if (webServer.hasArg("bankMSB"))   { int v = webServer.arg("bankMSB").toInt(); t.bankMSB = (v < 0) ? 0xFF : v; }
  if (webServer.hasArg("bankLSB"))   { int v = webServer.arg("bankLSB").toInt(); t.bankLSB = (v < 0) ? 0xFF : v; }
  if (webServer.hasArg("program"))   { int v = webServer.arg("program").toInt(); t.program = (v < 0) ? 0xFF : v; }
  if (webServer.hasArg("muted"))     t.muted = webServer.arg("muted").toInt() != 0;
  uiDirty = true;
  webServer.send(200, "application/json", webStateJson());
}

static void webHandleSong() {
  int i = webServer.arg("i").toInt();
  int v = webServer.arg("v").toInt();
  if (i < 0 || i >= 16) { webServer.send(400, "text/plain", "bad slot"); return; }
  if (v < 0) songChain[i] = 0xFF;
  else if (v < SEQ_PATTERNS) songChain[i] = v;
  songLen = 0;
  for (int k = 0; k < 16; k++) if (songChain[k] != 0xFF) songLen = k + 1;
  if (songLen == 0) songLen = 1;
  uiDirty = true;
  webServer.send(200, "application/json", webStateJson());
}

static void webHandleSongMode() {
  songMode = webServer.arg("v").toInt() != 0;
  uiDirty = true;
  webServer.send(200, "application/json", webStateJson());
}

static void webHandlePanic() {
  sequencerPlaying = false;
  stopAllPlayingNotes();
  uiDirty = true;
  webServer.send(200, "application/json", webStateJson());
}

static void webHandleSysEx() {
  String u = webServer.uri();
  if      (u.endsWith("/gm"))   sysexGmOn();
  else if (u.endsWith("/gm2"))  sysexGm2On();
  else if (u.endsWith("/gs"))   sysexGsReset();
  else if (u.endsWith("/xg"))   sysexXgOn();
  else if (u.endsWith("/mt32")) sysexMt32Reset();
  else if (u.endsWith("/all"))  {
    sysexGmOn();    delay(60);
    sysexGsReset(); delay(60);
    sysexXgOn();    delay(60);
    sysexMt32Reset();
  }
  webServer.send(200, "application/json", "{\"ok\":true}");
}

// ---------------------------------------------------------------------------
// /api/sysinfo, /api/log, /api/cmd  (diagnostic endpoints)
//
// Defined in diagnostics.h:
//   webLogBuf, webLogHead, webLogSeq, dualPrint, processCommand
// ---------------------------------------------------------------------------
extern char     webLogBuf[];
extern uint32_t webLogHead;
extern uint32_t webLogSeq;
extern uint8_t  activePattern;
extern int      swing;
extern void     processCommand(String& line);

#ifndef WEB_LOG_SIZE
#define WEB_LOG_SIZE 16384
#endif

// JSON string escape. Handles all 7 mandatory escapes (RFC 8259 sec 7) plus
// any control character below 0x20 as \u00xx. Bytes >= 0x7F are passed
// through unchanged: they're typically valid UTF-8 multi-byte sequences,
// and the JSON spec allows raw bytes >= 0x20 except for " and \.
static String jsonEscape(const String& s) {
  String out; out.reserve(s.length() + 8);
  for (size_t i = 0; i < s.length(); i++) {
    unsigned char c = (unsigned char)s[i];
    switch (c) {
      case '"':  out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n";  break;
      case '\r': out += "\\r";  break;
      case '\t': out += "\\t";  break;
      case '\b': out += "\\b";  break;
      case '\f': out += "\\f";  break;
      default:
        if (c < 0x20) {
          // Other control characters: emit as \u00XX
          char buf[8];
          snprintf(buf, sizeof(buf), "\\u%04X", c);
          out += buf;
        } else if (c == 0x7F) {
          out += "\\u007F";
        } else {
          out += (char)c;
        }
        break;
    }
  }
  return out;
}

static int seqCountActive(int p) {
  int n = 0;
  for (int t = 0; t < SEQ_TRACKS; t++)
    for (int s = 0; s < SEQ_STEPS; s++)
      if (seqPatterns[p][t][s] & 0x80) n++;
  return n;
}

static const char* seqResetReasonName() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:   return "POWER_ON";
    case ESP_RST_SW:        return "SOFTWARE";
    case ESP_RST_PANIC:     return "PANIC/CRASH";
    case ESP_RST_INT_WDT:   return "INT_WDT";
    case ESP_RST_TASK_WDT:  return "TASK_WDT";
    case ESP_RST_WDT:       return "WDT";
    case ESP_RST_DEEPSLEEP: return "DEEP_SLEEP";
    case ESP_RST_BROWNOUT:  return "BROWNOUT";
    default:                return "UNKNOWN";
  }
}

static void webHandleSysinfo() {
  String j;
  j.reserve(1536);
  j = "{";
  // BLE
  j += "\"ble_connected\":"; j += deviceConnected ? "true" : "false";
  j += ",\"ble_peer\":\""; j += deviceConnected ? "WIDI Thru6 BT" : ""; j += "\"";
  j += ",\"ble_mtu\":"; j += bleMtu;
  uint16_t payload = (bleMtu > 23) ? (bleMtu - 3) : BLE_MIDI_PAYLOAD_MAX;
  j += ",\"ble_payload\":"; j += payload;
  j += ",\"ble_name\":\""; j += jsonEscape(bleDeviceName); j += "\"";
  j += ",\"ble_tx_power\":"; j += bleTxPower;
  j += ",\"ble_advertising\":"; j += bleAdvActive ? "true" : "false";
  j += ",\"ble_mode\":\""; j += bleModeName(); j += "\"";
  j += ",\"ble_central_state\":\""; j += bleCentralStateName(); j += "\"";
  j += ",\"ble_target\":\""; j += jsonEscape(bleTargetName); j += "\"";
  j += ",\"ble_saved_mac\":\""; j += jsonEscape(bleSavedMac); j += "\"";

  // WiFi
  bool wc = (WiFi.status() == WL_CONNECTED);
  j += ",\"wifi_connected\":"; j += wc ? "true" : "false";
  if (wc) {
    int rssi = WiFi.RSSI();
    const char* q = rssi > -50 ? "Excellent" : rssi > -65 ? "Good" : rssi > -75 ? "Fair" : "Weak";
    j += ",\"wifi_ssid\":\""; j += jsonEscape(WiFi.SSID()); j += "\"";
    j += ",\"wifi_bssid\":\""; j += WiFi.BSSIDstr(); j += "\"";
    j += ",\"wifi_ip\":\""; j += WiFi.localIP().toString(); j += "\"";
    j += ",\"wifi_gw\":\""; j += WiFi.gatewayIP().toString(); j += "\"";
    j += ",\"wifi_channel\":"; j += WiFi.channel();
    j += ",\"wifi_rssi\":"; j += rssi;
    j += ",\"wifi_quality\":\""; j += q; j += "\"";
  }

  // Sequencer
  j += ",\"seq_playing\":"; j += sequencerPlaying ? "true" : "false";
  j += ",\"bpm\":"; j += bpm;
  j += ",\"swing\":"; j += swing;
  j += ",\"midi_clock_out\":"; j += sendMidiClock ? "true" : "false";
  j += ",\"active_pattern\":"; j += activePattern;
  j += ",\"edit_pattern\":"; j += editPattern;
  j += ",\"song_mode\":"; j += songMode ? "true" : "false";
  j += ",\"song_len\":"; j += songLen;
  j += ",\"pattern_steps\":[";
  for (int p = 0; p < SEQ_PATTERNS; p++) {
    if (p) j += ",";
    j += seqCountActive(p);
  }
  j += "]";

  // System
  j += ",\"free_heap\":"; j += (uint32_t)ESP.getFreeHeap();
  j += ",\"min_free_heap\":"; j += (uint32_t)ESP.getMinFreeHeap();
  j += ",\"max_alloc_heap\":"; j += (uint32_t)ESP.getMaxAllocHeap();
  j += ",\"uptime_s\":"; j += millis() / 1000;
  j += ",\"cpu_mhz\":"; j += getCpuFrequencyMhz();
  j += ",\"flash_mb\":"; j += ESP.getFlashChipSize() / (1024 * 1024);
  j += ",\"sdk\":\""; j += ESP.getSdkVersion(); j += "\"";
  j += ",\"reset_reason\":\""; j += seqResetReasonName(); j += "\"";
  j += ",\"display_on\":"; j += displayEnabled ? "true" : "false";

  j += "}";
  webServer.send(200, "application/json", j);
}

// Returns patches for the requested module as JSON array
static void webHandlePatches() {
  String m = webServer.arg("m"); m.toLowerCase();
  int mod = -1;
  if      (m == "mt32" || m == "0")   mod = MOD_MT32;
  else if (m == "sc55" || m == "1")   mod = MOD_SC55;
  else if (m == "sc88" || m == "2")   mod = MOD_SC88;
  else if (m == "mu2000" || m == "3") mod = MOD_MU2000;
  if (mod < 0) {
    webServer.send(400, "text/plain", "bad module");
    return;
  }
  uint8_t cnt = 0;
  const ModulePatch* list = getModulePatches(mod, &cnt);
  String out;
  out.reserve(2048);
  out = "[";
  for (int i = 0; i < cnt; i++) {
    if (i) out += ",";
    out += "{\"n\":\""; out += jsonEscape(String(list[i].name)); out += "\"";
    out += ",\"pc\":"; out += list[i].pc;
    out += ",\"msb\":"; out += list[i].msb;
    out += ",\"lsb\":"; out += list[i].lsb;
    out += "}";
  }
  out += "]";
  webServer.send(200, "application/json", out);
}

// Start a BLE scan (non-blocking). Client polls /api/blec/results.
static void webHandleBlecScan() {
  if (bleCentralState == BCS_SCANNING) {
    webServer.send(200, "application/json", "{\"status\":\"already_scanning\"}");
    return;
  }
  bleCentralStartScan(8);
  webServer.send(200, "application/json", "{\"status\":\"started\"}");
}

// Native JSON WiFi scan - same shape as ESP32S3_VirtualCDROM uses, so the
// CDROM-style WiFi scan endpoint. Returns ASYNCHRONOUSLY now - kicks off
// scan in background and returns immediately. Use /api/wifi/scan_results
// to poll for completion. Synchronous WiFi.scanNetworks() blocks for 2-5
// seconds during which the WebServer can't service any other requests,
// causing the browser to think WiFi died.
static void webHandleWifiScan() {
  // WiFi.scanNetworks(async=true, show_hidden=false, passive=false,
  //                   max_ms_per_chan=300, channel=0, ssid=NULL, bssid=NULL)
  // Async mode: returns -1 immediately, scan runs in background. Result
  // available via WiFi.scanComplete() or WiFi.scanNetworks() retval.
  // Critical: WIFI_SCAN_RUNNING constant = -1.
  int existing = WiFi.scanComplete();
  if (existing == WIFI_SCAN_RUNNING) {
    webServer.send(200, "application/json", "{\"status\":\"running\"}");
    return;
  }
  // Delete previous results if any
  if (existing >= 0) WiFi.scanDelete();
  // Kick off async scan
  WiFi.scanNetworks(true /*async*/, false /*hidden*/, false /*passive*/, 300);
  webServer.send(200, "application/json", "{\"status\":\"started\"}");
}

// Poll endpoint for WiFi scan results. Returns:
//   {status:"running"}              - scan still in progress
//   {status:"failed"}               - scan failed
//   {status:"done", results:[...]}  - scan complete with networks list
static void webHandleWifiScanResults() {
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) {
    webServer.send(200, "application/json", "{\"status\":\"running\"}");
    return;
  }
  if (n == WIFI_SCAN_FAILED) {
    webServer.send(200, "application/json", "{\"status\":\"failed\"}");
    return;
  }
  String j;
  j.reserve(2048);
  j = "{\"status\":\"done\",\"results\":[";
  for (int i = 0; i < n; i++) {
    if (i) j += ",";
    int ch = WiFi.channel(i);
    const char* band = (ch >= 36) ? "5G" : "2.4G";
    j += "{\"ssid\":\""; j += jsonEscape(WiFi.SSID(i)); j += "\"";
    j += ",\"bssid\":\""; j += WiFi.BSSIDstr(i); j += "\"";
    j += ",\"rssi\":"; j += WiFi.RSSI(i);
    j += ",\"ch\":"; j += ch;
    j += ",\"band\":\""; j += band; j += "\"";
    j += ",\"enc\":"; j += (WiFi.encryptionType(i) != WIFI_AUTH_OPEN ? 1 : 0);
    j += "}";
  }
  WiFi.scanDelete();
  j += "]}";
  webServer.send(200, "application/json", j);
}

// Returns current scan results + state
static void webHandleBlecResults() {
  String out;
  out.reserve(1024);
  out = "{\"state\":\"";
  out += bleCentralStateName();
  out += "\",\"saved_mac\":\"";
  out += bleSavedMac;
  out += "\",\"results\":[";
  for (int i = 0; i < bleScanCount; i++) {
    if (i) out += ",";
    out += "{\"mac\":\"";  out += bleScanResults[i].mac; out += "\"";
    out += ",\"name\":\""; out += jsonEscape(bleScanResults[i].name); out += "\"";
    out += ",\"rssi\":"; out += bleScanResults[i].rssi;
    out += ",\"midi\":"; out += bleScanResults[i].isMidi ? "true" : "false";
    out += "}";
  }
  out += "]}";
  webServer.send(200, "application/json", out);
}

// Connect to MAC (defers to next loop iteration to keep this handler fast)
static void webHandleBlecConnect() {
  String mac = webServer.arg("mac");
  if (mac.length() == 0) {
    // Use saved MAC
    if (bleSavedMac.length() == 0) {
      webServer.send(400, "application/json", "{\"error\":\"no_mac\"}");
      return;
    }
    mac = bleSavedMac;
  }
  bleCentralRequestConnect(mac);
  String resp = "{\"status\":\"queued\",\"mac\":\""; resp += mac; resp += "\"}";
  webServer.send(200, "application/json", resp);
}

// Forget saved MAC
static void webHandleBlecForget() {
  bleCentralForget();
  webServer.send(200, "application/json", "{\"status\":\"ok\"}");
}

static void webHandleLog() {
  uint32_t since = 0;
  bool haveSince = webServer.hasArg("since");
  if (haveSince) {
    since = (uint32_t)strtoul(webServer.arg("since").c_str(), nullptr, 10);
  }
  uint32_t total = webLogHead;
  uint32_t bufStart = (total > WEB_LOG_SIZE) ? (total - WEB_LOG_SIZE) : 0;

  // Detect ring-buffer overrun: client's "since" pointer is older than the
  // oldest byte still in the buffer. In that case we send the FULL current
  // buffer plus an "overrun":true flag so the client can replace its
  // textarea instead of appending (which would mix old and new content).
  bool overrun = (haveSince && since < bufStart);
  uint32_t start = (haveSince && since >= bufStart && since <= total) ? since : bufStart;

  webServer.setContentLength(CONTENT_LENGTH_UNKNOWN);
  webServer.send(200, "application/json", "");

  WiFiClient client = webServer.client();
  char hdr[100];
  int hl = snprintf(hdr, sizeof(hdr),
                    "{\"seq\":%u,\"head\":%u,\"overrun\":%s,\"log\":\"",
                    (unsigned)webLogSeq, (unsigned)total,
                    overrun ? "true" : "false");
  webServer.sendContent(hdr, hl);

  // Stream the log body in 256-byte chunks. Every byte must be JSON-safe:
  // - " and \ get backslash-escaped
  // - common whitespace (\n \r \t \b \f) get short escapes
  // - other control bytes < 0x20 and DEL (0x7F) get \u00XX
  // - bytes >= 0x80 pass through (UTF-8 multi-byte sequences)
  // Without this, a stray byte from Serial.printf (e.g. ANSI escape \x1b)
  // produces invalid JSON and the whole log fetch fails.
  char chunk[280];
  size_t cn = 0;
  for (uint32_t i = start; i < total; i++) {
    if (!client.connected()) { webServer.sendContent(""); return; }
    unsigned char ch = (unsigned char)webLogBuf[i % WEB_LOG_SIZE];
    switch (ch) {
      case '"':  chunk[cn++] = '\\'; chunk[cn++] = '"';  break;
      case '\\': chunk[cn++] = '\\'; chunk[cn++] = '\\'; break;
      case '\n': chunk[cn++] = '\\'; chunk[cn++] = 'n';  break;
      case '\r': chunk[cn++] = '\\'; chunk[cn++] = 'r';  break;
      case '\t': chunk[cn++] = '\\'; chunk[cn++] = 't';  break;
      case '\b': chunk[cn++] = '\\'; chunk[cn++] = 'b';  break;
      case '\f': chunk[cn++] = '\\'; chunk[cn++] = 'f';  break;
      default:
        if (ch < 0x20 || ch == 0x7F) {
          // Emit as \u00XX
          int n = snprintf(chunk + cn, sizeof(chunk) - cn, "\\u%04X", ch);
          if (n > 0) cn += n;
        } else {
          chunk[cn++] = (char)ch;
        }
        break;
    }
    if (cn >= 250) {
      webServer.sendContent(chunk, cn);
      cn = 0;
      yield();
    }
  }
  if (cn > 0) webServer.sendContent(chunk, cn);
  webServer.sendContent("\"}", 2);
  webServer.sendContent("");  // terminate chunked
}

static void webHandleCmd() {
  // Body of POST request. WebServer.h stores plain-text POST body under the
  // pseudo-arg name "plain". As a fallback, the frontend can also pass the
  // command in a "cmd" query parameter or form arg, in case the body parser
  // didn't capture it (some Content-Type values bypass the body collector).
  String body = webServer.arg("plain");
  if (!body.length()) body = webServer.arg("cmd");
  if (!body.length()) {
    webServer.send(400, "text/plain", "Empty command (no 'plain' body or 'cmd' arg)");
    return;
  }
  // Snapshot log buffer head BEFORE dispatch. After processCommand returns,
  // anything written to dualPrint is visible as the new bytes between
  // headBefore and webLogHead. Stream those bytes back as the response.
  uint32_t headBefore = webLogHead;
  String cmd = body;
  processCommand(cmd);

  uint32_t headAfter = webLogHead;
  uint32_t bytesNew = headAfter - headBefore;

  webServer.setContentLength(CONTENT_LENGTH_UNKNOWN);
  webServer.send(200, "text/plain", "");

  if (bytesNew == 0) {
    webServer.sendContent("(no output)");
  } else {
    WiFiClient client = webServer.client();
    char chunk[260];
    size_t cn = 0;
    // If the command output was so large it wrapped past the buffer start,
    // clamp to what's still available
    uint32_t bufStart = (headAfter > WEB_LOG_SIZE) ? (headAfter - WEB_LOG_SIZE) : 0;
    uint32_t start = (headBefore < bufStart) ? bufStart : headBefore;
    for (uint32_t i = start; i < headAfter; i++) {
      if (!client.connected()) { webServer.sendContent(""); return; }
      unsigned char ch = (unsigned char)webLogBuf[i % WEB_LOG_SIZE];
      // Filter out non-printable bytes that confuse the browser. Allow
      // standard whitespace (LF, TAB) and printable ASCII (0x20..0x7E).
      // CR is collapsed (Windows newlines), other control bytes and any
      // byte >= 0x80 are dropped (they corrupt the visible monospace
      // output as garbled "???" glyphs).
      if (ch == '\r') continue;
      if (ch == '\n' || ch == '\t' || (ch >= 0x20 && ch <= 0x7E)) {
        chunk[cn++] = (char)ch;
      } else {
        // Replace with '?' instead of dropping, so the user sees there
        // was something and the column alignment is preserved.
        chunk[cn++] = '?';
      }
      if (cn >= 250) {
        webServer.sendContent(chunk, cn);
        cn = 0;
        yield();
      }
    }
    if (cn > 0) webServer.sendContent(chunk, cn);
  }
  webServer.sendContent("");  // terminate chunked
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------
// Handler registration moved to a separate function called once at boot.
// Repeatedly calling webServer.on() (e.g. on every WiFi reconnect) leaks
// memory because each .on() allocates a new RequestHandler entry that's
// never freed by webServer.stop(). Register once, then begin()/stop() the
// listener as needed.
static bool webHandlersRegistered = false;
static void webRegisterHandlers() {
  if (webHandlersRegistered) return;
  webHandlersRegistered = true;
  webServer.on("/",                 webHandleRoot);
  webServer.on("/api/state",        HTTP_GET,  webHandleState);
  webServer.on("/api/pattern_grid", HTTP_GET,  []() {
    webServer.send(200, "application/json", webPatternGridJson());
  });
  webServer.on("/api/play",         HTTP_POST, webHandlePlay);
  webServer.on("/api/step",         HTTP_POST, webHandleStep);
  webServer.on("/api/clear",        HTTP_POST, webHandleClear);
  webServer.on("/api/save",         HTTP_POST, webHandleSave);
  webServer.on("/api/seq/import",   HTTP_POST, webHandleSeqImport);
  webServer.on("/api/midi/import",  HTTP_POST, webHandleMidiTimelineImport);
  webServer.on("/api/midi/begin",   HTTP_POST, webHandleMidiBegin);
  webServer.on("/api/midi/chunk",   HTTP_POST, webHandleMidiChunk);
  webServer.on("/api/midi/end",     HTTP_POST, webHandleMidiEnd);
  webServer.on("/api/midi/info",    HTTP_GET,  webHandleMidiInfo);
  webServer.on("/api/seq/mode",     HTTP_POST, webHandleSeqMode);
  webServer.on("/api/pattern",      HTTP_POST, webHandlePattern);
  webServer.on("/api/bpm",          HTTP_POST, webHandleBpm);
  webServer.on("/api/track",        HTTP_POST, webHandleTrack);
  webServer.on("/api/song",         HTTP_POST, webHandleSong);
  webServer.on("/api/songmode",     HTTP_POST, webHandleSongMode);
  webServer.on("/api/panic",        HTTP_POST, webHandlePanic);
  webServer.on("/api/sysex/gm",     HTTP_POST, webHandleSysEx);
  webServer.on("/api/sysex/gm2",    HTTP_POST, webHandleSysEx);
  webServer.on("/api/sysex/gs",     HTTP_POST, webHandleSysEx);
  webServer.on("/api/sysex/xg",     HTTP_POST, webHandleSysEx);
  webServer.on("/api/sysex/mt32",   HTTP_POST, webHandleSysEx);
  webServer.on("/api/sysex/all",    HTTP_POST, webHandleSysEx);
  webServer.on("/api/sysinfo",      HTTP_GET,  webHandleSysinfo);
  webServer.on("/api/patches",      HTTP_GET,  webHandlePatches);
  webServer.on("/api/wifi/scan",    HTTP_GET,  webHandleWifiScan);
  webServer.on("/api/wifi/scan_results", HTTP_GET, webHandleWifiScanResults);
  webServer.on("/api/blec/scan",    HTTP_POST, webHandleBlecScan);
  webServer.on("/api/blec/results", HTTP_GET,  webHandleBlecResults);
  webServer.on("/api/blec/connect", HTTP_POST, webHandleBlecConnect);
  webServer.on("/api/blec/forget",  HTTP_POST, webHandleBlecForget);
  webServer.on("/api/log",          HTTP_GET,  webHandleLog);
  webServer.on("/api/cmd",          HTTP_POST, webHandleCmd);
}

void webStart() {
  if (webRunning) return;
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("webStart: WiFi not connected, ignoring");
    return;
  }
  webRegisterHandlers();
  webServer.begin();
  // Force "Connection: close" on every response so browsers don't try to
  // keep persistent HTTP/1.1 connections open. ESP32 WebServer can only
  // serve ONE client at a time; persistent connections hold the slot
  // even after a response is sent, blocking other requests.
  webServer.enableCORS(true);
  webRunning = true;
  Serial.print("Web UI running at http://");
  Serial.print(WiFi.localIP());
  Serial.println("/");
}

void webStop() {
  if (!webRunning) return;
  webServer.stop();
  webRunning = false;
  Serial.println("Web UI stopped");
}
void webLoop() {
  if (!webRunning) return;
  webServer.handleClient();
}

#endif
