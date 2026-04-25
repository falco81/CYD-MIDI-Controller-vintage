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

static const char WEB_INDEX[] PROGMEM = R"HTML(
<!doctype html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>CYD MIDI</title>
<style>
body{background:#1a1f2b;color:#eee;font-family:sans-serif;margin:0;padding:8px;font-size:14px}
h2{margin:8px 0;color:#3df}
.bar{display:flex;gap:6px;flex-wrap:wrap;margin-bottom:8px;align-items:center}
button{background:#2a3142;color:#eee;border:1px solid #4a5060;padding:6px 10px;border-radius:6px;cursor:pointer;font-size:13px}
button:hover{background:#3a4152}
button.on{background:#3df;color:#000}
button.danger{background:#c33;color:#fff}
button.warn{background:#ec3;color:#000}
.grid{display:grid;grid-template-columns:60px repeat(16,minmax(20px,1fr));gap:2px;margin-bottom:2px}
.cell{height:22px;background:#2a3142;border:1px solid #444;border-radius:3px;cursor:pointer}
.cell.on{background:#3df;border-color:#3df}
.cell.beat{border-left:2px solid #888}
.tname{font-size:11px;line-height:22px;padding:0 4px;background:#222;border-radius:3px;cursor:pointer}
.tname.muted{color:#666}
input[type=number]{width:60px;background:#2a3142;color:#eee;border:1px solid #555;border-radius:4px;padding:3px}
input[type=text]{background:#2a3142;color:#eee;border:1px solid #555;border-radius:4px;padding:3px}
select{background:#2a3142;color:#eee;border:1px solid #555;border-radius:4px;padding:3px}
.tab{display:inline-block;padding:6px 14px;background:#2a3142;border-radius:6px 6px 0 0;cursor:pointer;margin-right:2px}
.tab.active{background:#3df;color:#000}
.panel{background:#222837;border-radius:0 6px 6px 6px;padding:10px;margin-bottom:8px}
.pages{display:flex;gap:4px;margin-bottom:6px}
.pg{padding:4px 10px;background:#2a3142;border-radius:4px;cursor:pointer}
.pg.active{background:#3df;color:#000}
small{color:#888}
table{border-collapse:collapse}
th,td{padding:4px 6px;text-align:left}
th{color:#888;font-weight:normal;font-size:12px}
</style></head>
<body>
<h2>CYD MIDI Sequencer</h2>

<div class="bar">
  <button id="play">Play</button>
  <button onclick="post('/api/clear')" class="warn">Clear pattern</button>
  <button onclick="post('/api/save')">Save</button>
  BPM <input type="number" id="bpm" min="40" max="240" onchange="postVal('/api/bpm',this.value)">
  Pat <select id="pat" onchange="postVal('/api/pattern',this.value)">
    <option value="0">A</option><option value="1">B</option><option value="2">C</option><option value="3">D</option>
  </select>
  <button onclick="post('/api/panic')" class="danger">Panic</button>
</div>

<div class="bar">
  <span class="tab active" onclick="show(event,'seq')">Sequencer</span>
  <span class="tab" onclick="show(event,'trk')">Tracks</span>
  <span class="tab" onclick="show(event,'sng')">Song</span>
  <span class="tab" onclick="show(event,'mod')">Modules</span>
</div>

<div id="seq" class="panel">
  <div class="pages">
    <span class="pg active" data-pg="0">1-16</span>
    <span class="pg" data-pg="1">17-32</span>
    <span class="pg" data-pg="2">33-48</span>
    <span class="pg" data-pg="3">49-64</span>
  </div>
  <div id="grid"></div>
</div>

<div id="trk" class="panel" style="display:none"></div>

<div id="sng" class="panel" style="display:none">
  <div><label><input type="checkbox" id="songmode" onchange="postVal('/api/songmode',this.checked?1:0)"> Song mode</label></div>
  <div id="chain" style="margin-top:8px;display:flex;gap:4px;flex-wrap:wrap"></div>
  <small>Click slot to assign A/B/C/D, right-click to clear.</small>
</div>

<div id="mod" class="panel" style="display:none">
  <h3 style="margin:4px 0 8px">SysEx Resets</h3>
  <div class="bar">
    <button onclick="post('/api/sysex/gm')">GM On</button>
    <button onclick="post('/api/sysex/gm2')">GM2 On</button>
    <button onclick="post('/api/sysex/gs')">GS Reset (SC-55/SC-88)</button>
    <button onclick="post('/api/sysex/xg')">XG On (MU2000ex)</button>
    <button onclick="post('/api/sysex/mt32')">MT-32 Reset</button>
    <button onclick="post('/api/sysex/all')" class="warn">All Init</button>
  </div>
  <small>Sends one SysEx via BLE MIDI to WIDI Thru6 BT, which forwards to all DIN outputs.</small>
</div>

<script>
let curPage=0, curPat=0, state=null;

function post(u){fetch(u,{method:'POST'}).then(r=>r.json()).then(refresh)}
function postVal(u,v){fetch(u+'?v='+encodeURIComponent(v),{method:'POST'}).then(r=>r.json()).then(refresh)}

function show(ev,id){
  ['seq','trk','sng','mod'].forEach(x=>document.getElementById(x).style.display=x==id?'block':'none');
  document.querySelectorAll('.tab').forEach(t=>t.classList.remove('active'));
  ev.target.classList.add('active');
  if(id=='trk') renderTracks();
  if(id=='sng') renderSong();
}

function renderGrid(){
  if(!state)return;
  const g=document.getElementById('grid');
  let h='';
  for(let t=0;t<8;t++){
    const tr=state.tracks[t];
    const cls='tname'+(tr.muted?' muted':'');
    h+='<div class="'+cls+'" onclick="toggleMute('+t+')">'+(t+1)+' '+tr.name.trim()+'</div>';
    for(let s=0;s<16;s++){
      const real=curPage*16+s;
      const on=(state.patterns[curPat][t][real]&0x80)?'on':'';
      const beat=(s%4==0)?' beat':'';
      h+='<div class="cell '+on+beat+'" onclick="tog('+t+','+real+')"></div>';
    }
  }
  g.innerHTML=h;
}

function renderTracks(){
  if(!state)return;
  let h='<table style="width:100%;font-size:13px"><tr><th>Trk</th><th>Name</th><th>Ch</th><th>Note</th><th>Vel</th><th>Gate</th><th>BankMSB</th><th>BankLSB</th><th>PC</th><th>Mute</th></tr>';
  for(let i=0;i<8;i++){
    const tr=state.tracks[i];
    h+='<tr><td>'+(i+1)+'</td>';
    h+='<td><input value="'+tr.name.trim()+'" maxlength="8" onchange="setName('+i+',this.value)"></td>';
    h+='<td><input type="number" min="1" max="16" value="'+(tr.channel+1)+'" onchange="setTr('+i+',\'channel\',this.value-1)"></td>';
    h+='<td><input type="number" min="0" max="127" value="'+tr.baseNote+'" onchange="setTr('+i+',\'baseNote\',this.value)"></td>';
    h+='<td><input type="number" min="1" max="127" value="'+tr.velocity+'" onchange="setTr('+i+',\'velocity\',this.value)"></td>';
    h+='<td><input type="number" min="20" max="4000" step="20" value="'+tr.gateMs+'" onchange="setTr('+i+',\'gateMs\',this.value)"></td>';
    h+='<td><input type="number" min="-1" max="127" value="'+(tr.bankMSB==255?-1:tr.bankMSB)+'" onchange="setTr('+i+',\'bankMSB\',this.value)"></td>';
    h+='<td><input type="number" min="-1" max="127" value="'+(tr.bankLSB==255?-1:tr.bankLSB)+'" onchange="setTr('+i+',\'bankLSB\',this.value)"></td>';
    h+='<td><input type="number" min="-1" max="127" value="'+(tr.program==255?-1:tr.program)+'" onchange="setTr('+i+',\'program\',this.value)"></td>';
    h+='<td><input type="checkbox" '+(tr.muted?'checked':'')+' onchange="setTr('+i+',\'muted\',this.checked?1:0)"></td>';
    h+='</tr>';
  }
  h+='</table><p><small>BankMSB/LSB/PC = -1 means do not send (track plays notes without changing patch).</small></p>';
  document.getElementById('trk').innerHTML=h;
}

function renderSong(){
  if(!state)return;
  document.getElementById('songmode').checked=state.songMode;
  const c=document.getElementById('chain');
  let h='';
  for(let i=0;i<16;i++){
    const v=state.song[i];
    const lab=(v==255)?'-':String.fromCharCode(65+v);
    h+='<button onclick="songSet('+i+')" oncontextmenu="event.preventDefault();songClear('+i+')">'+(i+1)+': '+lab+'</button>';
  }
  c.innerHTML=h;
}

function tog(t,s){fetch('/api/step?p='+curPat+'&t='+t+'&s='+s,{method:'POST'}).then(r=>r.json()).then(refresh)}
function toggleMute(t){const cur=state.tracks[t].muted?0:1;setTr(t,'muted',cur)}
function setName(i,v){fetch('/api/track?i='+i+'&name='+encodeURIComponent(v),{method:'POST'}).then(r=>r.json()).then(refresh)}
function setTr(i,k,v){fetch('/api/track?i='+i+'&'+k+'='+v,{method:'POST'}).then(r=>r.json()).then(refresh)}
function songSet(i){const v=prompt('Pattern A,B,C,D:','A');if(!v)return;const idx='ABCD'.indexOf(v.toUpperCase());if(idx<0)return;fetch('/api/song?i='+i+'&v='+idx,{method:'POST'}).then(r=>r.json()).then(refresh)}
function songClear(i){fetch('/api/song?i='+i+'&v=-1',{method:'POST'}).then(r=>r.json()).then(refresh)}

document.querySelectorAll('.pg').forEach(b=>b.onclick=()=>{
  document.querySelectorAll('.pg').forEach(x=>x.classList.remove('active'));
  b.classList.add('active');
  curPage=parseInt(b.dataset.pg);
  renderGrid();
});

document.getElementById('play').onclick=()=>{post('/api/play')};

function refresh(s){
  if(s){state=s;curPat=s.editPattern;}
  document.getElementById('bpm').value=state.bpm;
  document.getElementById('pat').value=state.editPattern;
  document.getElementById('play').className=state.playing?'on':'';
  document.getElementById('play').textContent=state.playing?'Stop':'Play';
  renderGrid();
}

function poll(){fetch('/api/state').then(r=>r.json()).then(s=>{state=s;curPat=s.editPattern;refresh()})}
poll();
setInterval(poll, 1500);
</script>
</body></html>
)HTML";

// ---------------------------------------------------------------------------
// State JSON
// ---------------------------------------------------------------------------
static String webStateJson() {
  String s;
  s.reserve(8192);
  s += "{\"bpm\":";   s += bpm;
  s += ",\"playing\":"; s += sequencerPlaying ? "true" : "false";
  s += ",\"editPattern\":"; s += editPattern;
  s += ",\"songMode\":"; s += songMode ? "true" : "false";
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
  s += "],\"patterns\":[";
  for (int p = 0; p < SEQ_PATTERNS; p++) {
    if (p) s += ",";
    s += "[";
    for (int t = 0; t < SEQ_TRACKS; t++) {
      if (t) s += ",";
      s += "[";
      for (int st = 0; st < SEQ_STEPS; st++) {
        if (st) s += ",";
        s += (int)seqPatterns[p][t][st];
      }
      s += "]";
    }
    s += "]";
  }
  s += "],\"song\":[";
  for (int i = 0; i < 16; i++) {
    if (i) s += ",";
    s += (int)songChain[i];
  }
  s += "]}";
  return s;
}

// ---------------------------------------------------------------------------
// Handlers
// ---------------------------------------------------------------------------
static void webHandleRoot()  { webServer.send_P(200, "text/html", WEB_INDEX); }
static void webHandleState() { webServer.send(200, "application/json", webStateJson()); }

static void webHandlePlay() {
  sequencerPlaying = !sequencerPlaying;
  if (!sequencerPlaying) stopAllPlayingNotes();
  webServer.send(200, "application/json", webStateJson());
}

static void webHandleStep() {
  uint8_t p = webServer.arg("p").toInt();
  uint8_t t = webServer.arg("t").toInt();
  uint8_t s = webServer.arg("s").toInt();
  seqWebToggleStep(p, t, s);
  webServer.send(200, "application/json", webStateJson());
}

static void webHandleClear() {
  memset(seqPatterns[editPattern], 0, sizeof(seqPatterns[editPattern]));
  webServer.send(200, "application/json", webStateJson());
}

static void webHandleSave() {
  seqSaveToNVS();
  webServer.send(200, "application/json", webStateJson());
}

static void webHandlePattern() {
  int v = webServer.arg("v").toInt();
  if (v >= 0 && v < SEQ_PATTERNS) editPattern = v;
  webServer.send(200, "application/json", webStateJson());
}

static void webHandleBpm() {
  int v = webServer.arg("v").toInt();
  if (v >= 40 && v <= 240) {
    bpm = v;
    recalcStepInterval();
  }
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
  webServer.send(200, "application/json", webStateJson());
}

static void webHandleSongMode() {
  songMode = webServer.arg("v").toInt() != 0;
  webServer.send(200, "application/json", webStateJson());
}

static void webHandlePanic() {
  sequencerPlaying = false;
  stopAllPlayingNotes();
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
// Lifecycle
// ---------------------------------------------------------------------------
void webStart() {
  if (webRunning) return;
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("webStart: WiFi not connected, ignoring");
    return;
  }
  webServer.on("/",                 webHandleRoot);
  webServer.on("/api/state",        HTTP_GET,  webHandleState);
  webServer.on("/api/play",         HTTP_POST, webHandlePlay);
  webServer.on("/api/step",         HTTP_POST, webHandleStep);
  webServer.on("/api/clear",        HTTP_POST, webHandleClear);
  webServer.on("/api/save",         HTTP_POST, webHandleSave);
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
  webServer.begin();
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
  if (webRunning) webServer.handleClient();
}

#endif
