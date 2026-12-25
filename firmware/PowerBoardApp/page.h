// PowerBoardApp - the web page (one file, no outside resources: it works
// on the board's own access point without internet). It uses only the
// JSON API, like a phone app would.
#pragma once
#include <Arduino.h>

static const char PAGE[] PROGMEM = R"HTML(<!DOCTYPE html>
<html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Power board</title>
<style>
body{font-family:system-ui,Arial,sans-serif;margin:16px;max-width:980px;
 color:#222}
h1{font-size:20px;margin:0 0 4px}h2{font-size:16px;margin:18px 0 6px}
table{border-collapse:collapse;width:100%}
td,th{border-bottom:1px solid #ddd;padding:4px 6px;text-align:left;
 font-size:14px;vertical-align:top}
button{padding:5px 10px;margin:2px;font-size:14px}
input,select{font-size:14px}input[type=number]{width:6em}
.dot{display:inline-block;width:12px;height:12px;border-radius:6px;
 border:1px solid #999;vertical-align:middle}
pre{background:#f4f4f4;padding:8px;font-size:12px;max-height:260px;
 overflow:auto}
.on{background:#bfe8bf}.muted{color:#777;font-size:13px}
.ok{color:#070;font-weight:600}.warn{color:#b60;font-weight:600}
.fail,.short{color:#c00;font-weight:600}
#msg{background:#ffe9a8;padding:8px;font-weight:600;display:none}
.blink{animation:b .5s steps(1) infinite}@keyframes b{50%{opacity:0}}
.stop{background:#c00;color:#fff;font-weight:600}
button{white-space:nowrap}
.grp{display:inline-block;white-space:nowrap;margin-right:14px}
textarea{width:100%;box-sizing:border-box;font:13px/1.4 monospace}
.cmd{font-family:monospace;white-space:nowrap}
.hold{touch-action:none;user-select:none;-webkit-user-select:none}
.set,.acts{white-space:nowrap}.set .muted{white-space:normal}
body.wait>*:not(h1):not(#btBar):not(#msg):not(script){display:none}
@media (max-width:600px){body{margin:8px}td,th{padding:4px 3px}
 input[type=number]{width:4.5em}.set input{width:3em}}
</style></head><body>
<h1>Power board <span class="muted" id="ver"></span></h1>
<div class="muted" id="net"></div>
<div id="btBar" style="display:none"><button id="btBtn"
 onclick="btConnect()">Connect by Bluetooth</button>
 <span class="muted" id="btNote"></span></div>
<div id="msg"></div>

<h2>Health <span class="dot" id="hdot"></span> <span id="hlevel"></span></h2>
<table id="faults"></table>
<button onclick="cmd('faults/clear')">Clear faults</button>
<button onclick="cmd('alloff')">All off</button>
<button class="stop" onclick="cmd('estop')">Emergency stop</button>

<h2>Outputs</h2>
<div><span class="grp">Fans (12 V)
 <button onclick="cmd('outputs',{group:'fans',on:true})">All on</button>
 <button onclick="cmd('outputs',{group:'fans',on:false})">All off</button></span>
 <span class="grp">Motors (36 V)
 <button onclick="cmd('outputs',{group:'motors',on:true})">All on</button>
 <button onclick="cmd('outputs',{group:'motors',on:false})">All off</button></span>
</div>
<table id="outs"></table>
<div class="muted">Outputs turn on one at a time, 0.25 s apart. The motors
 need the 12 V rail too: their driver gets its data through the fan
 driver.</div>

<h2>Rails</h2>
<table>
<tr><th>Rail</th><th>Voltage</th><th>Current</th>
 <th>Setting</th></tr>
<tr id="r5v"><td class="set">5 V <button id="b5v" onclick="rail('5v')"></button>
 <div class="muted">eyes, status LED, J204</div></td>
 <td id="v5v"></td><td id="i5v"></td><td></td></tr>
<tr id="r12v"><td class="set">12 V <button id="b12v" onclick="rail('12v')"></button>
 <div class="muted">fans J501-J504</div></td>
 <td id="v12v"></td><td id="i12v"></td>
 <td class="set"><input type="number" id="set12" min="6" max="12"
 step="0.1"> V <button onclick="setV('12v')">Set</button></td></tr>
<tr id="r36v"><td class="set">36 V <button id="b36v" onclick="rail('36v')"></button>
 <div class="muted">motors J505-J508</div></td>
 <td id="v36v"></td><td id="i36v"></td>
 <td class="set"><input type="number" id="set36" min="0" max="36"
 step="1"> V <button onclick="setV('36v')">Set</button></td></tr>
</table>
<div class="muted">36 V setting: 0 = the resistor setting (36 V). It can't
 go below the USB-C voltage. Its current is measured where it comes in
 from USB-C: the motors' current × 36 V ÷ the USB-C voltage, plus losses. The 12 V setting is also the fans' speed: an
 expression can change it until the next restart.</div>

<h2>Temperature</h2><div id="temp"></div>

<h2>Eyes</h2>
<div><label><input type="checkbox" id="eyeOn"
 onchange="eyesNow({on:this.checked})"> On</label>
 &nbsp; Brightness <input type="range" id="eyeBr" min="0" max="100"
 oninput="eyesLater({brightness:+this.value})"> <span id="eyeBrV"></span> %
</div>
<div id="eyeCols"></div>
<div>Effect <select id="eyeFx" onchange="eyesNow({effect:this.value})"></select>
 &nbsp; Speed <input type="range" id="eyeSp" min="1" max="100"
 oninput="eyesLater({speed:+this.value})"> <span id="eyeSpV"></span></div>
<div><button onclick="eyesRandom('same')">Random colour</button>
 <button onclick="eyesRandom('each')">Random colour for each eye</button></div>
<div class="muted" id="eyeExpr"></div>
<div class="muted" id="eyeAmb"></div>
<div class="muted">The eyes are pixels <span id="eyePix"></span> of the LED
 chain (D201 on the board is pixel 0). Change them under Settings.</div>

<h2>Expressions</h2>
<table id="xps"></table>
<div>Buttons on J205: <span id="btns"></span></div>
<button onclick="xEdit(0)">New expression</button>
<button onclick="cmd('scripts/stop',{})">Stop all</button>
<div class="muted">An expression is a short script: motors, fans and eyes,
 started by a button on J205. Hold Run as you would hold the button. An
 expression stops on a fault, All off or Emergency stop, and switches off
 what it switched on.</div>
<div class="muted" id="xNote"></div>
<div id="xed" style="display:none">
<p><b id="xedT"></b></p>
<table>
<tr><td>Name</td><td><input type="text" id="xName" maxlength="19"></td></tr>
<tr><td>Started by</td><td><select id="xBtn"></select></td></tr>
<tr><td>Start from an example</td><td><select id="xTpl"
 onchange="xTemplate(this.value)"></select></td></tr>
</table>
<textarea id="xText" rows="12" spellcheck="false" autocapitalize="off"
 autocomplete="off"></textarea>
<button onclick="xSave()">Save expression</button>
<button onclick="xCheck()">Check</button>
<button id="xDel" onclick="xDelete()">Delete</button>
<button onclick="xClose()">Close</button>
<table>
<tr><th>Command</th><th>What it does</th></tr>
<tr><td class="cmd">on Motor 1, Motor 2</td><td>Switch outputs on: their
 name, 1-8, J501-J508, fans, motors or all. Also "start".</td></tr>
<tr><td class="cmd">off Motor 1</td><td>Switch outputs off. Also
 "release".</td></tr>
<tr><td class="cmd">toggle Fans 1</td><td>On if it is off, off if it is
 on.</td></tr>
<tr><td class="cmd">wait 500ms</td><td>Wait: 500, 500ms, 1.5s or 2min. Also
 "delay".</td></tr>
<tr><td class="cmd">hold</td><td>Wait while the button stays pressed, 60 s
 at most: "hold 10s" or "hold forever" to change that.</td></tr>
<tr><td class="cmd">wait press</td><td>Wait for the next press of the
 button (60 s at most).</td></tr>
<tr><td class="cmd">eyes throb red fast</td><td>Eyes: steady, throb, blink,
 rainbow, flicker, fire, off or normal. Then a colour (red, #ff8000, random,
 random each), a second colour for throb and blink, a brightness (50%), a
 speed (slow, fast, speed 1-100 or 2s) and "fade 300ms".</td></tr>
<tr><td class="cmd">fan speed 75%</td><td>All fan groups: 50-100 % (6-12 V).
 Also "fan speed up", "down" and "cycle 60% 80% 100%".</td></tr>
<tr><td class="cmd">repeat 3 ... next</td><td>Repeat: 3 times, forever or
 while held. The lines between run again.</td></tr>
<tr><td class="cmd">end</td><td>The end (not needed).</td></tr>
<tr><td class="cmd"># note</td><td>A comment.</td></tr>
</table>
</div>

<h2>Case blower</h2><div id="blower"></div>

<h2>USB-C power (PD)</h2><table id="pd"></table>
<div>Ask for <select id="pdv"></select>
 <label><input type="checkbox" id="pdsave"> keep after restart</label>
 <button onclick="pdReq()">Request</button>
 <div class="muted">Every output goes off for a few seconds while the
 charger changes voltage.</div></div>

<h2>Settings</h2>
<table id="cfg"></table>
<button onclick="saveCfg()">Save settings</button>
<button onclick="loadCfg()">Undo changes</button>

<h2>Wi-Fi</h2>
<table>
<tr><td>Access point name</td><td><input type="text" id="apSsid"
 maxlength="32"> <span class="muted">empty = default name</span></td></tr>
<tr><td>Access point password</td><td><input type="password" id="apPass"
 maxlength="63" placeholder="unchanged"> <span class="muted">8-63
 characters</span></td></tr>
<tr><td>Also join network</td><td><input type="text" id="staSsid"
 maxlength="32"> <span class="muted">empty = access point only</span>
 </td></tr>
<tr><td>Its password</td><td><input type="password" id="staPass"
 maxlength="63" placeholder="unchanged"></td></tr>
<tr><td>Update password</td><td><input type="password" id="otaPass"
 maxlength="32" placeholder="unchanged"> <span class="muted">for
 firmware updates</span></td></tr>
</table>
<button onclick="saveWifi()">Save Wi-Fi</button>
<span class="muted">Wi-Fi restarts: connect to the new name.</span>

<h2>Bluetooth</h2>
<table>
<tr><td>Bluetooth</td><td><label><input type="checkbox" id="bleOn">
 on</label></td></tr>
<tr><td>Pairing passkey</td><td><input type="text" id="blePk"
 inputmode="numeric" maxlength="6" placeholder="unchanged"> <span
 class="muted" id="blePkNote">6 digits</span></td></tr>
</table>
<button onclick="saveBle()">Save Bluetooth</button>
<button onclick="if(confirm('Forget every paired phone? Each one pairs again with the passkey.'))cmd('ble/forget')">Forget
 paired phones</button>
<div class="muted" id="bleHelp">This page also works over Bluetooth,
 without the board's Wi-Fi: <a href="/" download="PowerBoard.html">save
 this page</a>, then open the copy from an https site or as a file in
 Chrome (Android, computers) or Bluefy (iPhone). A phone pairs once with
 the passkey. Firmware uploads need Wi-Fi.</div>

<h2 id="firmware">Firmware</h2>
<table id="fw"></table>
<div><input type="file" id="fwfile" accept=".bin">
 Update password <input type="password" id="fwpass">
 <button onclick="upload()">Upload</button> <span id="fwprog"></span></div>
<div><button onclick="fwCmd('firmware/confirm')">Confirm running
 firmware</button>
 <button onclick="if(confirm('Start the backup firmware?'))fwCmd('firmware/backup')">Start
 backup firmware</button>
 <button onclick="if(confirm('Restart the board?'))cmd('reboot')">Restart</button></div>
<div class="muted">An upload goes into the backup slot. The board restarts
 into it on trial: if it crashes, hangs or fails its self-test, the
 previous firmware comes back. Use the .bin from Sketch &gt; Export
 Compiled Binary.</div>

<h2>Safety</h2><table id="safety"></table>
<h2>Problem log</h2>
<div class="muted" id="pbNote"></div>
<table id="pb"></table>
<button onclick="pbLoad()">Refresh</button>
<button onclick="pbClear()">Clear the problem log</button>

<h2>Event log</h2>
<div class="muted">Since the last start. Problems are also kept in the
 problem log.</div>
<pre id="log"></pre>

<script>
let S=null,C=null,I=null;
const $=id=>document.getElementById(id);
const esc=t=>String(t).replace(/[&<>"]/g,
 c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));
const F=c=>(c*9/5+32).toFixed(0);
// The 36 V converter's state, in plain words
const BOOST={'Standby':'standing by','Start':'starting','VCC check':'starting',
 'Active DEM':'regulating, light load','Active FPWM':'regulating',
 'Bypass':'passing the USB-C voltage through','HB fault':'fault',
 'VCC fault':'fault','Fault':'fault','Thermal shutdown':'too hot: shut down'};
const A=ma=>(ma/1000).toFixed(2)+' A';
function say(t){$('msg').textContent=t||'';
 $('msg').style.display=t?'block':'none';}
function api(p,b,h){if(viaBt)return btApi(p,b,h);
 const o=b===undefined?{}:{method:'POST',
  headers:Object.assign({'Content-Type':'application/json'},h||{}),
  body:JSON.stringify(b)};
 return fetch('/api/v1/'+p,o).then(r=>r.json());}
function cmd(p,b,h){return api(p,b||{},h)
 .then(r=>{say(r.ok?'':r.error);poll();return r;})
 .catch(()=>say('No answer from the board'));}
function getp(o,p){return p.split('.').reduce((x,k)=>x==null?x:x[k],o);}
function setp(o,p,v){const k=p.split('.');let x=o;
 for(let i=0;i<k.length-1;i++){if(x[k[i]]===undefined)
  x[k[i]]=/^\d+$/.test(k[i+1])?[]:{};x=x[k[i]];}
 x[k[k.length-1]]=v;}

function buildOuts(){
 let h='<tr><th>#</th><th>Connector</th><th>Name</th><th>State</th>'+
  '<th></th></tr>';
 I.outputs.forEach(o=>{h+=`<tr id="or${o.id}"><td>${o.id}</td>`+
  `<td>${o.connector} (${o.group})</td><td id="on${o.id}"></td>`+
  `<td id="os${o.id}"></td><td><button id="ob${o.id}" `+
  `onclick="tog(${o.id})"></button></td></tr>`;});
 $('outs').innerHTML=h;}
function tog(id){cmd('outputs',{id:id,on:!S.outputs[id-1].want});}
function rail(r){const on=!S.rails[r].on;
 if(r=='5v'&&!on&&!confirm('Turn 5 V off? The eyes and the status LED '+
  'go dark.'))return;
 cmd('rails',{rail:r,on:on});}
function setV(r){if(r=='12v')cmd('rails',{rail:r,
 mv:Math.round(+$('set12').value*1000)});
 else cmd('rails',{rail:r,v:+$('set36').value});}

function render(){
 const h=S.health,lv=h.level;
 $('hlevel').textContent={ok:'OK',warn:'Warning',fail:'Failure',
  short:'Short circuit'}[lv];
 $('hlevel').className=lv;
 $('hdot').style.background={ok:'#0c0',warn:'#fb0',fail:'#e00',
  short:'#e00'}[lv];
 $('hdot').className='dot'+(lv=='short'?' blink':'');
 let f='';
 h.latched.forEach(m=>f+=`<tr><td class="${m.level}">${m.level}</td>`+
  `<td>${esc(m.text)}</td><td class="muted">stays until cleared</td></tr>`);
 h.active.forEach(m=>f+=`<tr><td class="${m.level}">${m.level}</td>`+
  `<td>${esc(m.text)}</td><td></td></tr>`);
 $('faults').innerHTML=f||'<tr><td class="ok">No faults or warnings'+
  '</td></tr>';
 S.outputs.forEach(o=>{$('on'+o.id).textContent=o.name;
  $('os'+o.id).innerHTML=o.fault?'<span class="fail">fault</span>':
   o.on?'<b>on</b>':o.want?'starting':'off';
  $('ob'+o.id).textContent=o.want?'Turn off':'Turn on';
  $('or'+o.id).className=o.on?'on':'';});
 for(const r of ['5v','12v','36v']){const x=S.rails[r];
  $('b'+r).textContent=x.on?'Turn off':'Turn on';
  $('r'+r).className=x.on?'on':'';
  if(r!='36v'){$('v'+r).innerHTML=x.on?(x.mv/1000).toFixed(2)+' V'+
    (r=='12v'&&C&&x.setMv!=C.rails.v12Mv?'<div class="muted">fan speed '+
     x.fanSpeedPct+' % (expression)</div>':''):'off';
   $('i'+r).innerHTML=A(x.ma)+'<div class="muted">average '+A(x.avgMa)+
    '</div>';}
  else{$('v36v').textContent=x.on?(x.setV||36)+' V set'+
   (x.state?', '+(BOOST[x.state]||x.state):''):'off';
   $('i36v').innerHTML=A(x.inMa)+'<div class="muted">average '+
    A(x.inAvgMa)+'</div><div class="muted">input '+(x.inMv/1000).toFixed(1)+
    ' V, '+x.inW+' W</div>';}}
 const t=S.temperature;
 $('temp').innerHTML=(t.ok?`Board <b>${t.boardC} °C (${F(t.boardC)} °F)</b>`+
  `<div class="muted">warning ${t.warnC} °C (${F(t.warnC)} °F), motors off `+
  `${t.critC} °C (${F(t.critC)} °F), everything off ${t.shutdownC} °C `+
  `(${F(t.shutdownC)} °F)</div>`:
  '<span class="fail">temperature sensor not answering</span>')+
  (t.chipWarnC===undefined?'':'<div>'+(t.chipOk?
   `ESP32 chip <b>${t.chipC} °C (${F(t.chipC)} °F)</b>`:
  '<span class="warn">ESP32 chip temperature not readable</span>')+
  `<div class="muted">warning and blower full speed ${t.chipWarnC} °C `+
  `(${F(t.chipWarnC)} °F), motors off ${t.chipCritC} °C `+
  `(${F(t.chipCritC)} °F)</div></div>`);
 const b=S.blower;
 $('blower').innerHTML=`${b.dutyPct} % ${b.auto?'(automatic)':'(manual)'},`+
  ` ${b.rpm} rpm`+(b.stalled?' <span class="warn">stalled</span>':'')+
  (b.boosting?' - full speed after a motor start':'');
 $('eyeExpr').textContent=S.eyes.expressionEffect?'An expression is '+
  'showing its own look ('+S.eyes.expressionEffect+'). A change here takes '+
  'over.':'';
 const am=S.ambient;$('eyeAmb').textContent=!am?'':(!am.sensor?
  'No light sensor on J202: the eyes keep their brightness.':
  am.lux===undefined?'Light sensor starting.':'Light sensor: '+am.lux+
  ' lx'+(am.on?', the eyes get '+am.eyePct+' % of their light.':
  ', dimming off.'))+' Dimming in low light: see Settings.';
 xState();pdRender();fwRender();safetyRender();
 if(S.problems&&S.problems.rev!==pbRev){pbRev=S.problems.rev;pbLoad();}
 const n=S.network;$('ver').textContent=S.firmware.version;
 $('net').textContent=`Access point "${n.apSsid}" ${n.apIp}, `+
  `${n.apClients} connected`+(n.staConnected?`; on "${n.staSsid}" as `+
  `${n.staIp}`:'')+(viaBt?'; this page: by Bluetooth':n.ble&&n.ble.on?
  `; Bluetooth "${n.ble.name||''}", ${n.ble.connected||0} connected`:'');
}
function pdRender(){const p=S.usbPd;let h='';
 if(!p.chip)h='<tr><td class="fail">USB-PD controller not answering'+
  '</td></tr>';
 else if(!p.attached)h='<tr><td>No USB-C supply attached</td></tr>';
 else{h+='<tr><td>Contract</td><td>'+(p.pd?`<b>${p.contractMv/1000} V `+
   `${A(p.contractMa)}</b> (${p.contractW} W)`:
   `Type-C only: ${A(p.typeCRpMa)} at 5 V`)+'</td></tr>';
  h+=`<tr><td>VBUS</td><td>${(p.vbusMv/1000).toFixed(2)} V, input switch `+
   `${p.vbusSwitch?'on':'off'}</td></tr>`;
  if(p.pd)h+=`<tr><td>Charger</td><td>up to ${p.maxSourceW} W, PD `+
   `${p.partnerPd3?'3.0':'2.0'}, plug ${p.polarity}</td></tr>`;
  if(p.sourceCaps&&p.sourceCaps.length)h+='<tr><td>Offers</td><td>'+
   p.sourceCaps.map(c=>esc(c.text)).join('<br>')+'</td></tr>';}
 h+='<tr><td>At power-up</td><td>'+(p.requestMv?p.requestMv/1000+' V':
  'the SW101 switch setting')+'</td></tr>';
 $('pd').innerHTML=h;
 const v=['0'].concat((p.sourceCaps||[]).filter(c=>c.type=='fixed')
  .map(c=>String(c.maxMv))),sel=$('pdv');
 if(sel.dataset.k!=v.join()){sel.dataset.k=v.join();
  sel.innerHTML=v.map(x=>`<option value="${x}">`+
   (x=='0'?'SW101 setting':x/1000+' V')+'</option>').join('');}}
function pdReq(){say('Changing the USB-C voltage...');
 cmd('pd',{mv:+$('pdv').value,save:$('pdsave').checked});}
function fwRender(){const f=S.firmware;
 $('fw').innerHTML=`<tr><td>Primary (running)</td><td>${f.primary.slot}`+
  `</td><td>${esc(f.version)}, built ${esc(f.built)}</td><td>`+
  (f.trial?`<span class="warn">on trial</span>: confirms itself in `+
   `${f.confirmsInS} s if healthy`:'confirmed')+'</td></tr>'+
  `<tr><td>Backup</td><td>${f.backup.slot}</td><td>`+
  `${esc(f.backup.version||'-')}</td><td>${esc(f.backup.state)}</td></tr>`+
  (f.uploading?`<tr><td>Upload</td><td colspan="3">${f.uploadBytes} of `+
   `${f.uploadSize} bytes</td></tr>`:'');}
function safetyRender(){const s=S.safety;
 $('safety').innerHTML=`<tr><td>Last reset</td><td>${esc(s.resetReason)}`+
  (s.bootTrip?` (${esc(s.bootTrip)})`:'')+'</td></tr>'+
  `<tr><td>ULP safety monitor</td><td>`+(s.ulpMonitor?'running':
   '<span class="fail">not running</span>')+
  ` - cuts the power if the program stops for ${s.heartbeatLimitMs} ms or `+
  `the board reaches ${S.temperature.shutdownC} °C `+
  `(${F(S.temperature.shutdownC)} °F)</td></tr>`+
  `<tr><td>Watchdogs</td><td>task ${s.taskWatchdogMs} ms, RTC about `+
  `${s.rtcWatchdogMs} ms</td></tr>`+(s.trip?`<tr><td class="fail">Tripped`+
  `</td><td>${esc(s.trip)}</td></tr>`:'');}

// Eyes: sent while dragging, at most every 150 ms
let eyeT=null,eyeP={};
function buildEyes(){const e=S.eyes;$('eyeOn').checked=e.on;
 $('eyeBr').value=e.brightness;$('eyeBrV').textContent=e.brightness;
 $('eyeFx').innerHTML=I.eyeEffects.map(f=>`<option value="${f}">`+
  f[0].toUpperCase()+f.slice(1)+'</option>').join('');
 $('eyeFx').value=e.effect;$('eyeSp').value=e.speed;
 $('eyeSpV').textContent=e.speed;
 let h='';e.leds.forEach((p,i)=>h+=`Eye ${i+1} <input type="color" `+
  `value="${e.colors[i]}" oninput="eyeCol(${i},this.value)"> `);
 if(e.leds.length>1)h+=` &nbsp; All eyes <input type="color" `+
  `value="${e.colors[0]}" oninput="allEyes(this.value)">`;
 $('eyeCols').innerHTML=h;$('eyePix').textContent=e.leds.join(', ');}
function eyesNow(p){api('eyes',p).then(r=>say(r.ok?'':r.error));}
function eyesRandom(k){api('eyes',{random:k}).then(r=>{say(r.ok?'':r.error);
 S.eyesBuilt=false;poll();}).catch(()=>say('No answer from the board'));}
function eyesLater(p){Object.assign(eyeP,p);
 if(p.brightness!==undefined)$('eyeBrV').textContent=p.brightness;
 if(p.speed!==undefined)$('eyeSpV').textContent=p.speed;
 if(!eyeT)eyeT=setTimeout(()=>{const b=eyeP;eyeP={};eyeT=null;eyesNow(b);},
  150);}
function eyeCol(i,v){S.eyes.colors[i]=v;eyesLater({colors:S.eyes.colors});}
function allEyes(v){S.eyes.colors=S.eyes.colors.map(()=>v);
 document.querySelectorAll('#eyeCols input').forEach(x=>x.value=v);
 eyesLater({color:v});}

// Expressions: the list comes from GET scripts, the state from the status.
// The rows are built once per list, so a held Run button isn't replaced.
let X={scripts:[]},xId=0,xHeld=0;
const TPL=[['','(choose)'],
 ['# Hold the button to snarl\neyes throb red fast\non Motor 1\nwait 500ms\n'+
  'on Motor 2\nhold\neyes normal fade 300ms\noff Motor 2\nwait 500ms\n'+
  'off Motor 1\n','Snarl: motors and red eyes while held'],
 ['toggle Fans 1\n','A fan group on and off'],
 ['fan speed cycle 60% 80% 100%\n','Fan speed: the next step at each press'],
 ['on fans\nrepeat while held\n fan speed up 10%\n wait 400ms\nnext\n',
  'Fans faster while held'],
 ['repeat while held\n on Motor 3\n wait 200ms\n off Motor 3\n wait 200ms\n'+
  'next\n','Motor 3 twitching while held'],
 ['eyes rainbow fast fade 200ms\nhold\neyes normal fade 500ms\n',
  'Rainbow eyes while held'],
 ['eyes random each fade 300ms\n','Random eye colours'],
 ['eyes flicker red\nwait 3s\neyes normal fade 1s\n','Flickering red for 3 s']];
function xRun(id){return (S&&S.scripts.running||[]).find(r=>r.id==id);}
function xLoad(){return api('scripts').then(x=>{X=x;xBuild();});}
function xBuild(){let h='<tr><th>#</th><th>Name</th><th>State</th>'+
  '<th></th></tr>';
 X.scripts.forEach(x=>h+=`<tr id="xr${x.id}"><td>${x.id}</td>`+
  `<td>${esc(x.name)}<div class="muted">${x.button?'button '+x.button:
  'no button'}</div></td>`+
  `<td id="xs${x.id}"></td><td class="acts"><button class="hold" `+
  `onpointerdown="xDown(event,${x.id})" oncontextmenu="return false" `+
  `onkeydown="xKey(event,${x.id})">Run</button>`+
  `<button onclick="cmd('scripts/stop',{id:${x.id}})">Stop</button>`+
  `<button onclick="xEdit(${x.id})">Edit</button></td></tr>`);
 $('xps').innerHTML=X.scripts.length?h:'<tr><td>No expressions yet</td></tr>';
 $('xBtn').innerHTML='<option value="0">No button (this page, apps, '+
  'console)</option>'+[...Array(X.buttons).keys()].map(i=>
  `<option value="${i+1}">Button ${i+1} (J205 pin ${i+2})</option>`).join('');
 $('xTpl').innerHTML=TPL.map((t,i)=>`<option value="${i}">${t[1]}</option>`)
  .join('');
 $('xNote').textContent=X.kept?'':'The FAT partition is missing: '+
  'expressions are lost at the next restart.';
 if(S)xState();}
function xState(){const sc=S.scripts;
 $('btns').innerHTML=sc.buttons.map((b,i)=>(i+1)+' '+(b?'<b>pressed</b>':
  'up')).join(', ');
 X.scripts.forEach(x=>{const r=xRun(x.id),c=$('xs'+x.id);if(!c)return;
  c.textContent=r?'running, line '+r.line+(r.held?' (held)':''):'-';
  $('xr'+x.id).className=r?'on':'';});
 if(sc.lastError)$('xNote').textContent='Last problem: '+sc.lastError;}
function xDown(e,id){e.preventDefault();xHeld=id;
 api('scripts/run',{id:id,hold:true}).then(r=>say(r.ok?'':r.error))
 .catch(()=>say('No answer from the board'));}
function xUp(){if(!xHeld)return;const id=xHeld;xHeld=0;
 api('scripts/release',{id:id}).catch(()=>{});}
function xKey(e,id){if(e.key!=' '&&e.key!='Enter')return;e.preventDefault();
 cmd('scripts/run',{id:id,hold:false});}
document.addEventListener('pointerup',xUp);
document.addEventListener('pointercancel',xUp);
window.addEventListener('blur',xUp);
function xEdit(id){const x=X.scripts.find(s=>s.id==id)||
  {id:0,name:'',button:0,text:''};
 xId=id;$('xName').value=x.name;$('xBtn').value=x.button;
 $('xText').value=x.text;$('xTpl').value='0';
 $('xDel').style.display=id?'':'none';
 $('xedT').textContent=id?'Edit "'+x.name+'"':'New expression';
 $('xed').style.display='block';$('xed').scrollIntoView();}
function xTemplate(i){const t=TPL[i];if(!+i)return;
 if($('xText').value.trim()&&!confirm('Replace the script with this example?'))
  {$('xTpl').value='0';return;}
 $('xText').value=t[0];if(!$('xName').value)$('xName').value=
  t[1].split(':')[0].slice(0,19);}
function xSave(){api('scripts',{id:xId,name:$('xName').value,
  button:+$('xBtn').value,text:$('xText').value})
 .then(r=>{if(!r.ok)return say(r.error);say('');xId=r.id;
  $('xDel').style.display='';$('xedT').textContent='Edit "'+
  $('xName').value.trim()+'"';xLoad();})
 .catch(()=>say('No answer from the board'));}
function xCheck(){api('scripts/check',{text:$('xText').value})
 .then(r=>say(r.ok?'No mistakes found.':r.error))
 .catch(()=>say('No answer from the board'));}
function xDelete(){if(!confirm('Delete this expression?'))return;
 cmd('scripts/delete',{id:xId}).then(r=>{if(r&&r.ok){xClose();xLoad();}});}
function xClose(){$('xed').style.display='none';}

// Settings form
const FIELDS=[
 ['limits.i12WarnMa','12 V current: warning','mA'],
 ['limits.i12CritMa','12 V current: rail off','mA'],
 ['limits.i5WarnMa','5 V current: warning','mA'],
 ['limits.i5CritMa','5 V current: rail off','mA'],
 ['limits.i36WarnMa','36 V input current: warning','mA'],
 ['limits.i36CritMa','36 V input current: rail off','mA'],
 ['limits.tempWarnC','Board temperature: warning','C'],
 ['limits.tempCritC','Board temperature: motors off','C'],
 ['limits.tempShutdownC','Board temperature: everything off','C'],
 ['limits.chipWarnC','ESP32 chip temperature: warning','C'],
 ['limits.chipCritC','ESP32 chip temperature: motors off','C'],
 ['blower.auto','Blower follows the temperature','bool'],
 ['blower.dutyPct','Blower speed when not automatic','%'],
 ['blower.offC','Blower off below','C'],
 ['blower.startC','Blower starts at','C'],
 ['blower.fullC','Blower full speed at','C'],
 ['blower.minPct','Blower slowest','%'],
 ['blower.maxPct','Blower fastest','%'],
 ['blower.boostWithMotors','Blower full speed for 30 s when a motor starts',
  'bool'],
 ['leds.status','Status LED pixels (e.g. 0 or 0,1)','list'],
 ['leds.eyes','Eye LED pixels (e.g. 1,2 or 2,3)','list'],
 ['leds.statusBrightness','Status LED brightness','%'],
 ['ambient.on','Dim the eyes in low light (light sensor on J202)','bool'],
 ['ambient.statusLeds','Dimming: status LEDs too','bool'],
 ['ambient.darkLux','Dimming: dark at or below','lx'],
 ['ambient.brightLux','Dimming: full light from','lx'],
 ['ambient.darkPct','Dimming: eye light in the dark','%'],
 ['outputs.restoreOnBoot','Switch the outputs back on at power-up','bool']];
for(let i=0;i<8;i++)FIELDS.push(['outputs.names.'+i,'Name of output '+
 (i+1)+' (J'+(501+i)+')','text']);
function buildCfg(){let h='';FIELDS.forEach(([p,l,t],i)=>{
 const inp=t=='bool'?`<input type="checkbox" id="f${i}">`:
  t=='text'||t=='list'?`<input type="text" id="f${i}" maxlength="19">`:
  `<input type="number" id="f${i}" step="any"> ${t=='C'?'°C':t}`+
  (t=='C'?` <span class="muted" id="ff${i}"></span>`:'');
 h+=`<tr><td>${l}</td><td>${inp}</td></tr>`;});
 $('cfg').innerHTML=h;
 FIELDS.forEach(([p,l,t],i)=>{if(t=='C')$('f'+i).oninput=function(){
  $('ff'+i).textContent=this.value===''?'':F(+this.value)+' °F';};});}
function loadCfg(){api('config').then(c=>{C=c;
 FIELDS.forEach(([p,l,t],i)=>{const v=getp(C,p),e=$('f'+i);
  if(t=='bool')e.checked=!!v;else if(t=='list')e.value=v.join(',');
  else e.value=v;if(e.oninput)e.oninput();});
 $('set12').value=C.rails.v12Mv/1000;$('set36').value=C.rails.v36V;
 $('apSsid').value=C.wifi.apSsidIsDefault?'':C.wifi.apSsid;
 $('staSsid').value=C.wifi.staSsid;
 $('bleOn').checked=C.ble.on;$('blePkNote').textContent='6 digits'+
  (C.ble.passkeyIsDefault?'. Still the default (123456): change it.':'');});}
function saveBle(){const b={on:$('bleOn').checked},k=$('blePk').value.trim();
 if(k){if(!/^\d{6}$/.test(k)){say('The passkey is 6 digits.');return;}
  b.passkey=k;}
 if(viaBt&&(k||!b.on)&&!confirm('This page loses its Bluetooth connection'+
  (k?' and pairs again with the new passkey.':'.')))return;
 cmd('config',{ble:b}).then(r=>{if(r&&r.ok){$('blePk').value='';loadCfg();}});}
function saveCfg(){const p={};let bad='';
 FIELDS.forEach(([k,l,t],i)=>{const e=$('f'+i);let v;
  if(t=='bool')v=e.checked;else if(t=='text')v=e.value;
  else if(t=='list'){v=e.value.split(',').filter(x=>x.trim()!='')
   .map(Number);if(v.some(isNaN))bad=l;}
  else{v=Number(e.value);if(e.value===''||isNaN(v))bad=l;}
  setp(p,k,v);});
 if(bad){say('Check: '+bad);return;}
 cmd('config',p).then(r=>{if(r&&r.ok){loadCfg();S.eyesBuilt=false;}});}
function saveWifi(){const w={apSsid:$('apSsid').value,
 staSsid:$('staSsid').value};
 for(const [id,k] of [['apPass','apPassword'],['staPass','staPassword'],
  ['otaPass','otaPassword']])if($(id).value)w[k]=$(id).value;
 if(w.staSsid!=C.wifi.staSsid&&!$('staPass').value)w.staPassword='';
 if(!confirm('Save and restart Wi-Fi? Connect to "'+(w.apSsid||
  'the default name')+'" afterwards.'))return;
 cmd('config',{wifi:w}).then(r=>{if(r&&r.ok){
  ['apPass','staPass','otaPass'].forEach(x=>$(x).value='');
  say('Wi-Fi restarts now: connect to the new access point.');}});}

// Firmware upload: the .bin as the request body, with the update password
function auth(){return {'Authorization':'Basic '+
 btoa((I?I.network.otaUser:'admin')+':'+$('fwpass').value)};}
function fwCmd(p){cmd(p,{},auth());}
function upload(){if(viaBt){say('A firmware upload needs the board\'s Wi-Fi.');
 return;}const f=$('fwfile').files[0];
 if(!f){say('Choose a .bin file first');return;}
 const x=new XMLHttpRequest();x.open('POST','/api/v1/firmware');
 x.setRequestHeader('Content-Type','application/octet-stream');
 x.setRequestHeader('Authorization',auth().Authorization);
 x.upload.onprogress=e=>$('fwprog').textContent=
  Math.round(100*e.loaded/e.total)+' %';
 x.onload=()=>{let r={};try{r=JSON.parse(x.responseText);}catch(e){}
  $('fwprog').textContent=r.ok?'done':'';
  say(r.ok?'Firmware written. The board restarts into it; this page '+
   'reconnects by itself.':(r.error||'Upload failed ('+x.status+')'));};
 x.onerror=()=>say('Upload failed: no answer');
 say('');x.send(f);}

let fails=0;
// Over Bluetooth a poll waits while another request is on its way.
function idle(){return !viaBt||(btUp()&&!btN);}
function poll(){if(!idle())return Promise.resolve();
 return api('status').then(s=>{S=Object.assign(S||{},s);
 fails=0;if(!S.eyesBuilt){buildEyes();
  S.eyesBuilt=true;}render();})
 .catch(()=>{if(++fails>2)say('No answer from the board: reconnecting...');});}
function logPoll(){if(!idle())return;api('log').then(l=>{$('log').textContent=l.log.map(e=>
 (e.ms/1000).toFixed(1).padStart(8)+'  '+e.text).join('\n');});}
// Bluetooth: a copy of this page opened from a file or an https site talks
// to the board by Web Bluetooth (Chrome; Bluefy on iPhone), with the same
// requests as over Wi-Fi, one at a time. The board's reply carries the
// request's id.
const viaBt=location.protocol!='http:';
const BT_SVC='b19e0001-bb64-4a26-b949-c9070859f878',
 BT_RX='b19e0002-bb64-4a26-b949-c9070859f878',
 BT_TX='b19e0003-bb64-4a26-b949-c9070859f878';
let bt={},btQ=Promise.resolve(),btWait=null,btIn='',btN=0,btSeq=0,btTries=0;
const btDec=new TextDecoder();
function btNote(t){$('btNote').textContent=t;}
function btUp(){return !!(bt.rx&&bt.dev&&bt.dev.gatt.connected);}
function btApi(p,b,h){const q={m:b===undefined?'GET':'POST',p:p};
 if(b!==undefined)q.b=b;if(h&&h.Authorization)q.pw=$('fwpass').value;
 btN++;
 const run=()=>new Promise((ok,no)=>{
  if(!btUp())return no(new Error('not connected'));q.id=++btSeq;
  btWait={id:q.id,ok:ok,no:no,t:setTimeout(()=>{btWait=null;
   no(new Error('no answer'));},30000)};
  btSend(JSON.stringify(q)+'\n').catch(e=>{if(btWait){clearTimeout(btWait.t);
   btWait=null;}no(e);});});
 const r=btQ.then(run,run);btQ=r.catch(()=>{});
 return r.finally(()=>btN--);}
async function btSend(s){const d=new TextEncoder().encode(s),c=bt.rx;
 for(let i=0;i<d.length;i+=180){const x=d.slice(i,i+180);
  await(c.writeValueWithResponse?c.writeValueWithResponse(x):c.writeValue(x));}}
function btData(e){const v=e.target.value;
 btIn+=btDec.decode(new Uint8Array(v.buffer,v.byteOffset,v.byteLength),
  {stream:true});
 let i;while((i=btIn.indexOf('\n'))>=0){const l=btIn.slice(0,i),
  m=/^(\d+) (\d+) /.exec(l),w=btWait;btIn=btIn.slice(i+1);
  if(!m||!w||+m[2]!=w.id)continue;
  btWait=null;clearTimeout(w.t);
  try{w.ok(JSON.parse(l.slice(m[0].length)));}catch(x){w.no(x);}}}
async function btConnect(){const b=$('btBtn');b.disabled=true;
 try{if(!bt.dev){bt.dev=await navigator.bluetooth.requestDevice(
   {filters:[{services:[BT_SVC]}]});
  bt.dev.addEventListener('gattserverdisconnected',btLost);}
  const n=bt.dev.name||'the board';btNote('Connecting to '+n+'...');
  const g=await bt.dev.gatt.connect(),sv=await g.getPrimaryService(BT_SVC);
  bt.tx=await sv.getCharacteristic(BT_TX);
  bt.tx.addEventListener('characteristicvaluechanged',btData);
  await bt.tx.startNotifications();
  btIn='';bt.rx=await sv.getCharacteristic(BT_RX);
  btNote('Connected to '+n+'. The first time, the phone asks for the '+
   'passkey.');b.style.display='none';
  await start();btTries=0;document.body.classList.remove('wait');
  btNote('Connected to '+n+' by Bluetooth.');
 }catch(e){btNote('Bluetooth: '+e.message);b.disabled=false;
  b.style.display='';}}
function btLost(){bt.rx=null;const w=btWait;btWait=null;
 if(w){clearTimeout(w.t);w.no(new Error('disconnected'));}
 const b=$('btBtn');
 if(++btTries<=5){btNote('Bluetooth connection lost: reconnecting...');
  setTimeout(btConnect,2000);}
 else{btNote('Bluetooth connection lost.');b.textContent='Reconnect';
  b.disabled=false;b.style.display='';}}
// Until the board answers, only the title and the Bluetooth bar show.
function btSetup(){$('btBar').style.display='block';
 document.body.classList.add('wait');
 $('bleHelp').textContent='This page is connected by Bluetooth. Firmware '+
  'uploads need the board\'s Wi-Fi.';
 if(!navigator.bluetooth){$('btBtn').style.display='none';
  btNote('This browser has no Bluetooth for web pages. Use Chrome (Android '+
   'or a computer) or Bluefy (iPhone), or join the board\'s Wi-Fi and '+
   'open http://power-board.local/');return;}
 btNote('The first time, the phone asks for the Bluetooth passkey.');}

// Problem log: kept in flash across restarts. Reloaded when
// status.problems.rev changes. The board has no clock: the page gives it the
// phone's time, so that problems get a date.
let pbRev;
const PB={warn:'warning',error:'error',fail:'fault',short:'short'};
function pbWhen(e){if(e.time)return new Date(e.time*1000).toLocaleString();
 const s=Math.floor(e.ms/1000),t=n=>String(n).padStart(2,'0');
 return 'start '+e.boot+', after '+Math.floor(s/3600)+':'+
  t(Math.floor(s/60)%60)+':'+t(s%60);}
function pbLoad(){return api('problems').then(r=>{const p=r.problems;
 $('pb').innerHTML=p.length?'<tr><th>When</th><th>Kind</th><th>Problem</th>'+
  '</tr>'+p.slice().reverse().map(e=>`<tr><td>${pbWhen(e)}</td><td class="`+
  `${e.level=='warn'?'warn':'fail'}">${PB[e.level]||e.level}</td><td>`+
  `${esc(e.text)}</td></tr>`).join(''):'<tr><td>No problems kept.</td></tr>';
 $('pbNote').textContent=(r.kept?'Faults, warnings and failures, kept in '+
  'flash across restarts until cleared. This is start '+r.boot+'.':
  'No FAT partition: only the problems since the start, lost at a restart.')+
  (r.total>p.length?' The newest '+p.length+' of '+r.total+' are shown.':'')+
  (r.lost?' '+r.lost+' were lost before they could be kept.':'');})
 .catch(()=>{});}
function pbClear(){if(!confirm('Clear the problem log? It can\'t be undone.'))
 return;cmd('problems/clear').then(()=>pbLoad());}

let ticking=false;
function start(){return api('clock',{unix:Math.floor(Date.now()/1000)})
 .catch(()=>{}).then(()=>api('info')).then(i=>{I=i;buildOuts();buildCfg();
 loadCfg();poll();logPoll();xLoad();
 if(!ticking){ticking=true;setInterval(poll,viaBt?1500:1000);
  setInterval(logPoll,viaBt?6000:3000);}});}
if(viaBt)btSetup();else start();
</script></body></html>)HTML";
