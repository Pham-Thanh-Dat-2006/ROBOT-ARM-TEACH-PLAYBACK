#pragma once
#include <Arduino.h>

const char WEB_UI[] PROGMEM = R"HTML(<!doctype html>
<html lang="vi">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1">
<title>ArmTwin-6D — Điều khiển thủ công</title>
<style>
:root{
  --bg:#f4f7f5;--surface:#fff;--surface2:#f8faf9;--line:#d5dfd9;
  --text:#132019;--muted:#55665d;--accent:#0f766e;--accent-soft:#e6f4f1;
  --blue:#1d4ed8;--danger:#c81e1e;--danger-soft:#fef2f2;--warn:#b45309;
  --shadow:0 1px 2px rgba(15,32,24,.06),0 6px 16px rgba(15,32,24,.04);
}
*{box-sizing:border-box}
body{
  margin:0;color:var(--text);background:var(--bg);
  font-family:"Segoe UI","Be Vietnam Pro",Roboto,"Noto Sans",system-ui,-apple-system,sans-serif;
  line-height:1.45;-webkit-font-smoothing:antialiased;
}
main{max-width:680px;margin:0 auto;padding:14px 12px 96px}
header{display:flex;justify-content:space-between;align-items:center;gap:10px;flex-wrap:wrap;margin-bottom:12px}
.brand h1{font-size:21px;margin:0;letter-spacing:-.02em}
.brand p{margin:2px 0 0;color:var(--muted);font-size:13px}
.badges{display:flex;gap:6px;flex-wrap:wrap}
.pill{
  display:inline-flex;align-items:center;gap:6px;padding:4px 10px;border-radius:999px;
  font-size:12.5px;font-weight:600;border:1px solid var(--line);background:var(--surface);color:var(--muted);
}
.pill::before{content:"";width:7px;height:7px;border-radius:50%;background:currentColor}
.pill.ok{color:var(--accent);border-color:#99d5cc;background:var(--accent-soft)}
.pill.warn{color:var(--warn);border-color:#fcd34d;background:#fffbeb}
.pill.bad{color:var(--danger);border-color:#fecaca;background:var(--danger-soft)}

#message{
  padding:10px 12px;border-radius:10px;margin:0 0 12px;font-size:13.5px;font-weight:500;
  background:var(--accent-soft);border:1px solid #b5dfd8;color:#0f4c46;
}
#message.error{background:var(--danger-soft);border-color:#fca5a5;color:#991b1b}

.card{
  background:var(--surface);border:1px solid var(--line);border-radius:14px;
  padding:14px;margin:0 0 12px;box-shadow:var(--shadow);
}
.card-head{display:flex;justify-content:space-between;align-items:center;gap:8px;margin-bottom:10px;flex-wrap:wrap}
h2{font-size:15.5px;margin:0;letter-spacing:-.01em}
.muted{color:var(--muted);font-size:13px;margin:0}
.hint{color:var(--muted);font-size:13px;margin:8px 0 0}
.row{display:flex;gap:8px;flex-wrap:wrap;align-items:center}

button{
  min-height:42px;padding:9px 14px;border-radius:10px;font:inherit;font-size:14px;font-weight:600;
  border:1px solid var(--line);background:var(--surface);color:var(--text);cursor:pointer;
  transition:background .12s,border-color .12s,transform .06s;touch-action:manipulation;
}
button:hover:not(:disabled){background:#f0f5f2;border-color:#b8c7be}
button:active:not(:disabled){transform:translateY(1px)}
button:disabled{opacity:.42;cursor:not-allowed}
button.primary{background:var(--accent);color:#fff;border-color:var(--accent)}
button.primary:hover:not(:disabled){background:#0d655e}
button.blue{background:var(--blue);color:#fff;border-color:var(--blue)}
button.blue:hover:not(:disabled){background:#1e40af}
button.danger{color:var(--danger);border-color:#fca5a5;background:#fff}
button.danger:hover:not(:disabled){background:var(--danger-soft)}

.check-box{
  display:flex;align-items:center;gap:10px;padding:9px 11px;border-radius:10px;
  background:var(--surface2);border:1px solid var(--line);cursor:pointer;font-size:14px;margin:8px 0 10px;
}
input[type=checkbox]{width:19px;height:19px;accent-color:var(--accent);cursor:pointer;flex:0 0 auto}

.axis{
  padding:12px;border:1px solid var(--line);border-radius:12px;background:var(--surface2);
  margin-bottom:10px;transition:border-color .15s,background .15s;
}
.axis:last-child{margin-bottom:0}
.axis.active-joint{border-color:#5bb8ad;background:#f2faf8}
.axis-top{display:flex;justify-content:space-between;align-items:baseline;gap:8px}
.axis-top strong{font-size:15.5px}
.axis-sub{display:block;color:var(--muted);font-size:12px;margin:2px 0 8px}
.readout{
  font-size:14px;font-weight:700;color:var(--accent);background:#fff;
  border:1px solid #cce6e1;border-radius:8px;padding:2px 9px;font-variant-numeric:tabular-nums;
}

input[type=range]{
  width:100%;height:34px;margin:2px 0 8px;accent-color:var(--accent);cursor:pointer;touch-action:pan-y;
}
.ctrl-line{display:grid;grid-template-columns:46px 1fr 46px auto;gap:7px;align-items:center}
.ctrl-line button{min-height:40px;padding:0;font-size:19px}
input[type=number]{
  width:100%;min-height:40px;padding:6px 8px;border:1px solid var(--line);border-radius:9px;
  font:inherit;font-size:15px;font-weight:600;text-align:center;background:#fff;
  font-variant-numeric:tabular-nums;
}
input[type=number]:focus{outline:2px solid var(--accent);outline-offset:-1px}
.unit{color:var(--muted);font-size:12.5px;min-width:30px;text-align:center}

.quick-grip{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-top:8px}
.quick-grip button{min-height:36px;font-size:13px;padding:6px 10px}
.fine-base{display:grid;grid-template-columns:repeat(4,1fr);gap:6px;margin-top:8px}
.fine-base button{min-height:36px;font-size:13px;padding:6px 4px}

.dock{
  position:fixed;left:0;right:0;bottom:0;z-index:20;
  background:rgba(255,255,255,.95);backdrop-filter:blur(8px);
  border-top:1px solid var(--line);padding:10px 14px;
  display:flex;justify-content:center;align-items:center;gap:12px;
}
.dock-inner{width:100%;max-width:680px;display:flex;justify-content:space-between;align-items:center;gap:10px}
.dock small{color:var(--muted);font-size:13px}
button.stop{
  background:var(--danger);color:#fff;border-color:var(--danger);min-height:46px;
  font-weight:800;font-size:15px;min-width:170px;letter-spacing:.3px;
}
button.stop:hover:not(:disabled){background:#a81818}
@media (max-width:520px){
  .row button{flex:1 1 46%}
  .dock small{display:none}
  button.stop{width:100%}
}
</style>
</head>
<body><main>
<header>
  <div class="brand">
    <h1>ArmTwin-6D · Manual</h1>
    <p>Điều khiển thủ công từng khớp qua Wi-Fi</p>
  </div>
  <div class="badges">
    <span id="mode" class="pill">Chưa kết nối</span>
    <span id="connection" class="pill">Đang tìm…</span>
  </div>
</header>

<div id="message" role="status" aria-live="polite">Kết nối Wi-Fi RobotArm-Teach (192.168.4.1) để điều khiển thủ công.</div>

<section class="card">
  <div class="card-head" style="margin-bottom:4px">
    <h2>Nguồn động cơ &amp; an toàn</h2>
    <span id="hardware" class="muted">Đang kiểm tra PCA9685…</span>
  </div>
  <p id="notice" class="muted" style="margin-bottom:4px" aria-live="polite"></p>
  <label class="check-box">
    <input type="checkbox" id="zero">
    <span>Tôi đã đặt đế tại mốc 0 và sẵn sàng bật động cơ.</span>
  </label>
  <div class="row">
    <button id="arm" class="primary" disabled>Bật điều khiển</button>
    <button id="start" class="blue" disabled>Về vị trí bắt đầu</button>
    <button id="resume" disabled>Mở khóa</button>
    <button id="release" class="danger" disabled>Nhả động cơ</button>
  </div>
  <p id="controlHint" class="hint">Đặt đế tại mốc 0, đánh dấu xác nhận rồi bấm Bật điều khiển.</p>
</section>

<section class="card">
  <div class="card-head">
    <h2>Điều khiển từng khớp</h2>
    <span class="muted">Kéo thanh trượt hoặc bấm − / ＋</span>
  </div>
  <div id="axes"></div>
</section>
</main>

<div class="dock">
  <div class="dock-inner">
    <small id="dockHint">Ngắt Wi-Fi RobotArm-Teach để quay về chế độ 3 nút bấm.</small>
    <button id="stop" class="stop">■ DỪNG KHẨN CẤP</button>
  </div>
</div>

<script>
'use strict';
const $ = id => document.getElementById(id);
let state = null, online = false, busy = false, pollRunning = false;
let shownPoseKey = null, activeAxis = -1;
let pendingAxis = -1, pendingVal = null, liveBusy = false, lastSendAt = 0, sendTimer = null;

function message(text, error = false) {
  $('message').textContent = text;
  $('message').classList.toggle('error', error);
}

async function request(path, data) {
  const abort = new AbortController();
  const timeout = setTimeout(() => abort.abort(), 4000);
  try {
    const options = {cache:'no-store', signal:abort.signal};
    if (data !== undefined) { options.method = 'POST'; options.body = new URLSearchParams(data); }
    const res = await fetch('/api/' + path, options);
    const out = await res.json();
    if (!res.ok) throw new Error(out.message || 'Lệnh thất bại.');
    return out;
  } finally { clearTimeout(timeout); }
}

function canMove() {
  return online && state && state.armed && !state.halted && !state.moving && !busy;
}

function queueSingleAxis(axis, value) {
  if (!canMove() || value === '' || !Number.isFinite(Number(value))) return;
  pendingAxis = axis;
  pendingVal = axis === 0 ? Math.round(Number(value)) : Math.round(Number(value) * 2) / 2;
  activeAxis = axis;
  highlightActive();
  const wait = Math.max(0, 65 - (Date.now() - lastSendAt));
  if (!sendTimer) {
    sendTimer = setTimeout(() => { sendTimer = null; flushSingle(); }, wait);
  }
}

async function flushSingle() {
  if (liveBusy || pendingAxis < 0 || pendingVal === null || !state) return;
  const ax = pendingAxis, val = pendingVal;
  pendingAxis = -1; pendingVal = null;
  liveBusy = true;
  lastSendAt = Date.now();
  const data = {mask: (1 << ax), epoch: state.epoch};
  data['a' + ax] = val;
  try {
    await request('live', data);
  } catch (e) {
    message(e.message, true);
  } finally {
    liveBusy = false;
    if (pendingAxis >= 0) flushSingle();
  }
}

function highlightActive() {
  [...$('axes').children].forEach((row, i) => row.classList.toggle('active-joint', i === activeAxis));
}

function updateButtons() {
  const idle = online && state && !state.moving && !state.following && !busy;
  $('arm').disabled = !idle || state.armed || !state.pca || !$('zero').checked;
  $('resume').disabled = !idle || !state.armed || !state.halted || !state.pca;
  $('start').disabled = !idle || !state.armed || state.halted;
  $('release').disabled = !online || !state || !state.armed || busy;
  $('controlHint').textContent = !online ? 'Đang chờ kết nối ESP32…'
    : !state.pca ? 'Lỗi mạch PCA9685 — kiểm tra dây I2C và nguồn.'
    : !state.armed ? 'Đặt đế tại mốc 0, đánh dấu xác nhận rồi bấm Bật điều khiển.'
    : state.halted ? 'Robot đang bị khóa dừng. Bấm Mở khóa để điều khiển tiếp.'
    : state.moving ? 'Robot đang lướt về vị trí bắt đầu…'
    : 'Sẵn sàng: kéo thanh trượt hoặc bấm − / ＋ để chỉnh từng khớp.';
  const ok = canMove();
  document.querySelectorAll('.axis input,.axis button').forEach(el => el.disabled = !ok);
}

function buildAxes(s) {
  const list = [
    {name:'Đế xoay', sub:'NEMA17 · 1 xung = 0.4° (900 xung = 360°)', min:s.baseMin, max:s.baseMax, value:s.base, unit:'xung', step:3, fineStep:1},
    ...s.servos.map((x, idx) => ({
      name:x.name, sub:'Servo ' + (idx + 1) + ' · Kênh PCA #' + (x.channel ?? idx),
      min:x.min, max:x.max, value:x.value, unit:'°', step:2, fineStep:0.5
    }))
  ];
  $('axes').replaceChildren();
  list.forEach((axis, i) => {
    const row = document.createElement('div');
    row.className = 'axis';
    const isBase = (i === 0);
    const isGrip = (i === list.length - 1);
    const fineHtml = isBase
      ? '<div class="fine-base"><button data-d="-5" type="button">−5 (−2°)</button><button data-d="-1" type="button">−1 (−0.4°)</button><button data-d="1" type="button">＋1 (＋0.4°)</button><button data-d="5" type="button">＋5 (＋2°)</button></div>'
      : isGrip
        ? '<div class="fine-base"><button class="g-open" type="button">Mở (10°)</button><button data-d="-1" type="button">−1°</button><button data-d="1" type="button">＋1°</button><button class="g-close primary" type="button">Đóng (180°)</button></div>'
        : '<div class="fine-base"><button data-d="-5" type="button">−5°</button><button data-d="-0.5" type="button">−0.5°</button><button data-d="0.5" type="button">＋0.5°</button><button data-d="5" type="button">＋5°</button></div>';
    row.innerHTML =
      '<div class="axis-top"><strong></strong><span class="readout"></span></div>' +
      '<span class="axis-sub"></span>' +
      '<input type="range">' +
      '<div class="ctrl-line">' +
        '<button class="minus" type="button">−</button>' +
        '<input type="number" required>' +
        '<button class="plus" type="button">＋</button>' +
        '<span class="unit"></span>' +
      '</div>' + fineHtml;

    row.querySelector('strong').textContent = axis.name;
    row.querySelector('.axis-sub').textContent = axis.sub;
    row.querySelector('.unit').textContent = axis.unit;

    const slider = row.querySelector('[type=range]');
    const number = row.querySelector('[type=number]');
    [slider, number].forEach(el => {
      el.min = axis.min; el.max = axis.max; el.step = axis.fineStep;
      el.value = isBase ? Math.round(axis.value) : Number(axis.value).toFixed(1);
    });

    const applyVal = v => {
      const raw = Math.max(axis.min, Math.min(axis.max, Number(v)));
      if (!Number.isFinite(raw)) return;
      const snapped = isBase ? Math.round(raw) : Math.round(raw * 2) / 2;
      slider.value = number.value = snapped;
      queueSingleAxis(i, snapped);
    };

    slider.addEventListener('input', () => { number.value = slider.value; queueSingleAxis(i, slider.value); });
    number.addEventListener('change', () => applyVal(number.value));
    row.querySelector('.minus').onclick = () => applyVal(Number(number.value) - axis.step);
    row.querySelector('.plus').onclick = () => applyVal(Number(number.value) + axis.step);
    row.querySelectorAll('.fine-base button[data-d]').forEach(b => {
      b.onclick = () => applyVal(Number(number.value) + Number(b.dataset.d));
    });
    if (isGrip) {
      row.querySelector('.g-open').onclick = () => applyVal(10);
      row.querySelector('.g-close').onclick = () => applyVal(180);
    }
    $('axes').appendChild(row);
  });
}

function syncTargets(s) {
  [...$('axes').children].forEach((row, i) => {
    const raw = i === 0 ? (s.targetBase ?? s.base) : (s.servos[i - 1].target ?? s.servos[i - 1].value);
    const val = i === 0 ? Math.round(raw) : Math.round(Number(raw) * 2) / 2;
    row.querySelector('[type=range]').value = val;
    row.querySelector('[type=number]').value = val;
  });
}

function render(s) {
  if (!$('axes').children.length) buildAxes(s);
  const poseKey = String(s.epoch) + ':' + String(s.poseRevision) + ':' + String(s.armed);
  if (shownPoseKey !== poseKey) {
    syncTargets(s);
    shownPoseKey = poseKey;
  }
  const m = $('mode');
  m.textContent = s.halted ? 'Đã dừng' : s.moving ? 'Đang về gốc' : s.following ? 'Đang chạy khớp' : s.armed ? 'Sẵn sàng' : 'Đang nhả lực';
  m.className = 'pill ' + (s.halted ? 'bad' : s.armed ? 'ok' : 'warn');
  $('hardware').textContent = s.pca ? 'PCA9685: OK' : 'PCA9685: LỖI';
  $('notice').textContent = s.notice || '';

  [...$('axes').children].forEach((row, i) => {
    const cur = i === 0 ? (s.base + ' xung (' + (s.base * 0.4).toFixed(1) + '°)') : (Number(s.servos[i - 1].value).toFixed(1) + '°');
    row.querySelector('.readout').textContent = cur;
  });
  updateButtons();
}

async function poll() {
  if (pollRunning) return;
  pollRunning = true;
  try {
    state = await request('status');
    online = true;
    $('connection').textContent = 'Đã kết nối';
    $('connection').className = 'pill ok';
    render(state);
  } catch {
    online = false;
    $('connection').textContent = 'Mất kết nối';
    $('connection').className = 'pill bad';
    updateButtons();
  } finally {
    pollRunning = false;
  }
}

async function act(path, data = {}) {
  busy = true;
  pendingAxis = -1; pendingVal = null;
  if (state && path !== 'stop' && path !== 'release') data.epoch = state.epoch;
  updateButtons();
  try {
    const out = await request(path, data);
    message(out.message || 'OK');
  } catch (e) {
    message(e.message, true);
  } finally {
    busy = false;
    await poll();
  }
}

$('zero').onchange = updateButtons;
$('arm').onclick = () => act('arm', {zeroConfirmed: $('zero').checked ? 1 : 0});
$('start').onclick = () => act('start');
$('resume').onclick = () => act('resume');
$('release').onclick = () => act('release');
$('stop').onclick = () => act('stop');

poll();
setInterval(poll, 350);
</script>
</body></html>)HTML";
