#pragma once
#include <Arduino.h>

// Self-contained page: no CDN, internet connection, SD card or filesystem upload.
const char WEB_UI[] PROGMEM = R"ROBOTHTML(
<!doctype html>
<html lang="vi">
<head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Robot Arm · Teach & Playback</title>
<style>
:root{color-scheme:dark;--bg:#10151b;--card:#19222b;--line:#33424e;--muted:#a7b6c5;--ink:#edf4fa;--green:#a9efbf;--blue:#acd7ff}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--ink);font:15px/1.55 system-ui,sans-serif}
main{max-width:1280px;margin:auto;padding:28px 20px 130px}header{display:flex;justify-content:space-between;gap:20px;align-items:center;margin-bottom:24px}
h1{font-size:clamp(25px,4vw,36px);margin:4px 0}h2{font-size:19px;margin:0 0 12px}p{margin:8px 0}.eyebrow{color:var(--green);font-size:12px;letter-spacing:2px;text-transform:uppercase}
.muted,small{color:var(--muted)}.pill{padding:7px 12px;border-radius:30px;background:#253441;white-space:nowrap}.online{background:#214232;color:var(--green)}
.grid{display:grid;grid-template-columns:minmax(0,1.8fr) minmax(300px,1fr);gap:18px}.card{background:var(--card);border:1px solid var(--line);border-radius:16px;padding:20px;margin-bottom:18px}
.row{display:flex;gap:10px;align-items:center;flex-wrap:wrap}.spread{justify-content:space-between}.axis{padding:16px;border:1px solid var(--line);border-radius:12px;background:#111b24;min-width:0}.axis.selected{border-color:#5a9d76;background:#15271f}
.axis strong{font-size:16px}.axis small{display:block}.axis input[type=range]{width:100%;margin:15px 0;accent-color:var(--green)}
button,input{font:inherit}button{border:1px solid var(--line);background:#283746;color:var(--ink);border-radius:9px;padding:10px 14px;cursor:pointer;min-height:44px}
button.primary{background:var(--green);color:#10281a;border-color:var(--green);font-weight:700}button.blue{background:var(--blue);color:#102437;font-weight:700}
button:disabled,input:disabled{opacity:.4;cursor:not-allowed}button:focus-visible,input:focus-visible{outline:3px solid var(--blue);outline-offset:3px}
input[type=number]{background:#101820;color:var(--ink);border:1px solid var(--line);border-radius:8px;padding:9px;width:110px;min-height:44px}
input[type=checkbox]{width:18px;height:18px;accent-color:var(--green)}label{display:block}.time label{flex:1;min-width:140px}.time input{display:block;width:100%;margin:6px 0 12px}
.note{padding:12px;border-left:3px solid var(--blue);background:#172c3b;font-size:13px;margin:12px 0}.point{padding:12px 0;border-bottom:1px solid var(--line)}
.point.active{background:#243e32;border-radius:8px;padding:12px}.empty{text-align:center;padding:25px 10px;color:var(--muted)}
#message{margin:14px 0;color:var(--green);font-size:14px}#message.error{color:#ffb8ad}.dock{position:fixed;bottom:0;left:0;right:0;background:#10151bf5;border-top:1px solid var(--line);padding:12px 20px;display:flex;justify-content:center;align-items:center;gap:12px;z-index:5}
.stop{background:#e85c50;border-color:#e85c50;color:#fff;font-weight:800;min-width:190px}.danger{color:#ffb8ad}.full{width:100%}.readout{font-variant-numeric:tabular-nums}
#axes{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px;margin-top:16px}.joint-select{display:flex;align-items:center;gap:9px;cursor:pointer}.axis small{margin-top:8px;font-size:12px}.axis .readout{color:var(--green)}.target-line{display:flex;align-items:center;gap:6px}.target-line input{width:76px;min-width:0;flex:1}.target-line button{padding:8px 11px}.axis .run-axis{width:100%;margin-top:10px;background:transparent}.target-label{font-size:12px;color:var(--muted);margin-bottom:5px}.toolbar{padding:12px;background:#101820;border-radius:10px;margin:12px 0}.toolbar button{font-size:13px;padding:8px 10px}.workflow{display:flex;gap:8px;flex-wrap:wrap;margin:12px 0 20px;color:var(--muted);font-size:13px}.workflow span{background:#1b2934;padding:5px 10px;border-radius:6px}.workflow b{color:var(--green);margin-right:4px}details{margin-top:12px}summary{cursor:pointer;color:var(--muted);font-size:13px}.hint{font-size:13px;color:var(--blue);margin:10px 0}.dock .group-run{min-width:230px}.time input{font-size:20px}.point p{font-size:13px}.point .delete{font-size:12px;padding:6px 10px}.section-lead{color:var(--muted);font-size:14px}
.grid>div,header>div{min-width:0}
@media(max-width:960px){.grid{grid-template-columns:minmax(0,1fr)}.time label{min-width:120px}}
@media(max-width:540px){header{align-items:flex-start;flex-direction:column;gap:10px}#axes{grid-template-columns:1fr}.dock{padding:10px}.dock small{display:none}.dock .group-run,.dock .stop{min-width:0;flex:1;padding:10px 8px;font-size:14px}.card{padding:14px}main{padding:18px 12px 105px}.axis{padding:14px}.pill{font-size:13px}}
</style>
</head>
<body><main>
<header><div><div class="eyebrow">Robot arm / Teach & Playback</div><h1>Điều khiển tay robot</h1><p class="muted">Chọn khớp, đặt tư thế và cho robot chuyển động cùng lúc.</p></div><span id="connection" class="pill">Đang kết nối…</span></header>
<div class="workflow"><span><b>1</b> Bật điều khiển</span><span><b>2</b> Chọn & chỉnh khớp</span><span><b>3</b> Chạy nhóm</span><span><b>4</b> Ghi tư thế</span></div>
<section class="card">
<div class="row spread"><h2>Trạng thái robot</h2><span id="mode" class="pill">Chưa có dữ liệu</span></div>
<p id="notice" aria-live="polite"></p>
<label class="row"><input type="checkbox" id="zero"> Tôi đã đặt đế tại mốc 0 và sẵn sàng bật servo.</label>
<div class="row" style="margin-top:12px"><button id="arm" class="primary" disabled>Bật điều khiển</button><button id="start" class="blue" disabled>Về vị trí bắt đầu</button><button id="resume" disabled>Mở khóa sau dừng</button><button id="release" class="danger" disabled>Nhả động cơ</button></div>
<p id="controlHint" class="hint">Đặt đế tại mốc 0, đánh dấu xác nhận rồi bật điều khiển.</p>
<details><summary>Thông tin kết nối & vị trí bắt đầu</summary><p id="hardware" class="muted">Đang kiểm tra PCA9685…</p><div class="note" id="startNote">Bật điều khiển sẽ đưa servo về góc khởi tạo; đỡ tay robot trước khi bật.</div><p class="muted">Về vị trí bắt đầu đưa đế về 0 và servo về góc khởi tạo. Không tự tìm mốc cơ khí. Các giá trị hiển thị là vị trí lệnh, không phải góc đo từ cảm biến.</p></details>
</section>
<div id="message" role="status" aria-live="polite">Kết nối Wi‑Fi RobotArm-Teach và mở trang này trên một thiết bị điều khiển.</div>
<div class="grid"><div>
<section class="card"><div class="row spread"><h2>Chỉnh tư thế</h2><span id="selectedCount" class="pill">0 khớp được chọn</span></div><label class="row" style="margin:12px 0"><input type="checkbox" id="liveMode" checked> <b>Điều khiển trực tiếp</b>: kéo thanh trượt (hoặc bấm −/＋) là robot chạy theo ngay, không cần bấm Chạy.</label><p class="section-lead">Tắt chế độ trực tiếp nếu muốn đặt mục tiêu trước rồi tích chọn khớp và bấm <b>Chạy nhóm</b>.</p><div class="toolbar row"><button id="selectAll" disabled>Chọn cả 6</button><button id="selectServos" disabled>Chỉ 5 servo</button><button id="selectNone" disabled>Bỏ chọn</button><button id="resetTargets" disabled>Lấy vị trí hiện tại</button></div><div id="axes"></div></section>
</div><div>
<section class="card"><h2>Thời gian & ghi tư thế</h2><div class="row time">
<label>Di chuyển trong (giây)<input id="moveMs" type="number" min="0.5" max="30" step="0.1" value="2" required></label>
<label>Chờ tại điểm (giây)<input id="holdMs" type="number" min="0" max="30" step="0.1" value="0.5" required></label>
</div><p class="section-lead">Các khớp trong nhóm cùng bắt đầu và cùng kết thúc lệnh. Thời gian có thể dài hơn để giữ giới hạn tốc độ.</p><button id="record" class="primary full" disabled>＋ Ghi tư thế hiện tại</button><small>Chạy xong rồi ghi. Lưu góc cả 6 trục, không chỉ các khớp được chọn.</small></section>
<section class="card"><div class="row spread"><h2>Chuỗi đã dạy</h2><span id="count" class="muted">0 / 60</span></div>
<div class="row"><button id="play" class="blue" disabled>▶ Chạy chuỗi</button><label class="row"><input id="repeat" type="checkbox"> Lặp lại</label></div>
<div id="points"><p class="empty">Chưa có điểm. Điều khiển robot rồi ghi tư thế đầu tiên.</p></div>
<p id="saveState" class="muted"></p><div class="row"><button id="save" disabled>Lưu bộ nhớ</button><button id="load" disabled>Nạp đã lưu</button><button id="clear" class="danger" disabled>Xóa chuỗi</button></div>
</section>
<p class="muted">Giữ trang mở khi chạy. Mất liên lạc khoảng 3 giây sẽ khóa chuyển động, giữ lệnh tư thế. Nút dừng trên web không thay thế nút ngắt điện phần cứng.</p>
</div></div>
</main><div class="dock"><small id="dockHint">Chọn khớp để chạy cùng nhau</small><button id="moveGroup" class="blue group-run" disabled>▶ Chạy nhóm</button><button id="stop" class="stop">■ DỪNG</button></div>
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
// Calm: robot da dung han (khong chay nhom/playback va khong con bam theo muc tieu truc tiep).
function calm() { return allowed() && !state.following; }
let livePending = {}, liveBusy = false;
function liveSend(axis, value) {
  if (!$('liveMode').checked || !allowed() || value === '' || !Number.isFinite(Number(value))) return;
  livePending[axis] = Math.round(Number(value));
  flushLive();
}
async function flushLive() {
  if (liveBusy) return;  // Mot yeu cau tai mot thoi diem; gia tri moi nhat duoc gui sau.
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
  $('controlHint').textContent = !online ? 'Đang chờ kết nối ESP32…' : !state.pca ? 'Kiểm tra nguồn và dây PCA9685 trước khi bật.' : !state.armed ? 'Đặt đế tại mốc 0, đánh dấu xác nhận rồi bật điều khiển.' : state.halted ? 'Robot đã dừng. Bấm Mở khóa sau dừng để điều khiển tiếp.' : state.moving || state.playing ? 'Robot đang chạy. Có thể bấm DỪNG bất kỳ lúc nào.' : ($('liveMode').checked ? 'Sẵn sàng: kéo thanh trượt để điều khiển robot trực tiếp.' : 'Sẵn sàng: chọn khớp, chỉnh mục tiêu rồi bấm Chạy nhóm.');
  document.querySelectorAll('.axis button,.axis input').forEach(el => el.disabled = !allowed());
  document.querySelectorAll('.delete').forEach(el => el.disabled = !idle);
}
function buildAxes(s) {
  const list = [{name:'Đế xoay', min:s.baseMin, max:s.baseMax, value:s.base, unit:'xung'},
    ...s.servos.map(x => ({...x,unit:'°'}))];
  $('axes').replaceChildren();
  list.forEach((axis,i) => {
    const row = document.createElement('div'); row.className = 'axis';
    row.innerHTML = '<div class="row spread"><label class="joint-select"><input class="select-axis" type="checkbox" checked><strong></strong></label><span class="readout"></span></div><small></small><input type="range"><div class="target-label">Mục tiêu</div><div class="target-line"><button class="minus" type="button">−</button><input type="number" required><button class="plus" type="button">＋</button><span class="unit"></span></div><button class="run-axis" type="button">Chạy riêng khớp này</button>';
    row.querySelector('strong').textContent = axis.name;
    row.querySelector('small').textContent = i === 0 ? 'NEMA17 · Vị trí tuyệt đối từ mốc 0' : 'Servo ' + i + ' · PCA9685 kênh ' + (axis.channel ?? i-1);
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
  // Sync only on a robot command/state transition, NOT every heartbeat: keep idle edits.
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
  $('mode').textContent = !s.armed ? 'Chưa bật' : s.halted ? 'Đã khóa sau dừng' : s.playing ? 'Playback · Điểm '+(s.playIndex+1) : s.moving ? 'Đang di chuyển' : 'Sẵn sàng';
  $('hardware').textContent = (s.pca ? 'PCA9685: sẵn sàng' : 'PCA9685: lỗi kết nối') + (s.storage ? ' · Bộ nhớ: sẵn sàng' : ' · Bộ nhớ: lỗi');
  $('notice').textContent = s.notice;
  $('startNote').textContent = 'Đặt đế tại mốc 0 đã đánh dấu. Bật điều khiển sẽ đưa 5 servo về '+s.servos.map(x=>x.start+'°').join(' / ')+'. Đỡ tay robot trước khi bật hoặc nhả động cơ.';
  [...$('axes').children].forEach((row,i)=>row.querySelector('.readout').textContent = i===0 ? s.base+' xung' : s.servos[i-1].value.toFixed(1)+'°');
  $('count').textContent = s.pointCount+' / '+s.maxPoints;
  $('saveState').textContent = s.dirty ? 'Có thay đổi chưa lưu vào bộ nhớ.' : 'RAM không có thay đổi chưa lưu. Bấm Nạp đã lưu để lấy chuỗi sau khi bật nguồn.';
  pointRows.forEach((row,i)=>row.classList.toggle('active',s.playing && s.playIndex===i));
  controls();
}
async function refreshPoints(revision) {
  const points = await request('points');
  $('points').replaceChildren(); pointRows = [];
  if (!points.length) { const p=document.createElement('p'); p.className='empty'; p.textContent='Chưa có điểm. Điều khiển robot rồi ghi tư thế đầu tiên.'; $('points').appendChild(p); }
  points.forEach((p,i)=>{
    const row = document.createElement('div'); row.className='point';
    const top=document.createElement('div'); top.className='row spread';
    const title=document.createElement('strong'); title.textContent='Điểm '+(i+1);
    const remove=document.createElement('button'); remove.className='delete'; remove.textContent='Xóa'; remove.setAttribute('aria-label','Xóa điểm '+(i+1)); remove.onclick=()=>act('delete',{index:i});
    top.append(title,remove);
    const values=document.createElement('p'); values.textContent='Đế '+p.base+' xung · '+p.servo.map(x=>x+'°').join(' / ');
    const timing=document.createElement('small'); timing.textContent='Di chuyển: '+(p.moveMs/1000)+' giây · Chờ: '+(p.holdMs/1000)+' giây';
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
  // Never queue STOP behind an ordinary UI action.
  if(state) {state.halted=true;state.moving=false;state.playing=false;} controls();
  try {const result=await request('stop',{});message(result.message);}
  catch(e) {message('Không gửi được DỪNG. Dùng nút ngắt điện phần cứng nếu cần.',true);}
  await poll();
};
setInterval(poll,500); poll();
</script></body></html>
)ROBOTHTML";
