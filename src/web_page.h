#pragma once
#include <Arduino.h>

static const char WEB_PAGE[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Weather Magnet setup</title>
<style>
:root{--fg:#1d1d1f;--mut:#6e6e73;--bg:#f5f5f7;--card:#fff;--acc:#0a66c2;--bad:#c0392b;--ok:#1e8449}
*{box-sizing:border-box}body{margin:0;font:16px/1.4 -apple-system,system-ui,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--fg)}
header{background:#111;color:#fff;padding:16px 18px}header h1{margin:0;font-size:20px}header small{color:#aaa}
main{max-width:560px;margin:0 auto;padding:12px}
section{background:var(--card);border-radius:12px;padding:14px 16px;margin:12px 0;box-shadow:0 1px 2px rgba(0,0,0,.06)}
h2{font-size:15px;text-transform:uppercase;letter-spacing:.04em;color:var(--mut);margin:0 0 10px}
label{display:block;font-size:14px;color:var(--mut);margin:10px 0 4px}
input,select{width:100%;padding:10px;border:1px solid #d2d2d7;border-radius:8px;font-size:16px;background:#fff}
.row{display:flex;gap:10px}.row>*{flex:1}
button{padding:11px 14px;border:0;border-radius:8px;font-size:15px;font-weight:600;background:#e8e8ed;color:var(--fg);cursor:pointer}
button.pri{background:var(--acc);color:#fff;width:100%;padding:14px;font-size:17px}
button:disabled{opacity:.5}
.stat{display:grid;grid-template-columns:1fr 1fr;gap:6px 12px;font-size:14px}.stat b{font-weight:600}
.msg{font-size:14px;margin-top:8px}.bad{color:var(--bad)}.ok{color:var(--ok)}
.list{margin-top:8px}.list button{display:block;width:100%;text-align:left;margin:4px 0;font-weight:400}
.chk{display:flex;align-items:center;gap:8px;margin-top:10px}.chk input{width:auto}
a{color:var(--acc)}
</style></head><body>
<header><h1>Weather Magnet</h1><small id="ver"></small></header>
<main>
<section><h2>Status</h2><div class="stat" id="stat">Loading…</div></section>

<section><h2>Wi-Fi</h2>
<label>Network</label>
<div class="row"><select id="ssidSel"><option value="">Scanning…</option></select><button onclick="scan()" style="flex:0">↻</button></div>
<label>Network name</label><input id="ssid" autocomplete="off">
<label>Password <span id="passHint"></span></label><input id="pass" type="password" placeholder="leave blank to keep current">
<button onclick="connectWifi()" style="margin-top:10px">Connect now</button>
<div class="msg" id="wifiMsg">Connecting lets you search for your city below. Your phone may drop off this hotspot for a moment.</div>
</section>

<section><h2>Location</h2>
<div>Current: <b id="placeNow">not set</b></div>
<label>Search city or ZIP</label>
<div class="row"><input id="q" placeholder="e.g. Brewer, Maine"><button onclick="geo()" style="flex:0">Search</button></div>
<div class="list" id="geoList"></div>
<div class="msg" id="geoMsg"></div>
<details><summary style="margin-top:8px;font-size:14px;color:var(--mut)">Enter coordinates</summary>
<div class="row"><div><label>Latitude</label><input id="lat" inputmode="decimal"></div><div><label>Longitude</label><input id="lon" inputmode="decimal"></div></div>
</details>
</section>

<section><h2>Display</h2>
<div class="row">
<div><label>Units</label><select id="units"><option value="F">°F, mph</option><option value="C">°C, km/h</option></select></div>
<div><label>Screen</label><select id="rot"><option value="0">Landscape</option><option value="1">Portrait</option><option value="2">Landscape, flipped</option><option value="3">Portrait, flipped</option></select></div>
</div>
<label>Colors</label><select id="dark"><option value="0">Black on white</option><option value="1">White on black</option></select>
<div class="msg" style="color:var(--mut)">Tip: roll the side wheel to turn the screen any time.</div>
<label>Update every</label>
<select id="interval"><option value="15">15 minutes</option><option value="30">30 minutes</option><option value="60">1 hour</option><option value="120">2 hours</option><option value="180">3 hours</option></select>
<div class="row">
<div><label>Pause updates from</label><select id="qs"></select></div>
<div><label>until</label><select id="qe"></select></div>
</div>
<label>Indoor temp correction (°)</label><input id="inoff" type="number" step="0.5">
</section>

<section><h2>Battery</h2>
<div id="battNow" style="font-size:15px">…</div>
<div class="row">
<div><label>Warn days before empty</label><input id="warnd" type="number" min="1" max="30"></div>
<div><label>Capacity (mAh)</label><input id="mah" type="number" min="100" max="10000" step="50"></div>
</div>
<details><summary style="margin-top:10px;font-size:14px;color:var(--mut)">Advanced</summary>
<label>Current while asleep (µA): measure it with a multimeter for better estimates</label><input id="slpua" type="number" min="5" max="5000">
</details>
<button onclick="charged()" style="margin-top:10px">I just charged the battery</button>
<div class="msg" id="battMsg"></div>
</section>

<section><h2>Messages</h2>
<label>Message gist ID <span style="color:var(--mut)">(from the Magnet Message app)</span></label><input id="gist" placeholder="leave empty for no messages" autocapitalize="off">
<div class="row" style="margin-top:8px"><button onclick="msgCheck()">Check for a message now</button></div>
<div class="msg" id="msgStatus"></div>
<div class="msg" style="color:var(--mut)">Messages show in the top bar until they expire. The magnet checks at every weather refresh and when you press the wheel in (rolling it only turns the screen).</div>
<div class="msg"><a href="/holidays">Holidays &amp; your own dates &rarr;</a></div>
</section>
<section><h2>Updates</h2>
<label>GitHub repository (owner/repo)</label><input id="repo" placeholder="yourname/weather-magnet" autocapitalize="off">
<label>Access token <span id="tokHint"></span></label><input id="tok" type="password" placeholder="only for private repos">
<div class="chk"><input id="autoup" type="checkbox"><span>Install new releases automatically (checked once a day)</span></div>
<div class="row" style="margin-top:10px"><button onclick="checkUpd()">Check for update</button><button id="instBtn" onclick="installUpd()" disabled>Install</button></div>
<div class="msg" id="updMsg"></div>
<details><summary style="margin-top:10px;font-size:14px;color:var(--mut)">Upload firmware file</summary>
<form id="upForm"><input type="file" id="fw" accept=".bin" style="margin-top:8px"><button type="submit" style="margin-top:8px">Upload &amp; flash</button></form>
</details>
</section>

<button class="pri" id="saveBtn" onclick="save()">Save &amp; finish</button>
<p style="text-align:center;font-size:14px"><a href="#" onclick="exitNoSave();return false">Exit without saving</a></p>
<div class="msg" id="saveMsg" style="text-align:center"></div>
</main>
<script>
const $=id=>document.getElementById(id);
const esc=t=>String(t).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
let st={},pick=null;
function hours(sel){let o='<option value="-1">Off</option>';for(let h=0;h<24;h++){let l=(h%12||12)+(h<12?' am':' pm');o+=`<option value="${h}">${l}</option>`}$(sel).innerHTML=o}
hours('qs');hours('qe');
async function j(u,o){const r=await fetch(u,o);const t=await r.text();try{return JSON.parse(t)}catch(e){return {error:t||('HTTP '+r.status)}}}
function post(u,b){return j(u,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(b||{})})}
async function load(){
 st=await j('/api/state');const s=st.settings;
 $('ver').textContent='Firmware '+st.version;
 $('ssid').value=s.ssid;$('passHint').textContent=s.hasPass?'(saved)':'';
 $('placeNow').textContent=s.place||(s.lat!=null?s.lat+', '+s.lon:'not set');
 if(s.lat!=null){$('lat').value=s.lat;$('lon').value=s.lon}
 $('units').value=s.fahrenheit?'F':'C';$('rot').value=s.rotation;$('dark').value=s.dark?'1':'0';
 $('interval').value=s.interval;$('qs').value=s.quietStart;$('qe').value=s.quietEnd;
 $('inoff').value=s.indoorOffset;$('warnd').value=s.warnDays;$('mah').value=s.battMah;$('slpua').value=s.sleepUa;
 $('repo').value=s.repo;$('gist').value=s.gist||'';$('tokHint').textContent=s.hasToken?'(saved)':'';$('autoup').checked=s.autoUpdate;
 showStatus();scan();
}
function showStatus(){
 const b=st.battery,i=st.indoor;
 const days=b.daysLeft!=null?(b.daysLeft>=1?'~'+Math.round(b.daysLeft)+' days left':'less than a day left'):'unknown';
 $('battNow').innerHTML=b.present?`<b>${Math.round(b.percent)}%</b>${b.charging?' (charging)':''} · ${days} <span style="color:var(--mut)">(measured)</span>`
  :`<b>${days}</b> <span style="color:var(--mut)">(estimated from use since the last charge)</span>`;
 $('stat').innerHTML=`<span>Battery</span><b>${b.present?Math.round(b.percent)+'% · ':''}${days}</b>
 <span>Indoor</span><b>${i.ok?i.temp+'° / '+i.hum+'%':'no sensor'}</b>
 <span>Home Wi-Fi</span><b>${st.staConnected?'connected ('+esc(st.staIp)+')':'not connected'}</b>
 <span>Hotspot</span><b>${esc(st.apName)}</b>`;
 if(st.uploadError){$('updMsg').textContent='Update: '+st.uploadError;$('updMsg').className='msg bad'}
}
async function refresh(){st=Object.assign(st,await j('/api/state'));showStatus();if(st.msgStatus)$('msgStatus').textContent='Last check: '+st.msgStatus}
async function msgCheck(){$('msgStatus').textContent='Checking…';const r=await post('/api/message/check',{gist:$('gist').value.trim()});$('msgStatus').textContent=r.status||r.error||'No answer'}
async function scan(){
 $('ssidSel').innerHTML='<option>Scanning…</option>';
 const r=await j('/api/scan');let o='<option value="">Choose a network…</option>';
 (Array.isArray(r)?r:[]).forEach(n=>{o+=`<option value="${esc(n.ssid)}">${esc(n.ssid)} (${n.rssi} dBm${n.secure?', 🔒':''})</option>`});
 $('ssidSel').innerHTML=o;
}
$('ssidSel').onchange=e=>{if(e.target.value)$('ssid').value=e.target.value};
async function connectWifi(){
 $('wifiMsg').textContent='Connecting…';$('wifiMsg').className='msg';
 const r=await post('/api/connect',{ssid:$('ssid').value,pass:$('pass').value});
 if(r.error){$('wifiMsg').textContent=r.error;$('wifiMsg').className='msg bad';return}
 for(let k=0;k<15;k++){await new Promise(z=>setTimeout(z,1000));try{await refresh()}catch(e){}if(st.staConnected)break}
 $('wifiMsg').textContent=st.staConnected?'Connected! IP '+st.staIp:'Could not connect - check the name and password.';
 $('wifiMsg').className='msg '+(st.staConnected?'ok':'bad');
}
async function geo(){
 $('geoMsg').textContent='Searching…';$('geoList').innerHTML='';
 const r=await j('/api/geocode?q='+encodeURIComponent($('q').value));
 if(!Array.isArray(r)){
  $('geoMsg').innerHTML=esc(r&&r.error?r.error:'Search failed')+'<br>You can still Save: the device will look up "'+esc($('q').value)+'" when it connects.';
  pick={name:$('q').value,lat:null,lon:null,pending:true};return}
 $('geoMsg').textContent=r.length?'Tap your location:':'No matches.';
 r.forEach(p=>{const b=document.createElement('button');b.textContent=p.name;b.onclick=()=>{pick=p;$('placeNow').textContent=p.name;$('lat').value=p.lat;$('lon').value=p.lon;$('geoList').innerHTML='';$('geoMsg').textContent='Selected.'};$('geoList').appendChild(b)});
}
async function checkUpd(){
 $('updMsg').textContent='Checking…';$('instBtn').disabled=true;
 const r=await post('/api/update/check',{repo:$('repo').value,tok:$('tok').value});
 if(r.error){$('updMsg').textContent=r.error;$('updMsg').className='msg bad';return}
 $('updMsg').className='msg';
 $('updMsg').textContent=r.available?`Version ${r.latest} is available (you have ${r.current}).`:`Up to date (${r.current}). Latest release: ${r.latest}.`;
 $('instBtn').disabled=!r.available;if(r.available)$('instBtn').textContent='Install '+r.latest;
}
async function installUpd(){
 if(!confirm('Install the update now? The device restarts when done.'))return;
 await post('/api/update/install',{repo:$('repo').value,tok:$('tok').value});
 $('updMsg').textContent='Installing… the screen shows progress. The device restarts when done.';
}
$('upForm').onsubmit=async e=>{e.preventDefault();const f=$('fw').files[0];if(!f)return;
 const fd=new FormData();fd.append('firmware',f,f.name);$('updMsg').textContent='Uploading…';
 const r=await fetch('/update',{method:'POST',body:fd});$('updMsg').textContent=await r.text()};
function collect(){
 const lat=parseFloat($('lat').value),lon=parseFloat($('lon').value);
 const b={ssid:$('ssid').value,pass:$('pass').value,fahrenheit:$('units').value=='F',
 interval:+$('interval').value,quietStart:+$('qs').value,quietEnd:+$('qe').value,indoorOffset:+$('inoff').value||0,
 warnDays:+$('warnd').value||7,battMah:+$('mah').value||1000,sleepUa:+$('slpua').value||150,repo:$('repo').value.trim(),gist:$('gist').value.trim(),tok:$('tok').value,autoUpdate:$('autoup').checked,rotation:+$('rot').value,dark:$('dark').value==='1'};
 if(pick){b.place=pick.name;if(!pick.pending){b.lat=+pick.lat;b.lon=+pick.lon}else{b.lat=null;b.lon=null}}
 else if(!isNaN(lat)&&!isNaN(lon)){b.lat=lat;b.lon=lon}
 return b}
async function save(){
 const b=collect();
 if(!b.ssid){alert('Pick a Wi-Fi network first.');return}
 if(b.lat==null&&!b.place&&st.settings.lat==null&&!st.settings.place){alert('Set a location first.');return}
 $('saveBtn').disabled=true;$('saveMsg').textContent='Saving…';
 const r=await post('/api/save',b);
 $('saveMsg').textContent=r.ok?'Saved! The magnet is returning to normal mode - you can close this page.':(r.error||'Save failed');
 $('saveMsg').className='msg '+(r.ok?'ok':'bad');if(!r.ok)$('saveBtn').disabled=false;
}
async function charged(){const r=await post('/api/battery/charged');$('battMsg').textContent=r.ok?'Done - the countdown starts again from a full battery.':(r.error||'Failed');$('battMsg').className='msg '+(r.ok?'ok':'bad');refresh().catch(()=>{})}
async function exitNoSave(){if(!confirm('Leave setup without saving changes?'))return;const r=await post('/api/exit');$('saveMsg').textContent=r.ok?'Leaving setup mode…':r.error;$('saveMsg').className='msg '+(r.ok?'ok':'bad')}
load();setInterval(()=>refresh().catch(()=>{}),15000);
</script></body></html>)rawliteral";
