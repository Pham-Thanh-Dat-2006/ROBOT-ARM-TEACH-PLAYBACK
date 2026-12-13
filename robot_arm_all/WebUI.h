#pragma once
#include <Arduino.h>

// Self-contained page: no CDN, internet connection, SD card or filesystem upload.
const char WEB_UI[] PROGMEM = R"ROBOTHTML(
<!doctype html>
<html lang="vi">
<head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1">
<title>Robot Arm · Điều khiển</title>
<style>
:root{
  color-scheme:dark;
  --bg:#0d1117;--card:#161b22;--card2:#1c232d;--line:#2d3748;
  --ink:#f0f6fc;--muted:#9aa5b1;
  --green:#3fb950;--green-bg:#163120;--green-ink:#0b1f12;
  --blue:#58a6ff;--blue-bg:#132840;--blue-ink:#09192b;
  --red:#f85149;--red-bg:#3b1819;
  --amber:#d29922;
  --r:14px;
}
*{box-sizing:border-box}
html,body{margin:0;background:var(--bg);color:var(--ink);font:15px/1.5 -apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,"Helvetica Neue",Arial,sans-serif;-webkit-font-smoothing:antialiased}
main{max-width:1180px;margin:0 auto;padding:16px 16px 110px}
header{display:flex;justify-content:space-between;align-items:center;gap:12px;flex-wrap:wrap;margin-bottom:14px;padding-bottom:12px;border-bottom:1px solid var(--line)}
.brand h1{font-size:22px;font-weight:700;margin:0;letter-spacing:-.2px}
.brand p{margin:2px 0 0;font-size:13px;color:var(--muted)}
.badges{display:flex;gap:8px;align-items:center;flex-wrap:wrap}
.pill{display:inline-flex;align-items:center;gap:6px;padding:6px 12px;border-radius:999px;background:var(--card2);border:1px solid var(--line);font-size:13px;font-weight:600;white-space:nowrap}
.pill.online{background:var(--green-bg);border-color:#2ea04366;color:#7ee787}
.pill.mode-run{background:var(--blue-bg);border-color:#58a6ff66;color:#a5d6ff}
.pill.mode-stop{background:var(--red-bg);border-color:#f8514966;color:#ffa198}
.grid{display:grid;grid-template-columns:minmax(0,1.65fr) minmax(300px,1fr);gap:14px;align-items:start}
.grid>div{min-width:0}
.card{background:var(--card);border:1px solid var(--line);border-radius:var(--r);padding:16px;margin-bottom:14px}
.card-head{display:flex;justify-content:space-between;align-items:center;gap:10px;flex-wrap:wrap;margin-bottom:10px}
h2{font-size:16px;font-weight:700;margin:0}
p{margin:6px 0}
.muted,small{color:var(--muted);font-size:13px}
.row{display:flex;gap:8px;align-items:center;flex-wrap:wrap}
.spread{justify-content:space-between}

button,input{font:inherit}
button{
  border:1px solid var(--line);background:var(--card2);color:var(--ink);
  border-radius:10px;padding:9px 14px;cursor:pointer;min-height:42px;
  font-weight:600;font-size:14px;transition:background .12s,border-color .12s,transform .06s;
  touch-action:manipulation;
}
button:hover:not(:disabled){background:#26303d;border-color:#445266}
button:active:not(:disabled){transform:scale(.98)}
button.primary{background:var(--green);color:var(--green-ink);border-color:var(--green)}
button.primary:hover:not(:disabled){background:#56d364}
button.blue{background:var(--blue);color:var(--blue-ink);border-color:var(--blue)}
button.blue:hover:not(:disabled){background:#79c0ff}
button.danger{background:var(--red-bg);border-color:#f8514955;color:#ffa198}
button.danger:hover:not(:disabled){background:#4f1e20}
button.ghost{background:transparent;border-color:var(--line);color:var(--muted);font-weight:500}
button:disabled,input:disabled{opacity:.38;cursor:not-allowed}
button:focus-visible,input:focus-visible{outline:2px solid var(--blue);outline-offset:2px}

input[type=checkbox]{width:18px;height:18px;accent-color:var(--green);cursor:pointer;flex:none}
input[type=number]{
  background:#0d1117;color:var(--ink);border:1px solid var(--line);
  border-radius:8px;padding:7px 8px;min-height:40px;font-size:15px;
  font-variant-numeric:tabular-nums;text-align:center;
}

.status-bar{display:flex;flex-direction:column;gap:10px}
.check-box{
  display:flex;align-items:center;gap:10px;padding:10px 12px;
  background:var(--card2);border:1px solid var(--line);border-radius:10px;cursor:pointer;font-size:14px;
}
.hint{font-size:13px;color:#79c0ff;margin:4px 0 0}
#notice{font-size:14px;color:var(--ink);margin:0}
#message{
  padding:10px 14px;border-radius:10px;background:var(--green-bg);
  border:1px solid #2ea04344;color:#7ee787;font-size:13.5px;margin-bottom:14px;
}
#message.error{background:var(--red-bg);border-color:#f8514955;color:#ffa198}

.live-banner{
  display:flex;align-items:center;justify-content:space-between;gap:10px;
  padding:11px 14px;border-radius:11px;margin:8px 0 12px;cursor:pointer;
  background:var(--green-bg);border:1px solid #2ea04366;
}
.live-banner.off{background:var(--card2);border-color:var(--line)}
.live-banner strong{display:block;font-size:14px;color:var(--ink)}
.live-banner span{display:block;font-size:12.5px;color:var(--muted)}

.toolbar{display:flex;gap:6px;flex-wrap:wrap;margin-bottom:12px}
.toolbar button{min-height:34px;padding:5px 10px;font-size:12.5px;font-weight:500}

#axes{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px}
.axis{
  padding:13px;border:1px solid var(--line);border-radius:12px;
  background:var(--card2);min-width:0;display:flex;flex-direction:column;gap:8px;
}
.axis.selected{border-color:#2ea04388}
.axis-top{display:flex;justify-content:space-between;align-items:center;gap:8px}
.joint-select{display:flex;align-items:center;gap:8px;cursor:pointer;min-width:0}
.joint-select strong{font-size:15px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.axis small{display:block;font-size:11.5px;color:var(--muted);margin-top:-4px}
.readout{
  font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;
  font-size:15px;font-weight:700;color:#7ee787;
  background:#0d1117;border:1px solid var(--line);padding:3px 9px;border-radius:8px;
  white-space:nowrap;font-variant-numeric:tabular-nums;
}

.axis input[type=range]{
  -webkit-appearance:none;appearance:none;width:100%;height:10px;
  border-radius:999px;background:#0d1117;border:1px solid var(--line);
  margin:6px 0;outline:none;cursor:pointer;
}
.axis input[type=range]::-webkit-slider-thumb{
  -webkit-appearance:none;appearance:none;width:26px;height:26px;border-radius:50%;
  background:var(--green);border:3px solid #0d1117;box-shadow:0 0 0 1px #3fb95088;cursor:pointer;
}
.axis input[type=range]::-moz-range-thumb{
  width:26px;height:26px;border-radius:50%;
  background:var(--green);border:3px solid #0d1117;box-shadow:0 0 0 1px #3fb95088;cursor:pointer;
}

.target-line{display:grid;grid-template-columns:44px 1fr 44px auto;gap:6px;align-items:center}
.target-line button{padding:0;min-height:40px;font-size:18px;font-weight:700}
.target-line input{width:100%;min-width:0}
.target-line .unit{font-size:13px;color:var(--muted);padding-left:2px;min-width:26px}
.axis .run-axis{width:100%;min-height:34px;padding:5px 10px;font-size:12.5px;background:transparent;color:var(--muted)}

.time{display:grid;grid-template-columns:1fr 1fr;gap:10px;margin-bottom:10px}
.time label{display:flex;flex-direction:column;gap:4px;font-size:13px;color:var(--muted)}
.time input{width:100%;font-size:17px;font-weight:600}
.full{width:100%}

#points{max-height:300px;overflow-y:auto;margin:10px 0}
.point{padding:10px;border:1px solid var(--line);border-radius:10px;background:var(--card2);margin-bottom:8px}
.point.active{background:var(--green-bg);border-color:var(--green)}
.point p{margin:4px 0 2px;font-size:13px;font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace}
.point .delete{min-height:30px;padding:4px 10px;font-size:12px}
.empty{text-align:center;padding:20px 10px;color:var(--muted);font-size:13.5px}

details{margin-top:8px}
summary{cursor:pointer;color:var(--muted);font-size:13px;user-select:none}
.note{padding:10px 12px;border-left:3px solid var(--blue);background:var(--blue-bg);border-radius:0 8px 8px 0;font-size:13px;margin:8px 0;color:#c9e1ff}

.dock{
  position:fixed;bottom:0;left:0;right:0;z-index:10;
  background:#0d1117ee;backdrop-filter:blur(8px);
  border-top:1px solid var(--line);padding:10px 16px;
  display:flex;justify-content:center;align-items:center;gap:10px;
}
.dock .group-run{min-width:200px}
.dock .stop{
  background:var(--red);border-color:var(--red);color:#fff;
  font-weight:800;font-size:15px;min-width:190px;letter-spacing:.3px;
}
.dock .stop:hover:not(:disabled){background:#ff6b63}

@media(max-width:920px){.grid{grid-template-columns:1fr}}
@media(max-width:560px){
  main{padding:12px 10px 96px}
  #axes{grid-template-columns:1fr}
  .card{padding:13px}
  .dock{padding:8px 10px}
  .dock small{display:none}
  .dock .group-run,.dock .stop{min-width:0;flex:1;padding:10px 8px;font-size:14px}
}
</style>
</head>
<body><main>
<header>
  <div class="brand">
    <h1>Robot Arm 6 trục</h1>
    <p>Điều khiển trực tiếp &amp; Teach / Playback</p>
  </div>
  <div class="badges">
    <span id="mode" class="pill">Chưa có dữ liệu</span>
    <span id="connection" class="pill">Đang kết nối…</span>
  </div>
</header>

<div id="message" role="status" aria-live="polite">Kết nối Wi‑Fi RobotArm-Teach và mở trang này trên một thiết bị điều khiển.</div>

<section class="card status-bar">
  <div class="card-head" style="margin-bottom:0">
    <h2>Trạng thái &amp; nguồn động cơ</h2>
    <span id="hardware" class="muted">Đang kiểm tra PCA9685…</span>
  </div>
  <p id="notice" aria-live="polite"></p>
  <label class="check-box"><input type="checkbox" id="zero"><span>Tôi đã đặt đế tại mốc 0 và sẵn sàng bật động cơ.</span></label>
  <div class="row">
    <button id="arm" class="primary" disabled>Bật điều khiển</button>
    <button id="start" class="blue" disabled>Về vị trí bắt đầu</button>
    <button id="resume" disabled>Mở khóa sau dừng</button>
    <button id="release" class="danger" disabled>Nhả động cơ</button>
  </div>
  <p id="controlHint" class="hint">Đặt đế tại mốc 0, đánh dấu xác nhận rồi bấm Bật điều khiển.</p>
  <details>
    <summary>Hướng dẫn an toàn &amp; thông số</summary>
    <div class="note" id="startNote">Bật điều khiển sẽ đưa servo về góc khởi tạo; đỡ tay robot trước khi bật.</div>
    <p class="muted">Về vị trí bắt đầu đưa đế về 0 và 5 servo về góc khởi tạo (không tự tìm mốc cơ khí). Giữ trang mở khi chạy — mất kết nối quá 3 giây robot tự khóa.</p>
  </details>
</section>

<div class="grid">
  <div>
    <section class="card">
      <div class="card-head">
        <h2>Điều khiển các khớp</h2>
        <span id="selectedCount" class="pill">0 khớp được chọn</span>
      </div>
      <label class="live-banner" id="liveBox">
        <div class="row" style="gap:10px;flex-wrap:nowrap">
          <input type="checkbox" id="liveMode" checked>
          <div>
            <strong>Điều khiển trực tiếp</strong>
            <span>Kéo thanh trượt hoặc bấm − / ＋ là robot chạy theo ngay</span>
          </div>
        </div>
      </label>
      <div class="toolbar">
        <button id="selectAll" class="ghost" disabled>Chọn cả 6</button>
        <button id="selectServos" class="ghost" disabled>Chỉ 5 servo</button>
        <button id="selectNone" class="ghost" disabled>Bỏ chọn</button>
        <button id="resetTargets" class="ghost" disabled>Lấy vị trí hiện tại</button>
      </div>
      <div id="axes"></div>
    </section>
  </div>

  <div>
    <section class="card">
      <div class="card-head">
        <h2>Ghi tư thế (Teach)</h2>
      </div>
      <div class="time">
        <label>Di chuyển (giây)<input id="moveMs" type="number" min="0.5" max="30" step="0.1" value="2" required></label>
        <label>Chờ tại điểm (giây)<input id="holdMs" type="number" min="0" max="30" step="0.1" value="0.5" required></label>
      </div>
      <button id="record" class="primary full" disabled>＋ Ghi tư thế hiện tại</button>
      <small style="display:block;margin-top:6px">Đợi robot đứng yên rồi bấm ghi. Lưu toàn bộ cả 6 trục.</small>
    </section>

    <section class="card">
      <div class="card-head">
        <h2>Chuỗi đã dạy (Playback)</h2>
        <span id="count" class="pill">0 / 60</span>
      </div>
      <div class="row">
        <button id="play" class="blue" disabled>▶ Chạy chuỗi</button>
        <label class="row" style="cursor:pointer"><input id="repeat" type="checkbox"> Lặp lại</label>
      </div>
      <div id="points"><p class="empty">Chưa có điểm nào. Điều khiển robot rồi bấm Ghi tư thế.</p></div>
      <p id="saveState" class="muted"></p>
      <div class="row">
        <button id="save" disabled>Lưu bộ nhớ</button>
        <button id="load" disabled>Nạp đã lưu</button>
        <button id="clear" class="danger" disabled>Xóa chuỗi</button>
      </div>
    </section>
  </div>
</div>
</main>

<div class="dock">
  <small id="dockHint">Chọn khớp để chạy cùng nhau</small>
  <button id="moveGroup" class="blue group-run" disabled>▶ Chạy nhóm</button>
  <button id="stop" class="stop">■ DỪNG</button>
</div>

<script>
'use strict';
const $ = id => document.getElementById(id);
let state = null, online = false, busy = false, shownRevision = -1, pointRows = [], pollRunning = false;
let commandGeneration = 0, shownPoseKey = null, forceTargetSync = false;
function message(text, error = false) { $('message').textContent = text; $('message').classList.toggle('error', error); }
async function request(path, data) {
  const abort = new AbortController();
  const timeout = setTimeout(() => abort.abort(), 4000);
  try {
    const options = {cache:'no-store', signal:abort.signal};
    if (data !== undefined) { options.method = 'POST'; options.body = new URLSearchParams(data); }
    const response = await fetch('/api/' + path, options);
    const result = await response.json();
    if (!response.ok) throw new Error(result.message || 'Lệnh thất bại.');
    return result;
  } finally { clearTimeout(timeout); }
}
function allowed() { return online && state && state.armed && !state.halted && !state.moving && !state.playing && !busy; }
function calm() { return allowed() && !state.following; }
let livePending = {}, liveBusy = false;
function liveSend(axis, value) {
  if (!$('liveMode').checked || !allowed() || value === '' || !Number.isFinite(Number(value))) return;
  livePending[axis] = Math.round(Number(value));
  flushLive();
}
async function flushLive() {
  if (liveBusy) return;
  const keys = Object.keys(livePending);
  if (!keys.length || !state) return;
  const data = {mask:0, epoch:state.epoch};
  keys.forEach(k => { data.mask |= 1 << k; data['a'+k] = livePending[k]; });
  livePending = {};
  liveBusy = true;
  try { await request('live', data); }
  catch(e) { message(e.message, true); }
  finally { liveBusy = false; if (Object.keys(livePending).length) flushLive(); }
}
function selectedCount() { return [...$('axes').children].filter(row=>row.querySelector('.select-axis').checked).length; }
function updateSelection() {
  const count = selectedCount();
  [...$('axes').children].forEach(row=>row.classList.toggle('selected',row.querySelector('.select-axis').checked));
  $('selectedCount').textContent=count+' khớp được chọn';
  $('moveGroup').textContent='▶ Chạy nhóm ('+count+')';
  $('dockHint').textContent=count ? 'Khớp bỏ chọn giữ nguyên vị trí' : 'Tích chọn ít nhất một khớp';
  controls();
}
function selectAxes(mode) {
  if(!allowed()) return;
  [...$('axes').children].forEach((row,i)=>row.querySelector('.select-axis').checked=mode==='all'||(mode==='servos'&&i>0));
  updateSelection();
}
function controls() {
  const idle = online && state && !state.moving && !state.playing && !state.following && !busy;
  if ($('liveBox')) $('liveBox').classList.toggle('off', !$('liveMode').checked);
  $('arm').disabled = !idle || state.armed || !state.pca || !$('zero').checked;
  $('resume').disabled = !idle || !state.armed || !state.halted || !state.pca;
  $('start').disabled = !calm();
  $('release').disabled = !online || !state || !state.armed || busy;
  $('record').disabled = !calm() || state.pointCount >= state.maxPoints;
  $('play').disabled = !calm() || !state.pointCount;
  $('save').disabled = !idle || !state.storage;
  $('load').disabled = !idle || !state.storage;
  $('clear').disabled = !idle || !state.pointCount;
  $('repeat').disabled = !idle;
  $('moveGroup').disabled = !calm() || selectedCount()===0;
  ['selectAll','selectServos','selectNone','resetTargets','moveMs','holdMs'].forEach(id=>$(id).disabled=!calm());
  $('controlHint').textContent = !online ? 'Đang chờ kết nối ESP32…' : !state.pca ? 'Kiểm tra nguồn và dây PCA9685 trước khi bật.' : !state.armed ? 'Đặt đế tại mốc 0, đánh dấu xác nhận rồi bấm Bật điều khiển.' : state.halted ? 'Robot đã dừng. Bấm Mở khóa sau dừng để điều khiển tiếp.' : state.moving || state.playing ? 'Robot đang chạy. Có thể bấm DỪNG bất kỳ lúc nào.' : ($('liveMode').checked ? 'Sẵn sàng: kéo thanh trượt hoặc bấm −/＋ để điều khiển trực tiếp.' : 'Sẵn sàng: chọn khớp, chỉnh mục tiêu rồi bấm Chạy nhóm.');
  document.querySelectorAll('.axis button,.axis input').forEach(el => el.disabled = !allowed());
  document.querySelectorAll('.delete').forEach(el => el.disabled = !idle);
}
function buildAxes(s) {
  const list = [{name:'Đế xoay', min:s.baseMin, max:s.baseMax, value:s.base, unit:'xung'},
    ...s.servos.map(x => ({...x,unit:'°'}))];
  $('axes').replaceChildren();
  list.forEach((axis,i) => {
    const row = document.createElement('div'); row.className = 'axis';
    row.innerHTML = '<div class="axis-top"><label class="joint-select"><input class="select-axis" type="checkbox" checked><strong></strong></label><span class="readout"></span></div><small></small><input type="range"><div class="target-line"><button class="minus" type="button">−</button><input type="number" required><button class="plus" type="button">＋</button><span class="unit"></span></div><button class="run-axis" type="button">Chạy riêng khớp này</button>';
    row.querySelector('strong').textContent = axis.name;
    row.querySelector('small').textContent = i === 0 ? 'NEMA17 · Bước từ mốc 0' : 'Servo ' + i + ' · Kênh PCA9685 #' + (axis.channel ?? i-1);
    const slider = row.querySelector('[type=range]'), number = row.querySelector('[type=number]');
    const selected = row.querySelector('.select-axis');
    selected.setAttribute('aria-label','Chọn '+axis.name+' vào nhóm');
    selected.onchange=updateSelection;
    row.querySelector('.unit').textContent=axis.unit;
    row.querySelector('.readout').setAttribute('aria-label','Vị trí lệnh hiện tại');
    [slider,number].forEach(el => { el.min=axis.min; el.max=axis.max; el.step=1; el.value=Math.round(axis.value); el.setAttribute('aria-label',axis.name+' mục tiêu ('+axis.unit+')'); });
    slider.addEventListener('input',()=>{number.value=slider.value; liveSend(i,slider.value);});
    number.addEventListener('input',()=>slider.value=number.value);
    number.addEventListener('change',()=>liveSend(i,number.value));
    const bump = direction => {
      if(!allowed()) return;
      const current = number.value==='' ? axis.value : Number(number.value);
      const next = Math.round(Math.max(axis.min,Math.min(axis.max,current+direction*(i===0?10:5))));
      if(Number.isFinite(next)) { number.value=slider.value=next; liveSend(i,next); }
    };
    row.querySelector('.minus').setAttribute('aria-label','Giảm '+axis.name+(i===0?' 10 xung':' 5 độ'));
    row.querySelector('.plus').setAttribute('aria-label','Tăng '+axis.name+(i===0?' 10 xung':' 5 độ'));
    row.querySelector('.minus').onclick=()=>bump(-1);
    row.querySelector('.plus').onclick=()=>bump(1);
    row.querySelector('.run-axis').onclick = () => {
      if(!allowed()) return;
      if (!number.reportValidity()) return;
      const ms = readTime('moveMs'); if (ms === null) return;
      act('move',{axis:i,value:number.value,ms});
    };
    $('axes').appendChild(row);
  });
  updateSelection();
}
function collectGroup() {
  const ms=readTime('moveMs'); if(ms===null) return null;
  const data={mask:0,ms};
  const rows=[...$('axes').children];
  for(let i=0;i<rows.length;i++) {
    if(!rows[i].querySelector('.select-axis').checked) continue;
    const field=rows[i].querySelector('[type=number]');
    if(!field.reportValidity() || field.value==='' || !Number.isInteger(Number(field.value))) {
      message('Kiểm tra mục tiêu của các khớp được chọn.',true); return null;
    }
    data.mask |= 1<<i;
    data['a'+i]=Number(field.value);
  }
  if(!data.mask) {message('Hãy chọn ít nhất một khớp.',true); return null;}
  return data;
}
function syncTargets(s) {
  [...$('axes').children].forEach((row,i)=>{
    const value = Math.round(i === 0 ? (s.targetBase ?? s.base) : (s.servos[i-1].target ?? s.servos[i-1].value));
    row.querySelector('[type=range]').value = value;
    row.querySelector('[type=number]').value = value;
  });
}
function render(s) {
  if (!$('axes').children.length) buildAxes(s);
  const poseKey = String(s.epoch)+':'+String(s.poseRevision)+':'+String(s.armed);
  if (forceTargetSync || shownPoseKey !== poseKey) {
    syncTargets(s);
    shownPoseKey = poseKey;
    forceTargetSync = false;
  }
  $('connection').textContent = online ? '● Đã kết nối ESP32' : 'Mất kết nối';
  $('connection').classList.toggle('online',online);
  $('mode').textContent = !s.armed ? 'Chưa bật' : s.halted ? 'Đã dừng' : s.playing ? 'Playback · Điểm '+(s.playIndex+1) : (s.moving || s.following) ? 'Đang chạy' : 'Sẵn sàng';
  $('mode').classList.toggle('mode-run', Boolean(s.armed && !s.halted && (s.playing || s.moving || s.following)));
  $('mode').classList.toggle('mode-stop', Boolean(s.halted));
  $('hardware').textContent = (s.pca ? 'PCA9685: OK' : 'PCA9685: Lỗi') + (s.storage ? ' · NVS: OK' : ' · NVS: Lỗi');
  $('notice').textContent = s.notice;
  $('startNote').textContent = 'Đặt đế tại mốc 0. Bật điều khiển sẽ đưa 5 servo về '+s.servos.map(x=>x.start+'°').join(' / ')+'. Đỡ tay robot trước khi bật hoặc nhả động cơ.';
  [...$('axes').children].forEach((row,i)=>row.querySelector('.readout').textContent = i===0 ? s.base+' xung' : s.servos[i-1].value.toFixed(1)+'°');
  $('count').textContent = s.pointCount+' / '+s.maxPoints;
  $('saveState').textContent = s.dirty ? 'Có thay đổi chưa lưu vào bộ nhớ.' : 'Đã đồng bộ. Bấm Nạp đã lưu để lấy chuỗi sau khi bật nguồn.';
  pointRows.forEach((row,i)=>row.classList.toggle('active',s.playing && s.playIndex===i));
  controls();
}
async function refreshPoints(revision) {
  const points = await request('points');
  $('points').replaceChildren(); pointRows = [];
  if (!points.length) { const p=document.createElement('p'); p.className='empty'; p.textContent='Chưa có điểm nào. Điều khiển robot rồi bấm Ghi tư thế.'; $('points').appendChild(p); }
  points.forEach((p,i)=>{
    const row = document.createElement('div'); row.className='point';
    const top=document.createElement('div'); top.className='row spread';
    const title=document.createElement('strong'); title.textContent='Điểm '+(i+1);
    const remove=document.createElement('button'); remove.className='delete danger'; remove.textContent='Xóa'; remove.setAttribute('aria-label','Xóa điểm '+(i+1)); remove.onclick=()=>act('delete',{index:i});
    top.append(title,remove);
    const values=document.createElement('p'); values.textContent='Đế '+p.base+' · '+p.servo.map(x=>x+'°').join(' / ');
    const timing=document.createElement('small'); timing.textContent='Chạy: '+(p.moveMs/1000)+'s · Chờ: '+(p.holdMs/1000)+'s';
    row.append(top,values,timing); $('points').appendChild(row); pointRows.push(row);
  });
  shownRevision=revision;
}
async function poll() {
  if (pollRunning) return;
  pollRunning=true;
  try {
    state = await request('status'); online=true;
    if (state.revision !== shownRevision) await refreshPoints(state.revision);
    render(state);
  } catch(e) {
    online=false;
    $('connection').textContent='Mất kết nối'; $('connection').classList.remove('online');
    controls(); message('Không liên lạc được ESP32. Kiểm tra Wi‑Fi; robot sẽ khóa khi hết thời gian liên lạc.',true);
  } finally { pollRunning=false; }
}
async function act(path,data={}) {
  if (busy) return;
  busy=true; const generation=++commandGeneration; controls();
  try {
    const result=await request(path,{...data,epoch:state ? state.epoch : -1});
    if(generation===commandGeneration) {
      if (['arm','start','move','move-group','play','release'].includes(path)) forceTargetSync=true;
      message(result.message);
    }
  }
  catch(e) { if(generation===commandGeneration) message(e.message,true); }
  finally { busy=false; await poll(); controls(); }
}
function readTime(id) { const el=$(id); if(!el.reportValidity() || el.value==='') return null; return Math.round(Number(el.value)*1000); }
$('selectAll').onclick=()=>selectAxes('all');
$('selectServos').onclick=()=>selectAxes('servos');
$('selectNone').onclick=()=>selectAxes('none');
$('resetTargets').onclick=()=>{if(allowed()) syncTargets(state);};
$('moveGroup').onclick=()=>{if(!allowed()) return; const data=collectGroup();if(data)act('move-group',data);};
$('zero').onchange=controls;
$('liveMode').onchange=controls;
$('arm').onclick=()=>act('arm',{zeroConfirmed:1});
$('start').onclick=()=>act('start');
$('resume').onclick=()=>act('resume');
$('release').onclick=()=>{if(confirm('Bạn đã đỡ tay robot? Nhả động cơ có thể làm tay rơi và mất mốc đế.')) { $('zero').checked=false; act('release'); }};
$('record').onclick=()=>{const ms=readTime('moveMs'),hold=readTime('holdMs');if(ms!==null&&hold!==null)act('record',{ms,hold});};
$('play').onclick=()=>act('play',{loop:$('repeat').checked?1:0});
$('save').onclick=()=>act('save');
$('load').onclick=()=>{if(!state.dirty||confirm('Nạp sẽ thay danh sách chưa lưu hiện tại. Tiếp tục?'))act('load');};
$('clear').onclick=()=>{if(confirm('Xóa toàn bộ điểm trong danh sách hiện tại?'))act('clear');};
$('stop').onclick=async()=>{
  ++commandGeneration;
  if(state) {state.halted=true;state.moving=false;state.playing=false;state.following=false;} controls();
  try {const result=await request('stop',{});message(result.message);}
  catch(e) {message('Không gửi được DỪNG. Dùng nút ngắt điện phần cứng nếu cần.',true);}
  await poll();
};
setInterval(poll,500); poll();
</script></body></html>
)ROBOTHTML";
