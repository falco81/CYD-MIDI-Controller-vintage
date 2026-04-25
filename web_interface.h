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
  <span class="tab" onclick="show(event,'sts')">Status</span>
  <span class="tab" onclick="show(event,'log')">Log</span>
  <span class="tab" onclick="show(event,'con')">Console</span>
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

<div id="sts" class="panel" style="display:none">
  <h3 style="margin:4px 0 8px">System Status</h3>
  <div id="stsBody">Loading...</div>
  <button onclick="refreshSysinfo()">Refresh</button>
</div>

<div id="log" class="panel" style="display:none">
  <h3 style="margin:4px 0 8px">Live Log</h3>
  <div class="bar">
    <button onclick="clearLog()">Clear view</button>
    <label><input type="checkbox" id="autoscroll" checked> Auto-scroll</label>
    <label><input type="checkbox" id="livelog" checked> Live polling</label>
  </div>
  <pre id="logBody" style="background:#000;color:#9fa;padding:8px;border-radius:4px;height:340px;overflow:auto;font-size:11px;font-family:Consolas,monospace;white-space:pre-wrap;margin:0"></pre>
</div>

<div id="con" class="panel" style="display:none">
  <h3 style="margin:4px 0 8px">Serial Console</h3>
  <small>Send commands to the firmware as if you were typing on the USB serial monitor. Type <code>help</code> for the full list.</small>
  <div class="bar" style="margin-top:8px">
    <input id="cmdInput" type="text" style="flex:1;min-width:200px" placeholder="help" onkeypress="if(event.key=='Enter')sendCmd()">
    <button onclick="sendCmd()" class="on">Send</button>
  </div>
  <div class="bar" style="margin-top:6px;flex-wrap:wrap">
    <small>Info:</small>
    <button onclick="quickCmd('help')">help</button>
    <button onclick="quickCmd('status')">status</button>
    <button onclick="quickCmd('show config')">show config</button>
    <button onclick="quickCmd('show tracks')">show tracks</button>
    <button onclick="quickCmd('show pattern A')">show pattern A</button>
    <button onclick="quickCmd('show song')">show song</button>
    <button onclick="quickCmd('heap')">heap</button>
  </div>
  <div class="bar" style="margin-top:4px;flex-wrap:wrap">
    <small>Transport:</small>
    <button onclick="quickCmd('play')">play</button>
    <button onclick="quickCmd('stop')">stop</button>
    <button onclick="quickCmd('save')">save</button>
    <button onclick="quickCmd('panic')" class="danger">panic</button>
  </div>
  <div class="bar" style="margin-top:4px;flex-wrap:wrap">
    <small>SysEx:</small>
    <button onclick="quickCmd('sysex gm')">GM</button>
    <button onclick="quickCmd('sysex gs')">GS</button>
    <button onclick="quickCmd('sysex xg')">XG</button>
    <button onclick="quickCmd('sysex mt32')">MT-32</button>
    <button onclick="quickCmd('sysex all')" class="warn">All Init</button>
  </div>
  <div class="bar" style="margin-top:4px;flex-wrap:wrap">
    <small>Templates:</small>
    <button onclick="fillCmd('set bpm 120')">set bpm</button>
    <button onclick="fillCmd('set swing 10')">set swing</button>
    <button onclick="fillCmd('set clock on')">set clock</button>
    <button onclick="fillCmd('set track 1 name BASS')">set track name</button>
    <button onclick="fillCmd('set track 1 channel 2')">set track ch</button>
    <button onclick="fillCmd('set track 1 program 0')">set track program</button>
    <button onclick="fillCmd('step A 1 1 on 100')">step on</button>
    <button onclick="fillCmd('pattern clear A')">pattern clear</button>
    <button onclick="fillCmd('song set 1 A')">song set</button>
  </div>
  <div class="bar" style="margin-top:4px;flex-wrap:wrap">
    <small>WiFi:</small>
    <button onclick="quickCmd('wifi status')">wifi status</button>
    <button onclick="quickCmd('wifi scan')">wifi scan</button>
    <button onclick="quickCmd('wifi connect')">wifi connect</button>
    <button onclick="quickCmd('wifi disconnect')">wifi disconnect</button>
    <button onclick="fillCmd('set wifi-ssid MyNetwork')">set ssid</button>
    <button onclick="fillCmd('set wifi-pass myPassword')">set pass</button>
    <button onclick="quickCmd('set wifi-save')">save+connect</button>
  </div>
  <div class="bar" style="margin-top:4px;flex-wrap:wrap">
    <small>BLE:</small>
    <button onclick="quickCmd('ble status')">ble status</button>
    <button onclick="quickCmd('ble adv on')">adv on</button>
    <button onclick="quickCmd('ble adv off')">adv off</button>
    <button onclick="quickCmd('ble disconnect')">disconnect</button>
    <button onclick="quickCmd('ble unbond')" class="warn">unbond</button>
    <button onclick="quickCmd('ble restart')">restart</button>
    <button onclick="fillCmd('set ble-name CYD MIDI')">set ble-name</button>
    <button onclick="fillCmd('set ble-tx 9')">set ble-tx</button>
  </div>
  <div class="bar" style="margin-top:4px;flex-wrap:wrap">
    <small>BLE central:</small>
    <button onclick="quickCmd('ble central status')">central status</button>
    <button onclick="quickCmd('ble scan')">scan</button>
    <button onclick="quickCmd('ble connect')">connect</button>
    <button onclick="quickCmd('set ble-mode peripheral')">mode: peripheral</button>
    <button onclick="quickCmd('set ble-mode central')">mode: central</button>
    <button onclick="quickCmd('set ble-mode both')">mode: both</button>
    <button onclick="fillCmd('set ble-target WIDI Thru6 BT')">set target</button>
  </div>
  <div class="bar" style="margin-top:4px;flex-wrap:wrap">
    <small>Modules:</small>
    <button onclick="quickCmd('modules')">modules</button>
    <button onclick="quickCmd('patches list mt32')">list MT-32</button>
    <button onclick="quickCmd('patches list sc55')">list SC-55</button>
    <button onclick="quickCmd('patches list sc88')">list SC-88</button>
    <button onclick="quickCmd('patches list mu2000')">list MU2000</button>
    <button onclick="fillCmd('patch sc55 1 ch 1')">patch ch</button>
    <button onclick="fillCmd('patch sc55 1 track 1')">patch track</button>
  </div>
  <div class="bar" style="margin-top:4px;flex-wrap:wrap">
    <small>System:</small>
    <button onclick="quickCmd('clear seq')" class="warn">clear seq</button>
    <button onclick="quickCmd('clear wifi')" class="warn">clear wifi</button>
    <button onclick="quickCmd('clear ble')" class="warn">clear ble</button>
    <button onclick="quickCmd('clear config')" class="danger">factory reset</button>
    <button onclick="quickCmd('reboot')" class="danger">reboot</button>
  </div>
  <div class="bar" style="margin-top:4px;flex-wrap:wrap">
    <small>Touch screen:</small>
    <button onclick="quickCmd('mode menu')">menu</button>
    <button onclick="quickCmd('mode seq')">SEQ</button>
    <button onclick="quickCmd('mode mods')">MODS</button>
    <button onclick="quickCmd('mode wifi')">WIFI</button>
    <button onclick="quickCmd('mode keys')">KEYS</button>
    <button onclick="quickCmd('mode arp')">ARP</button>
    <button onclick="quickCmd('mode chord')">CHORD</button>
    <button onclick="quickCmd('mode grid')">GRID</button>
    <button onclick="quickCmd('mode xy')">XY</button>
    <button onclick="quickCmd('mode lfo')">LFO</button>
  </div>
  <div class="bar" style="margin-top:4px;flex-wrap:wrap">
    <small>Display:</small>
    <button onclick="quickCmd('set display on')">display ON</button>
    <button onclick="quickCmd('set display off')" class="warn">display OFF (headless)</button>
  </div>
  <pre id="conOut" style="background:#000;color:#9fa;padding:8px;border-radius:4px;height:280px;overflow:auto;font-size:11px;font-family:Consolas,monospace;white-space:pre-wrap;margin-top:8px"></pre>
