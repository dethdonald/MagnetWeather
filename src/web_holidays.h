#pragma once
#include <Arduino.h>

// Setup page: Holidays (served at /holidays)
static const char HOLIDAY_PAGE[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Weather Magnet holidays</title>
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
</style>
<style>
.h{border-top:1px solid #eee;padding:10px 0}.h:first-child{border-top:0}
.top{display:flex;align-items:center;gap:10px}.top input[type=checkbox]{width:22px;height:22px;flex:none}
.nm{flex:1;font-weight:600}.dt{color:var(--mut);font-size:14px;white-space:nowrap}
.h input.txt{margin-top:6px}.h.off .nm,.h.off .txt{opacity:.45}
.small{font-size:13px;color:var(--mut);display:flex;justify-content:space-between;margin-top:4px}
.small a{cursor:pointer}
.cust .row{margin-top:6px}.cust select,.cust input{padding:8px}
.bar{position:sticky;bottom:0;background:var(--bg);padding:10px 0}
</style></head><body>
<header><h1>Holidays</h1><small><a href="/" style="color:#9cf">&larr; Back to setup</a></small></header>
<main>
<section><h2>On the day</h2>
<div class="msg" style="color:var(--mut);margin-top:0">The top bar shows your text all day. A message from the Magnet Message app or the charge warning comes first. About 30 characters fit.</div></section>
<section><h2>Try it on the screen</h2>
<label>Pretend today is</label>
<div class="row"><select id="tsel" onchange="$('tdate').style.display=this.value==='pick'?'block':'none'"></select></div>
<input type="date" id="tdate" style="display:none;margin-top:8px">
<div class="row" style="margin-top:10px"><button onclick="tryIt()">Show on the magnet</button><button onclick="tryClear()">Back to setup screen</button></div>
<div class="msg" id="tmsg" style="color:var(--mut)">Save first to try changed text. The screen takes a few seconds.</div></section>
<section><h2>Standard holidays</h2><div id="std">Loading…</div></section>
<section><h2>Your own dates</h2><div id="cus"></div>
<button onclick="addCustom()" style="margin-top:10px">+ Add a date</button></section>
<div class="bar"><button class="pri" id="save" onclick="save()">Save holidays</button><div class="msg" id="msg"></div></div>
</main>
<script>
const $=id=>document.getElementById(id);
const esc=t=>String(t).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
const MON=['Jan','Feb','Mar','Apr','May','Jun','Jul','Aug','Sep','Oct','Nov','Dec'];
const DAY=['Sun','Mon','Tue','Wed','Thu','Fri','Sat'];
let items=[];
function when(it){if(it.custom)return MON[it.m-1]+' '+it.d+' every year';
 const dt=new Date(it.y,it.m-1,it.d);return DAY[dt.getDay()]+', '+MON[it.m-1]+' '+it.d+(it.y!=new Date().getFullYear()?', '+it.y:'')}
function counter(i){const t=items[i].text||'';return t.length+'/40'+(t.length>30?' · may be cut short':'')}
function row(it,i){
 if(!it.custom)return `<div class="h ${it.on?'':'off'}" id="r${i}"><div class="top">
  <input type="checkbox" ${it.on?'checked':''} onchange="items[${i}].on=this.checked;draw()">
  <span class="nm">${esc(it.name)}</span><span class="dt">${when(it)}</span></div>
  <input class="txt" maxlength="40" value="${esc(it.text)}" placeholder="${esc(it.def)}" oninput="items[${i}].text=this.value;$('c${i}').textContent=counter(${i})">
  <div class="small"><span id="c${i}">${counter(i)}</span>${it.text!==it.def?`<a onclick="items[${i}].text=items[${i}].def;draw()">Reset text</a>`:''}</div></div>`;
 let mo='';MON.forEach((m,k)=>mo+=`<option value="${k+1}" ${it.m==k+1?'selected':''}>${m}</option>`);
 return `<div class="h cust ${it.on?'':'off'}"><div class="top">
  <input type="checkbox" ${it.on?'checked':''} onchange="items[${i}].on=this.checked;draw()">
  <input class="nm" maxlength="40" value="${esc(it.name)}" placeholder="Name (just for you)" oninput="items[${i}].name=this.value">
  <button onclick="items.splice(${i},1);draw()" title="Remove">✕</button></div>
  <div class="row"><select onchange="items[${i}].m=+this.value">${mo}</select>
  <input type="number" min="1" max="31" value="${it.d}" onchange="items[${i}].d=+this.value"></div>
  <input class="txt" maxlength="40" value="${esc(it.text)}" placeholder="What the top bar says" oninput="items[${i}].text=this.value;$('c${i}').textContent=counter(${i})">
  <div class="small"><span id="c${i}">${counter(i)}</span></div></div>`}
function tsel(){const cur=$('tsel').value;let o='';items.forEach((it,i)=>{if(it.custom&&!it.text)return;
 const y=it.custom?new Date().getFullYear():it.y;o+=`<option value="${y}-${it.m}-${it.d}">${esc(it.custom?(it.name||it.text):it.name)} (${MON[it.m-1]} ${it.d})</option>`});
 o+='<option value="pick">Another date…</option>';$('tsel').innerHTML=o;if(cur)$('tsel').value=cur}
async function tryIt(){let v=$('tsel').value;if(v==='pick'){v=$('tdate').value;if(!v){$('tmsg').textContent='Pick a date first.';return}}
 const [y,m,d]=v.split('-').map(Number);$('tmsg').textContent='Drawing…';
 const r=await fetch('/api/holidays/test',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({y,m,d})});
 const j=await r.json().catch(()=>({error:'No answer'}));
 $('tmsg').textContent=j.ok?(j.text?'Showing: "'+j.text+'"':'No holiday on that date: the top bar is empty.'):(j.error||'Failed')}
async function tryClear(){await fetch('/api/holidays/test',{method:'POST',headers:{'Content-Type':'application/json'},body:'{"clear":true}'});$('tmsg').textContent='Back to the setup screen.'}
function draw(){let a='',b='';items.forEach((it,i)=>{if(it.custom)b+=row(it,i);else a+=row(it,i)});
 $('std').innerHTML=a;$('cus').innerHTML=b||'<div class="msg" style="color:var(--mut)">Birthdays, anniversaries, anything yearly.</div>'}
function addCustom(){if(items.filter(x=>x.custom).length>=30)return;const n=new Date();items.push({custom:true,name:'',text:'',m:n.getMonth()+1,d:n.getDate(),on:true});draw()}
async function load(){const r=await fetch('/api/holidays');const j=await r.json();items=j.items||[];draw();tsel()}
async function save(){
 for(const it of items)if(it.custom&&!it.text.trim()){$('msg').textContent='Give each of your dates some text for the top bar.';$('msg').className='msg bad';return}
 $('save').disabled=true;$('msg').textContent='Saving…';$('msg').className='msg';
 const r=await fetch('/api/holidays',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({items})});
 const j=await r.json().catch(()=>({error:'No answer'}));$('save').disabled=false;
 if(j.ok){$('msg').textContent='Saved.';$('msg').className='msg ok';load()}else{$('msg').textContent=j.error||'Could not save';$('msg').className='msg bad'}}
load();
</script></body></html>)rawliteral";