</div>

<script>
let curPage=0, curPat=0, state=null;

function post(u){fetch(u,{method:'POST'}).then(r=>r.json()).then(refresh)}
function postVal(u,v){fetch(u+'?v='+encodeURIComponent(v),{method:'POST'}).then(r=>r.json()).then(refresh)}

function show(ev,id){
  ['seq','trk','sng','mod','sts','log','con'].forEach(x=>document.getElementById(x).style.display=x==id?'block':'none');
  document.querySelectorAll('.tab').forEach(t=>t.classList.remove('active'));
  ev.target.classList.add('active');
  if(id=='trk') renderTracks();
  if(id=='sng') renderSong();
  if(id=='sts') refreshSysinfo();
  if(id=='log') startLogPolling();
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
      const on=(state.pattern[t][real]&0x80)?'on':'';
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

// ===== Sysinfo / Status tab =====
function refreshSysinfo(){
  fetch('/api/sysinfo').then(r=>r.json()).then(s=>{
    let h='<table style="width:100%;font-size:13px">';
    h+='<tr><th colspan=2>BLE MIDI</th></tr>';
    h+='<tr><td>Device name</td><td>'+s.ble_name+'</td></tr>';
    h+='<tr><td>TX power</td><td>'+s.ble_tx_power+' dBm</td></tr>';
    h+='<tr><td>Mode</td><td>'+s.ble_mode+'</td></tr>';
    h+='<tr><td>Advertising</td><td>'+(s.ble_advertising?'<span style="color:#3df">ON</span>':'OFF')+'</td></tr>';
    h+='<tr><td>Peripheral state</td><td>'+(s.ble_connected?'<span style="color:#3df">CONNECTED</span> ('+s.ble_peer+')':'<span style="color:#888">advertising</span>')+'</td></tr>';
    h+='<tr><td>Central state</td><td>'+s.ble_central_state+(s.ble_target?' (target: '+s.ble_target+')':'')+'</td></tr>';
    h+='<tr><td>BLE MTU</td><td>'+s.ble_mtu+' B (SysEx payload '+s.ble_payload+' B/packet)</td></tr>';
    h+='<tr><th colspan=2>WiFi</th></tr>';
    if(s.wifi_connected){
      h+='<tr><td>SSID</td><td>'+s.wifi_ssid+'</td></tr>';
      h+='<tr><td>BSSID</td><td>'+s.wifi_bssid+'</td></tr>';
      h+='<tr><td>IP / Gateway</td><td>'+s.wifi_ip+' / '+s.wifi_gw+'</td></tr>';
      h+='<tr><td>Channel / RSSI</td><td>Ch '+s.wifi_channel+' / '+s.wifi_rssi+' dBm ('+s.wifi_quality+')</td></tr>';
    } else {
      h+='<tr><td colspan=2>Not connected</td></tr>';
    }
    h+='<tr><th colspan=2>Sequencer</th></tr>';
    h+='<tr><td>Playing</td><td>'+(s.seq_playing?'<span style="color:#3df">YES</span>':'NO')+'</td></tr>';
    h+='<tr><td>BPM / Swing</td><td>'+s.bpm+' / '+s.swing+'%</td></tr>';
    h+='<tr><td>Active pattern</td><td>'+String.fromCharCode(65+s.active_pattern)+' (edit: '+String.fromCharCode(65+s.edit_pattern)+')</td></tr>';
    h+='<tr><td>Song mode</td><td>'+(s.song_mode?'ON':'OFF')+' (length '+s.song_len+')</td></tr>';
    h+='<tr><td>Pattern usage</td><td>';
    for(let p=0;p<4;p++) h+=String.fromCharCode(65+p)+': '+s.pattern_steps[p]+'  ';
    h+='</td></tr>';
    h+='<tr><th colspan=2>System</th></tr>';
    h+='<tr><td>Free heap</td><td>'+s.free_heap.toLocaleString()+' B (min: '+s.min_free_heap.toLocaleString()+' B)</td></tr>';
    h+='<tr><td>Largest block</td><td>'+s.max_alloc_heap.toLocaleString()+' B</td></tr>';
    h+='<tr><td>Uptime</td><td>'+s.uptime_s+' s</td></tr>';
    h+='<tr><td>CPU / Flash</td><td>'+s.cpu_mhz+' MHz / '+s.flash_mb+' MB</td></tr>';
    h+='<tr><td>SDK</td><td>'+s.sdk+'</td></tr>';
    h+='<tr><td>Reset reason</td><td>'+s.reset_reason+'</td></tr>';
    h+='<tr><td>Touchscreen</td><td>'+(s.display_on?'<span style="color:#3df">ON</span>':'<span style="color:#888">OFF (headless)</span>')+'</td></tr>';
    h+='</table>';
    document.getElementById('stsBody').innerHTML=h;
  });
}

// ===== Log tab =====
let logSeq=0;
let logHead=0;
let logTimer=null;
function startLogPolling(){
  if(logTimer) return;
  pollLog();
  logTimer=setInterval(()=>{
    if(document.getElementById('livelog').checked && document.getElementById('log').style.display!='none') pollLog();
  },1000);
}
function pollLog(){
  fetch('/api/log?since='+logHead).then(r=>r.json()).then(d=>{
    if(d.seq!==logSeq || d.head>logHead){
      const pre=document.getElementById('logBody');
      // Append (server only sent new content since logHead)
      if(logHead===0){ pre.textContent=d.log; }
      else            { pre.textContent+=d.log; }
      logSeq=d.seq;
      logHead=d.head;
      if(document.getElementById('autoscroll').checked) pre.scrollTop=pre.scrollHeight;
    }
  }).catch(()=>{});
}
function clearLog(){document.getElementById('logBody').textContent='';logSeq=0;logHead=0}

// ===== Console tab =====
function sendCmd(){
  const inp=document.getElementById('cmdInput');
  const cmd=inp.value.trim();
  if(!cmd) return;
  const out=document.getElementById('conOut');
  out.textContent += '> '+cmd+'\n';
  fetch('/api/cmd',{method:'POST',headers:{'Content-Type':'text/plain'},body:cmd})
    .then(r=>r.text()).then(t=>{
      out.textContent += t + '\n';
      out.scrollTop=out.scrollHeight;
    });
  inp.value='';
}
function quickCmd(c){document.getElementById('cmdInput').value=c;sendCmd()}
function fillCmd(c){const i=document.getElementById('cmdInput');i.value=c;i.focus();i.setSelectionRange(c.length,c.length)}

// Explicitly export to window so inline onclick="..." attributes find them
// (older Safari/some browsers don't promote function declarations inside
// non-module scripts when the script is delivered with weird headers).
window.show=show; window.post=post; window.postVal=postVal;
window.tog=tog; window.toggleMute=toggleMute; window.setTr=setTr; window.setName=setName;
window.songSet=songSet; window.songClear=songClear;
window.refreshSysinfo=refreshSysinfo;
window.clearLog=clearLog;
window.sendCmd=sendCmd; window.quickCmd=quickCmd; window.fillCmd=fillCmd;
</script>
</body></html>
)HTML";

// ---------------------------------------------------------------------------
// State JSON
// ---------------------------------------------------------------------------
// Note: 'patterns' contains ONLY the currently edited pattern (under
// editPattern index). Sending all 4 patterns every 1.5s polled by the web UI
// generated ~10 KB of JSON which fragmented heap badly over time. The web UI
// only displays one pattern at a time anyway; switching pattern triggers a
// fresh poll which fetches the new one.
static String webStateJson() {
  String s;
  s.reserve(2048);   // single pattern fits in ~2 KB
  s += "{\"bpm\":";   s += bpm;
  s += ",\"playing\":"; s += sequencerPlaying ? "true" : "false";
  s += ",\"editPattern\":"; s += editPattern;
  s += ",\"activePattern\":"; s += activePattern;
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
  // Send only the currently edited pattern grid (not all 4)
  s += "],\"pattern\":[";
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
static void webHandleRoot() {
  // Chunked transfer to avoid Content-Length mismatch on large PROGMEM strings
  // (ESP32 core 3.3.x has issues with send_P on >16 KB payloads).
  const size_t total = strlen_P(WEB_INDEX);
  const size_t CHUNK = 512;
  webServer.setContentLength(total);
  webServer.send(200, "text/html", "");
  // Heap-allocate buffer (avoid 1KB+ on stack which can cause overflow in
  // request handlers). 512 byte chunks are still efficient over WiFi.
  char* buf = (char*)malloc(CHUNK + 1);
  if (!buf) {
    // Out of memory - close stream
    webServer.sendContent("");
    return;
  }
  for (size_t off = 0; off < total; off += CHUNK) {
    size_t n = total - off;
    if (n > CHUNK) n = CHUNK;
    memcpy_P(buf, WEB_INDEX + off, n);
    buf[n] = 0;
    webServer.sendContent(buf, n);
  }
  free(buf);
  webServer.sendContent("");  // terminate
}
static void webHandleState() { webServer.send(200, "application/json", webStateJson()); }

static void webHandlePlay() {
  sequencerPlaying = !sequencerPlaying;
  if (!sequencerPlaying) stopAllPlayingNotes();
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
  seqSaveToNVS();
  webServer.send(200, "application/json", webStateJson());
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

static String jsonEscape(const String& s) {
  String out; out.reserve(s.length() + 8);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if      (c == '"')  out += "\\\"";
    else if (c == '\\') out += "\\\\";
    else if (c == '\n') out += "\\n";
    else if (c == '\r') {}
    else                out += c;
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

static void webHandleLog() {
  // Incremental log fetch: client sends ?since=<lastByteOffset> and gets
  // only new bytes since that point. Falls back to full dump when ?since
  // missing or out-of-range. This avoids transferring the entire 16 KB
  // ring buffer every second when the Log tab is open, which fragmented
  // heap and made the web UI feel laggy.
  uint32_t since = 0;
  bool haveSince = webServer.hasArg("since");
  if (haveSince) {
    since = (uint32_t)strtoul(webServer.arg("since").c_str(), nullptr, 10);
  }
  uint32_t total = webLogHead;
  uint32_t bufStart = (total > WEB_LOG_SIZE) ? (total - WEB_LOG_SIZE) : 0;

  // If client asked for stale offset, restart from beginning of ring
  uint32_t start = (haveSince && since >= bufStart && since <= total) ? since : bufStart;

  String resp;
  size_t bytesNew = total - start;
  resp.reserve(bytesNew + 96);
  resp += "{\"seq\":";   resp += webLogSeq;
  resp += ",\"head\":";  resp += total;
  resp += ",\"log\":\"";
  for (uint32_t i = start; i < total; i++) {
    char ch = webLogBuf[i % WEB_LOG_SIZE];
    if      (ch == '"')  resp += "\\\"";
    else if (ch == '\\') resp += "\\\\";
    else if (ch == '\n') resp += "\\n";
    else if (ch == '\r') {}
    else                  resp += ch;
  }
  resp += "\"}";
  webServer.send(200, "application/json", resp);
}

static void webHandleCmd() {
  String body = webServer.arg("plain");
  if (!body.length()) {
    webServer.send(400, "text/plain", "Empty command");
    return;
  }
  // Capture log seq before, dispatch, then return everything new
  uint32_t seqBefore = webLogSeq;
  String cmd = body;
  processCommand(cmd);

  // Build response with all log lines added by this command
  String out;
  out.reserve(2048);
  uint32_t total = webLogHead;
  uint32_t start = (total > WEB_LOG_SIZE) ? (total - WEB_LOG_SIZE) : 0;
  // Walk through buffer, count lines, only include lines from after seqBefore
  // Simplest approach: re-emit the last N lines where N = webLogSeq - seqBefore
  uint32_t newLines = webLogSeq - seqBefore;
  if (newLines == 0) {
    out = "(no output)";
  } else {
    // Walk backwards to find that many newlines
    uint32_t found = 0;
    uint32_t pos = total;
    while (pos > start && found <= newLines) {
      pos--;
      if (webLogBuf[pos % WEB_LOG_SIZE] == '\n') found++;
      if (found > newLines) { pos++; break; }
    }
    for (uint32_t i = pos; i < total; i++) {
      char ch = webLogBuf[i % WEB_LOG_SIZE];
      if (ch != '\r') out += ch;
    }
    // Trim trailing newline
    while (out.length() && (out[out.length()-1] == '\n')) out.remove(out.length()-1);
  }
  webServer.send(200, "text/plain", out);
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
  webServer.on("/api/sysinfo",      HTTP_GET,  webHandleSysinfo);
  webServer.on("/api/log",          HTTP_GET,  webHandleLog);
  webServer.on("/api/cmd",          HTTP_POST, webHandleCmd);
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
