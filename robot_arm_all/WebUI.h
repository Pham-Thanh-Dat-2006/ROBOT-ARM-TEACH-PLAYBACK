#pragma once
#include <Arduino.h>

const char WEB_UI[] PROGMEM = R"HTML(<!doctype html>
<html lang="vi">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>ArmTwin-6D — Điều khiển thủ công</title>
<style>
:root{
  --bg:#f4f7f5;--surface:#fff;--surface2:#f8faf9;--line:#d5dfd9;
  --text:#132019;--muted:#55665d;--accent:#0f766e;--accent-soft:#e6f4f1;
  --blue:#1d4ed8;--danger:#c81e1e;--danger-soft:#fef2f2;--warn:#b45309;
  --shadow:0 1px 2px rgba(15,32,24,.06),0 6px 16px rgba(15,32,24,.04);
}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
body{
  margin:0;color:var(--text);background:var(--bg);
  font-family:"Segoe UI","Be Vietnam Pro",Roboto,"Noto Sans",system-ui,-apple-system,sans-serif;
  line-height:1.4;-webkit-font-smoothing:antialiased;
}
main{max-width:680px;margin:0 auto;padding:10px 10px 84px}
header{display:flex;justify-content:space-between;align-items:center;gap:8px;flex-wrap:wrap;margin-bottom:8px}
.brand h1{font-size:19px;margin:0;letter-spacing:-.02em}
.badges{display:flex;gap:5px;flex-wrap:wrap}
.pill{
  display:inline-flex;align-items:center;gap:5px;padding:3px 9px;border-radius:999px;
  font-size:12px;font-weight:600;border:1px solid var(--line);background:var(--surface);color:var(--muted);
}
.pill::before{content:"";width:7px;height:7px;border-radius:50%;background:currentColor}
.pill.ok{color:var(--accent);border-color:#99d5cc;background:var(--accent-soft)}
.pill.warn{color:var(--warn);border-color:#fcd34d;background:#fffbeb}
.pill.bad{color:var(--danger);border-color:#fecaca;background:var(--danger-soft)}

#message{
  padding:8px 11px;border-radius:10px;margin:0 0 8px;font-size:13px;font-weight:500;
  background:var(--accent-soft);border:1px solid #b5dfd8;color:#0f4c46;
}
#message.error{background:var(--danger-soft);border-color:#fca5a5;color:#991b1b}

.card{
  background:var(--surface);border:1px solid var(--line);border-radius:14px;
  padding:11px;margin:0 0 10px;box-shadow:var(--shadow);
}
.card-head{display:flex;justify-content:space-between;align-items:center;gap:8px;margin-bottom:8px;flex-wrap:wrap}
h2{font-size:15px;margin:0}
.muted{color:var(--muted);font-size:12.5px;margin:0}
.row{display:flex;gap:7px;flex-wrap:wrap;align-items:center}

button{
  min-height:40px;padding:8px 12px;border-radius:10px;font:inherit;font-size:13.5px;font-weight:600;
  border:1px solid var(--line);background:var(--surface);color:var(--text);cursor:pointer;
  transition:background .1s,border-color .1s,transform .05s;touch-action:manipulation;
}
button:hover:not(:disabled){background:#f0f5f2;border-color:#b8c7be}
button:active:not(:disabled){transform:scale(.97)}
button:disabled{opacity:.4;cursor:not-allowed}
button.primary{background:var(--accent);color:#fff;border-color:var(--accent)}
button.primary:hover:not(:disabled){background:#0d655e}
button.blue{background:var(--blue);color:#fff;border-color:var(--blue)}
button.blue:hover:not(:disabled){background:#1e40af}
button.danger{color:var(--danger);border-color:#fca5a5;background:#fff}
button.danger:hover:not(:disabled){background:var(--danger-soft)}

.check-box{
  display:flex;align-items:center;gap:9px;padding:8px 10px;border-radius:10px;
  background:var(--surface2);border:1px solid var(--line);cursor:pointer;font-size:13.5px;margin:6px 0 8px;
}
input[type=checkbox]{width:18px;height:18px;accent-color:var(--accent);cursor:pointer;flex:0 0 auto}

details.tools{margin-top:8px;border-top:1px dashed var(--line);padding-top:8px}
details.tools summary{cursor:pointer;font-size:13px;font-weight:600;color:var(--muted);user-select:none}
details.tools .row{margin-top:8px}

/* Tabs */
.tabs{display:grid;grid-template-columns:repeat(3,1fr);gap:6px;margin:0 0 10px}
.tab-btn{min-height:40px;border-radius:11px;font-size:13.5px;padding:6px 4px;background:var(--surface);color:var(--muted)}
.tab-btn.active{background:var(--accent);color:#fff;border-color:var(--accent)}
.hidden{display:none!important}

/* XYZ tab */
.xyz-hud{display:grid;grid-template-columns:repeat(4,1fr);gap:5px;margin-bottom:9px}
.xyz-form{display:grid;grid-template-columns:repeat(3,1fr);gap:6px;margin-bottom:8px}
.xyz-field label{display:block;font-size:11px;font-weight:700;color:var(--muted);margin-bottom:3px;text-align:center}
.xyz-warn{font-size:12px;font-weight:600;color:var(--danger);min-height:17px;margin:0 0 6px;text-align:center}

/* Live 6-axis telemetry strip */
.hud-grid{
  display:grid;grid-template-columns:repeat(3,1fr);gap:5px;margin-bottom:9px;
}
.hud-cell{
  background:var(--surface2);border:1px solid var(--line);border-radius:9px;
  padding:5px 7px;text-align:center;font-variant-numeric:tabular-nums;
}
.hud-cell span{display:block;font-size:11px;color:var(--muted)}
.hud-cell strong{font-size:13.5px;color:var(--accent)}

/* Speed selector */
.speed-bar{display:grid;grid-template-columns:repeat(3,1fr);gap:6px;margin-bottom:10px}
.spd-btn{min-height:34px;padding:5px 6px;font-size:12.5px;border-radius:9px}
.spd-btn.active{background:var(--accent-soft);border-color:var(--accent);color:#0f4c46}

/* Hold-to-Jog Gamepad */
.pad-wrap{display:grid;grid-template-columns:1fr 1fr;gap:10px;margin-bottom:10px}
.pad-box{
  background:var(--surface2);border:1px solid var(--line);border-radius:12px;padding:8px;
}
.pad-title{font-size:12px;font-weight:700;color:var(--muted);text-align:center;margin:0 0 7px;text-transform:uppercase;letter-spacing:.03em}
.dpad{display:grid;grid-template-columns:1fr 1fr 1fr;grid-template-rows:repeat(3,52px);gap:5px}
.dpad .jog,.dpad .jog-xyz{min-height:0;padding:4px;font-size:12.5px;line-height:1.15;display:flex;flex-direction:column;align-items:center;justify-content:center}
.dpad .mid{background:transparent;border:none;color:var(--muted);font-size:11px;display:flex;align-items:center;justify-content:center;pointer-events:none}
.pair-grid{display:grid;grid-template-columns:1fr 1fr;gap:6px}
.pair-col{display:grid;grid-template-rows:1fr 1fr;gap:6px}
.pair-col .jog,.pair-col .jog-xyz{min-height:78px;padding:6px 4px;font-size:13px;display:flex;flex-direction:column;align-items:center;justify-content:center;gap:3px}

.jog,.jog-xyz{
  user-select:none;-webkit-user-select:none;touch-action:none;
  background:#fff;border:1.5px solid #bfd0c6;color:var(--text);
}
.jog.holding,.jog-xyz.holding{background:var(--accent)!important;color:#fff!important;border-color:var(--accent)!important;transform:scale(.96)}
.jog-xyz.diag{background:var(--surface2);border-color:#d2ded7;color:var(--muted)}
.jog-xyz.diag em{font-size:19px}
.jog em,.jog-xyz em{font-style:normal;font-size:17px;line-height:1}
.pitch-btn{min-height:34px;padding:5px 6px;font-size:12.5px;border-radius:9px}
.pitch-btn.active{background:var(--accent-soft);border-color:var(--accent);color:#0f4c46}

.bottom-pad{display:grid;grid-template-columns:1fr 1fr;gap:8px}
.roll-row{display:grid;grid-template-columns:1fr 1fr;gap:6px}
.roll-row .jog{min-height:48px;font-size:13px}
.grip-row{display:grid;grid-template-columns:1fr 1fr;gap:6px}
.grip-row button{min-height:48px;font-size:13.5px;padding:6px 6px}

/* Sliders tab */
.axis{
  padding:11px;border:1px solid var(--line);border-radius:12px;background:var(--surface2);
  margin-bottom:9px;transition:border-color .15s,background .15s;
}
.axis:last-child{margin-bottom:0}
.axis.active-joint{border-color:#5bb8ad;background:#f2faf8}
.axis-top{display:flex;justify-content:space-between;align-items:baseline;gap:8px}
.axis-top strong{font-size:15px}
.axis-sub{display:block;color:var(--muted);font-size:11.5px;margin:2px 0 3px}
.sensor-line{display:block;font-size:11.5px;font-weight:600;color:var(--muted);margin:0 0 5px;font-variant-numeric:tabular-nums}
.sensor-line.warn{color:var(--danger)}
.readout{
  font-size:13.5px;font-weight:700;color:var(--accent);background:#fff;
  border:1px solid #cce6e1;border-radius:8px;padding:2px 8px;font-variant-numeric:tabular-nums;
}
input[type=range]{width:100%;height:32px;margin:2px 0 6px;accent-color:var(--accent);cursor:pointer;touch-action:pan-y}
.ctrl-line{display:grid;grid-template-columns:44px 1fr 44px auto;gap:6px;align-items:center}
.ctrl-line button{min-height:38px;padding:0;font-size:18px}
input[type=number]{
  width:100%;min-height:38px;padding:5px 6px;border:1px solid var(--line);border-radius:9px;
  font:inherit;font-size:14.5px;font-weight:600;text-align:center;background:#fff;font-variant-numeric:tabular-nums;
}
.unit{color:var(--muted);font-size:12px;min-width:28px;text-align:center}
.fine-base{display:grid;grid-template-columns:repeat(4,1fr);gap:5px;margin-top:7px}
.fine-base button{min-height:34px;font-size:12.5px;padding:5px 3px}

/* Bottom fixed safety dock */
.dock{
  position:fixed;left:0;right:0;bottom:0;z-index:20;
  background:rgba(255,255,255,.96);backdrop-filter:blur(8px);
  border-top:1px solid var(--line);padding:8px 10px;
  display:flex;justify-content:center;
}
.dock-inner{width:100%;max-width:680px;display:grid;grid-template-columns:auto auto 1fr;gap:7px;align-items:center}
.dock-inner button{min-height:44px}
button.stop{
  background:var(--danger);color:#fff;border-color:var(--danger);
  font-weight:800;font-size:15px;letter-spacing:.3px;
}
button.stop:hover:not(:disabled){background:#a81818}
@media (max-width:460px){
  .pad-wrap{grid-template-columns:1fr}
  .bottom-pad{grid-template-columns:1fr}
}
</style>
</head>
<body><main>
<header>
  <div class="brand"><h1>ArmTwin-6D</h1></div>
  <div class="badges">
    <span id="mode" class="pill">Chưa kết nối</span>
    <span id="connection" class="pill">Đang tìm…</span>
  </div>
</header>

<div id="message" role="status" aria-live="polite">Kết nối Wi-Fi RobotArm-Teach (192.168.4.1) để điều khiển.</div>

<section class="card" id="powerCard">
  <div class="card-head" style="margin-bottom:2px">
    <h2>Nguồn động cơ</h2>
    <span id="hardware" class="muted">PCA9685…</span>
  </div>
  <p id="notice" class="muted" aria-live="polite"></p>
  <div id="armSetup">
    <label class="check-box">
      <input type="checkbox" id="zero">
      <span>Đã đặt đế tại mốc 0, sẵn sàng bật động cơ.</span>
    </label>
    <div class="row">
      <button id="arm" class="primary" style="flex:1" disabled>Bật điều khiển</button>
    </div>
  </div>
  <div id="resumeRow" class="row hidden" style="margin-top:8px">
    <button id="resume" class="primary" style="flex:1" disabled>Mở khóa sau dừng</button>
  </div>
  <details class="tools">
    <summary>Hiệu chỉnh cảm biến &amp; chẩn đoán</summary>
    <div class="row">
      <button id="calibrate" disabled>Hiệu chỉnh biến trở</button>
      <button id="calBase" disabled>Hiệu chỉnh AS5600 (đế)</button>
      <button id="diag">Tải log (.csv)</button>
    </div>
  </details>
</section>

<div class="tabs">
  <button id="tabPad" class="tab-btn active" type="button">Tay cầm</button>
  <button id="tabXyz" class="tab-btn" type="button">Tọa độ XYZ</button>
  <button id="tabSliders" class="tab-btn" type="button">Thanh trượt</button>
</div>

<!-- TAB 1: TAY CAM NHANH 1 MAN HINH -->
<section class="card" id="panelPad">
  <div class="hud-grid" id="hudGrid">
    <div class="hud-cell"><span>Đế xoay</span><strong id="h0">0°</strong></div>
    <div class="hud-cell"><span>Vai</span><strong id="h1">60°</strong></div>
    <div class="hud-cell"><span>Khuỷu</span><strong id="h2">120°</strong></div>
    <div class="hud-cell"><span>Cổ tay gập</span><strong id="h3">120°</strong></div>
    <div class="hud-cell"><span>Cổ tay xoay</span><strong id="h4">90°</strong></div>
    <div class="hud-cell"><span>Kẹp</span><strong id="h5">15°</strong></div>
  </div>

  <div class="speed-bar">
    <button class="spd-btn" data-spd="0" type="button">Chậm (Tinh chỉnh)</button>
    <button class="spd-btn active" data-spd="1" type="button">Vừa</button>
    <button class="spd-btn" data-spd="2" type="button">Nhanh</button>
  </div>

  <div class="pad-wrap">
    <div class="pad-box">
      <p class="pad-title">Đế xoay &amp; Vai (nhấn giữ)</p>
      <div class="dpad">
        <div></div>
        <button class="jog" data-ax="1" data-dir="-1" type="button"><em>▲</em>Vai lên</button>
        <div></div>
        <button class="jog" data-ax="0" data-dir="-1" type="button"><em>◀</em>Trái</button>
        <div class="mid">Giữ nút</div>
        <button class="jog" data-ax="0" data-dir="1" type="button"><em>▶</em>Phải</button>
        <div></div>
        <button class="jog" data-ax="1" data-dir="1" type="button"><em>▼</em>Vai xuống</button>
        <div></div>
      </div>
    </div>

    <div class="pad-box">
      <p class="pad-title">Khuỷu &amp; Cổ tay gập (nhấn giữ)</p>
      <div class="pair-grid">
        <div class="pair-col">
          <button class="jog" data-ax="2" data-dir="1" type="button"><em>▲</em>Khuỷu lên</button>
          <button class="jog" data-ax="2" data-dir="-1" type="button"><em>▼</em>Khuỷu xuống</button>
        </div>
        <div class="pair-col">
          <button class="jog" data-ax="3" data-dir="-1" type="button"><em>▲</em>Cổ lên</button>
          <button class="jog" data-ax="3" data-dir="1" type="button"><em>▼</em>Cổ xuống</button>
        </div>
      </div>
    </div>
  </div>

  <div class="bottom-pad">
    <div class="pad-box">
      <p class="pad-title">Cổ tay xoay</p>
      <div class="roll-row">
        <button class="jog" data-ax="4" data-dir="-1" type="button">⟲ Xoay −</button>
        <button class="jog" data-ax="4" data-dir="1" type="button">⟳ Xoay ＋</button>
      </div>
    </div>
    <div class="pad-box">
      <p class="pad-title">Tay kẹp (1 chạm)</p>
      <div class="grip-row">
        <button id="padGripOpen" type="button">Mở (15°)</button>
        <button id="padGripClose" class="primary" type="button">Đóng (155°)</button>
      </div>
    </div>
  </div>
</section>

<!-- TAB 2: DIEU KHIEN TOA DO XYZ (DONG HOC NGHICH IK) -->
<section class="card hidden" id="panelXyz">
  <div class="xyz-hud">
    <div class="hud-cell"><span>X (Tiến)</span><strong id="hx">0.0 cm</strong></div>
    <div class="hud-cell"><span>Y (Trái)</span><strong id="hy">0.0 cm</strong></div>
    <div class="hud-cell"><span>Z (Cao)</span><strong id="hz">0.0 cm</strong></div>
    <div class="hud-cell"><span>Mũi kẹp</span><strong id="hp">0°</strong></div>
  </div>

  <div class="speed-bar">
    <button class="pitch-btn" data-pitch="0" type="button">Ngang (0°)</button>
    <button class="pitch-btn active" data-pitch="-45" type="button">Nghiêng (−45°)</button>
    <button class="pitch-btn" data-pitch="-90" type="button">Chúc (−90°)</button>
  </div>

  <p id="xyzWarn" class="xyz-warn" aria-live="polite"></p>

  <div class="pad-wrap">
    <div class="pad-box">
      <p class="pad-title">Mặt phẳng XY (nhấp 5mm / giữ chạy)</p>
      <div class="dpad">
        <button class="jog-xyz diag" data-dx="1" data-dy="1" type="button" title="Tiến trái"><em>↖</em></button>
        <button class="jog-xyz" data-dx="1" type="button"><em>▲</em>Tiến +X</button>
        <button class="jog-xyz diag" data-dx="1" data-dy="-1" type="button" title="Tiến phải"><em>↗</em></button>
        <button class="jog-xyz" data-dy="1" type="button"><em>◀</em>Trái +Y</button>
        <div class="mid">XY</div>
        <button class="jog-xyz" data-dy="-1" type="button"><em>▶</em>Phải −Y</button>
        <button class="jog-xyz diag" data-dx="-1" data-dy="1" type="button" title="Lùi trái"><em>↙</em></button>
        <button class="jog-xyz" data-dx="-1" type="button"><em>▼</em>Lùi −X</button>
        <button class="jog-xyz diag" data-dx="-1" data-dy="-1" type="button" title="Lùi phải"><em>↘</em></button>
      </div>
    </div>

    <div class="pad-box">
      <p class="pad-title">Độ cao Z (nhấp 5mm / giữ chạy)</p>
      <div class="pair-col">
        <button class="jog-xyz" data-dz="1" type="button"><em>▲</em>Lên +Z</button>
        <button class="jog-xyz" data-dz="-1" type="button"><em>▼</em>Xuống −Z</button>
      </div>
    </div>
  </div>

  <div class="bottom-pad" style="margin-bottom:10px">
    <div class="pad-box">
      <p class="pad-title">Cổ tay xoay</p>
      <div class="roll-row">
        <button class="jog" data-ax="4" data-dir="-1" type="button">⟲ Xoay −</button>
        <button class="jog" data-ax="4" data-dir="1" type="button">⟳ Xoay ＋</button>
      </div>
    </div>
    <div class="pad-box">
      <p class="pad-title">Tay kẹp (1 chạm)</p>
      <div class="grip-row">
        <button id="xyzGripOpen" type="button">Mở (15°)</button>
        <button id="xyzGripClose" class="primary" type="button">Đóng (155°)</button>
      </div>
    </div>
  </div>

  <div class="pad-box">
    <p class="pad-title">Đi thẳng tới tọa độ (cm · S-curve mượt)</p>
    <div class="xyz-form">
      <div class="xyz-field"><label for="inX">X (Tiến)</label><input id="inX" type="number" step="0.5" value="22.0"></div>
      <div class="xyz-field"><label for="inY">Y (Trái)</label><input id="inY" type="number" step="0.5" value="0.0"></div>
      <div class="xyz-field"><label for="inZ">Z (Cao)</label><input id="inZ" type="number" step="0.5" value="12.0"></div>
    </div>
    <div class="row">
      <button id="xyzSync" type="button">Lấy vị trí hiện tại</button>
      <button id="xyzGo" class="primary" style="flex:1" type="button">Đi tới (X, Y, Z)</button>
    </div>
  </div>
</section>

<!-- TAB 3: THANH TRUOT CHI TIET -->
<section class="card hidden" id="panelSliders">
  <div class="card-head">
    <h2>Điều khiển chi tiết từng khớp</h2>
    <span class="muted">Bước nhỏ 0.5° / 0.4°</span>
  </div>
  <div id="axes"></div>
</section>
</main>

<div class="dock">
  <div class="dock-inner">
    <button id="start" class="blue" disabled>Về gốc</button>
    <button id="release" class="danger" disabled>Nhả lực</button>
    <button id="stop" class="stop">■ DỪNG</button>
  </div>
</div>

<script>
'use strict';
const $ = id => document.getElementById(id);
let state = null, online = false, busy = false, pollRunning = false;
let shownPoseKey = null, activeAxis = -1;
let pendingMask = 0, brakeMask = 0, liveBusy = false, lastSendAt = 0, sendTimer = null;
let speedIdx = 1; // 0: Cham, 1: Vua, 2: Nhanh
const BASE_VELS = [24, 65, 110];
const SERVO_VELS = [18, 38, 55];
const TAP_BASE = [1, 3, 5];
const TAP_SERVO = [1.0, 2.5, 4.0];
let localPos = [0, 60, 120, 120, 90, 15];
let jogDelay = null, jogTimer = null, jogBtn = null, jogAxis = -1, jogHeld = false;

function message(text, error = false) {
  $('message').textContent = text;
  $('message').classList.toggle('error', error);
}

async function request(path, data, timeoutMs = 4000) {
  const abort = new AbortController();
  const timeout = setTimeout(() => abort.abort(), timeoutMs);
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

function axisLimits(ax) {
  if (!state) return [0, 180];
  if (ax === 0) return [state.baseMin, state.baseMax];
  return [state.servos[ax - 1].min, state.servos[ax - 1].max];
}

function queueSingleAxis(axis, value, immediate = false) {
  if (!canMove() || value === '' || !Number.isFinite(Number(value))) return;
  const [lo, hi] = axisLimits(axis);
  const clamped = Math.max(lo, Math.min(hi, Number(value)));
  const snapped = axis === 0 ? Math.round(clamped) : Math.round(clamped * 2) / 2;
  localPos[axis] = snapped;
  pendingMask |= (1 << axis);
  activeAxis = axis;
  highlightActive();
  const hEl = $('h' + axis);
  if (hEl) hEl.textContent = axis === 0 ? (snapped * 0.4).toFixed(1) + '°' : snapped.toFixed(0) + '°';
  const row = $('axes').children[axis];
  if (row) {
    row.querySelector('[type=range]').value = snapped;
    row.querySelector('[type=number]').value = snapped;
  }
  if (immediate && !liveBusy) {
    if (sendTimer) { clearTimeout(sendTimer); sendTimer = null; }
    flushSingle();
    return;
  }
  const wait = Math.max(0, 65 - (Date.now() - lastSendAt));
  if (!sendTimer) {
    sendTimer = setTimeout(() => { sendTimer = null; flushSingle(); }, wait);
  }
}

async function flushSingle() {
  if (liveBusy || (!pendingMask && !brakeMask) || !state) return;
  if (brakeMask) {
    const bMask = brakeMask;
    brakeMask = 0;
    pendingMask &= ~bMask;
    liveBusy = true;
    lastSendAt = Date.now();
    try { await request('live', {mask: bMask, brake: 1, epoch: state.epoch}); }
    catch (e) { message(e.message, true); }
    finally { liveBusy = false; if (brakeMask || pendingMask) flushSingle(); }
    return;
  }
  const mask = pendingMask;
  pendingMask = 0;
  liveBusy = true;
  lastSendAt = Date.now();
  const data = {mask, epoch: state.epoch};
  for (let ax = 0; ax < 6; ax++) {
    if (mask & (1 << ax)) data['a' + ax] = localPos[ax];
  }
  try { await request('live', data); }
  catch (e) { message(e.message, true); stopJog(); }
  finally { liveBusy = false; if (brakeMask || pendingMask) flushSingle(); }
}

let jogChain = Promise.resolve(), jogInFlight = 0;
function sendJogApi(payload) {
  if (!state || !state.armed || state.halted) return;
  const body = Object.assign({epoch: state.epoch}, payload);
  jogInFlight++;
  jogChain = jogChain
    .then(() => request('jog', body, 2500).catch(() => {}))
    .finally(() => { jogInFlight = Math.max(0, jogInFlight - 1); });
}

let jogDir = 0;
function startJog(btn) {
  if (!canMove()) return;
  stopJog();
  jogBtn = btn;
  jogAxis = Number(btn.dataset.ax);
  jogDir = Number(btn.dataset.dir);
  jogHeld = false;
  btn.classList.add('holding');
  const ax = jogAxis, dir = jogDir;
  // Giu qua 150ms -> chay lien tuc S-curve bac 2 sieu em tren ESP32
  jogDelay = setTimeout(() => {
    jogDelay = null;
    if (!canMove()) { stopJog(); return; }
    jogHeld = true;
    const vel = dir * (ax === 0 ? BASE_VELS[speedIdx] : SERVO_VELS[speedIdx]);
    sendJogApi({kind: 'joint', ax, vel});
    jogTimer = setInterval(() => {
      if (!canMove()) { stopJog(); return; }
      sendJogApi({kind: 'joint', ax, vel});
    }, 1500);
  }, 150);
}

function stopJog() {
  const wasPendingTap = !!jogDelay;
  if (jogDelay) { clearTimeout(jogDelay); jogDelay = null; }
  if (jogTimer) { clearInterval(jogTimer); jogTimer = null; }
  if (jogBtn) { jogBtn.classList.remove('holding'); jogBtn = null; }
  if (wasPendingTap && jogAxis >= 0 && state && state.armed && !state.halted) {
    // Nhap nhanh (< 150ms): De xoay DUNG 1 xung (0.4 deg), Servo nhich S-curve 2.0 deg cuc em!
    const delta = jogDir * (jogAxis === 0 ? 1 : (speedIdx === 0 ? 1.0 : speedIdx === 1 ? 2.0 : 3.5));
    sendJogApi({kind: 'nudge', ax: jogAxis, delta});
  } else if (jogHeld && state && state.armed && !state.halted) {
    sendJogApi({kind: 'stop'});
  }
  jogHeld = false;
  jogAxis = -1;
  jogDir = 0;
}

function highlightActive() {
  [...$('axes').children].forEach((row, i) => row.classList.toggle('active-joint', i === activeAxis));
}

function updateButtons() {
  const idle = online && state && !state.moving && !state.following && !busy;
  const isArmed = !!(state && state.armed);
  $('armSetup').classList.toggle('hidden', isArmed);
  $('resumeRow').classList.toggle('hidden', !(state && state.armed && state.halted));
  $('arm').disabled = !idle || isArmed || !state.pca || !$('zero').checked;
  $('resume').disabled = !idle || !isArmed || !state.halted || !state.pca;
  $('start').disabled = !idle || !isArmed || state.halted;
  $('release').disabled = !online || !state || !isArmed || busy;
  $('calibrate').disabled = !idle || !state.pca;
  $('calBase').disabled = !idle;
  const ok = canMove();
  document.querySelectorAll('.jog,.jog-xyz,#padGripOpen,#padGripClose,#xyzGripOpen,#xyzGripClose,#xyzGo,.pitch-btn,.axis input,.axis button').forEach(el => el.disabled = !ok);
  $('xyzSync').disabled = !online || !state;
}

function buildAxes(s) {
  const list = [
    {name:'Đế xoay', sub:'NEMA17 · 1 xung = 0.4°', min:s.baseMin, max:s.baseMax, value:s.base, unit:'xung', step:3, fineStep:1},
    ...s.servos.map((x, idx) => ({
      name:x.name, sub:'Servo ' + (idx + 1) + ' · Kênh PCA #' + (x.channel ?? idx),
      min:x.min, max:x.max, value:x.value, unit:'°', step:2, fineStep:0.5
    }))
  ];
  $('axes').replaceChildren();
  list.forEach((axis, i) => {
    const row = document.createElement('div');
    row.className = 'axis';
    const isBase = (i === 0), isGrip = (i === list.length - 1);
    const fineHtml = isBase
      ? '<div class="fine-base"><button data-d="-5" type="button">−5 (−2°)</button><button data-d="-1" type="button">−1 (−0.4°)</button><button data-d="1" type="button">＋1 (＋0.4°)</button><button data-d="5" type="button">＋5 (＋2°)</button></div>'
      : isGrip
        ? '<div class="fine-base"><button class="g-open" type="button">Mở (15°)</button><button data-d="-1" type="button">−1°</button><button data-d="1" type="button">＋1°</button><button class="g-close primary" type="button">Đóng (155°)</button></div>'
        : '<div class="fine-base"><button data-d="-5" type="button">−5°</button><button data-d="-0.5" type="button">−0.5°</button><button data-d="0.5" type="button">＋0.5°</button><button data-d="5" type="button">＋5°</button></div>';
    row.innerHTML =
      '<div class="axis-top"><strong></strong><span class="readout"></span></div>' +
      '<span class="axis-sub"></span><span class="sensor-line"></span><input type="range">' +
      '<div class="ctrl-line"><button class="minus" type="button">−</button><input type="number" required><button class="plus" type="button">＋</button><span class="unit"></span></div>' + fineHtml;
    row.querySelector('strong').textContent = axis.name;
    row.querySelector('.axis-sub').textContent = axis.sub;
    row.querySelector('.unit').textContent = axis.unit;
    const slider = row.querySelector('[type=range]'), number = row.querySelector('[type=number]');
    [slider, number].forEach(el => { el.min = axis.min; el.max = axis.max; el.step = axis.fineStep; el.value = isBase ? Math.round(axis.value) : Number(axis.value).toFixed(1); });
    const applyVal = v => queueSingleAxis(i, v, true);
    slider.addEventListener('input', () => queueSingleAxis(i, slider.value, false));
    number.addEventListener('change', () => applyVal(number.value));
    row.querySelector('.minus').onclick = () => applyVal(Number(number.value) - axis.step);
    row.querySelector('.plus').onclick = () => applyVal(Number(number.value) + axis.step);
    row.querySelectorAll('.fine-base button[data-d]').forEach(b => b.onclick = () => applyVal(Number(number.value) + Number(b.dataset.d)));
    if (isGrip) {
      row.querySelector('.g-open').onclick = () => applyVal(15);
      row.querySelector('.g-close').onclick = () => applyVal(155);
    }
    $('axes').appendChild(row);
  });
}

function syncTargets(s) {
  localPos[0] = Math.round(s.targetBase ?? s.base);
  for (let i = 0; i < s.servos.length; i++)
    localPos[i + 1] = Math.round(Number(s.servos[i].target ?? s.servos[i].value) * 2) / 2;
  [...$('axes').children].forEach((row, i) => {
    row.querySelector('[type=range]').value = localPos[i];
    row.querySelector('[type=number]').value = localPos[i];
  });
}

function render(s) {
  if (!$('axes').children.length) buildAxes(s);
  const poseKey = String(s.epoch) + ':' + String(s.poseRevision) + ':' + String(s.armed);
  if (shownPoseKey !== poseKey && !jogTimer && !jogDelay && !xyzTimer && !xyzDelay && !xyzLinTimer) {
    syncTargets(s);
    shownPoseKey = poseKey;
  }
  const m = $('mode');
  m.textContent = s.halted ? 'Đã dừng' : s.moving ? 'Đang về gốc' : s.following ? 'Đang chạy' : s.armed ? 'Sẵn sàng' : 'Đang nhả lực';
  m.className = 'pill ' + (s.halted ? 'bad' : s.armed ? 'ok' : 'warn');
  $('hardware').textContent = s.pca ? 'PCA9685: OK' : 'PCA9685: LỖI';
  $('notice').textContent = s.notice || '';

  $('h0').textContent = (s.base * 0.4).toFixed(1) + '°';
  for (let i = 0; i < 5; i++) $('h' + (i + 1)).textContent = Number(s.servos[i].value).toFixed(0) + '°';
  if (!xyzTimer && !xyzDelay && !xyzLinTimer && !liveBusy && !pendingMask && !brakeMask) {
    const curPos = [s.base, s.servos[0].value, s.servos[1].value, s.servos[2].value, s.servos[3].value, s.servos[4].value];
    updateXyzHud(fkFromJoints(curPos));
  }

  [...$('axes').children].forEach((row, i) => {
    const cur = i === 0 ? (s.base + ' xung (' + (s.base * 0.4).toFixed(1) + '°)') : (Number(s.servos[i - 1].value).toFixed(1) + '°');
    row.querySelector('.readout').textContent = cur;
    const sEl = row.querySelector('.sensor-line');
    if (i === 0 && s.measBase !== undefined) {
      const err = s.measBase - s.base;
      sEl.textContent = 'AS5600: ' + s.measBase + ' xung (' + (s.measBase * 0.4).toFixed(1) + '°) · Lệch: ' + (err >= 0 ? '+' : '') + err;
      sEl.className = 'sensor-line' + (s.armed && !s.moving && Math.abs(err) >= 4 ? ' warn' : '');
    } else if (i > 0 && s.servos[i - 1].meas !== undefined) {
      const sv = s.servos[i - 1], err = sv.meas - sv.value;
      sEl.textContent = 'Cảm biến: ' + Number(sv.meas).toFixed(1) + '° (' + sv.mv + ' mV) · Lệch: ' + (err >= 0 ? '+' : '') + err.toFixed(1) + '°';
      sEl.className = 'sensor-line' + (s.armed && !s.moving && Math.abs(err) >= 5.0 ? ' warn' : '');
    }
  });
  updateButtons();
}

async function poll() {
  if (pollRunning || liveBusy || pendingMask || brakeMask || jogInFlight > 0) return;
  pollRunning = true;
  try {
    state = await request('status');
    online = true;
    $('connection').textContent = 'Đã kết nối';
    $('connection').className = 'pill ok';
    render(state);
  } catch {
    online = false;
    stopJog();
    $('connection').textContent = 'Mất kết nối';
    $('connection').className = 'pill bad';
    updateButtons();
  } finally { pollRunning = false; }
}

async function act(path, data = {}, timeoutMs = 4000) {
  stopJog(); stopXyzJog();
  busy = true;
  pendingMask = 0; brakeMask = 0;
  if (state && path !== 'stop' && path !== 'release' && path !== 'calibrate' && path !== 'cal-base') data.epoch = state.epoch;
  updateButtons();
  try {
    const out = await request(path, data, timeoutMs);
    message(out.message || 'OK');
  } catch (e) { message(e.message, true); }
  finally { busy = false; await poll(); }
}

// ======== DONG HOC THUAN & NGHICH (FK / IK) CHO TAB TOA DO XYZ ========
// Kich thuoc do thuc te (cm): H0=10.7, L1=13.92, L2=13.92, L3=17.0
// Moc chu L do chuan bang thuoc thang (Vai thang dung, Khuyu & Co tay nam ngang): Vai=62, Khuyu=49, Co tay=42
// Chieu tang (+): De=Phai (-1), Vai=Ra truoc (+1), Khuyu=Nang len (-1), Co tay=Chui xuong (+1)
const IK = {
  H0: 10.7, L1: 13.92, L2: 13.92, L3: 17.0, SAG_Z: 0.06,
  BASE_SIGN: -1,
  SH_ZERO: 62.0, SH_SIGN: 1,
  EL_ZERO: 49.0, EL_OFF: 90.0, EL_SIGN: -1,
  WP_ZERO: 42.0, WP_OFF: 0.0, WP_SIGN: 1
};
const RAD = Math.PI / 180, DEG = 180 / Math.PI;
let xyzCur = {x: 22.0, y: 0.0, z: 12.0, pitch: -45.0};
let xyzPitchTarget = -45.0;
let xyzDelay = null, xyzTimer = null, xyzBtn = null, xyzHeld = false, xyzLinTimer = null;

function fkFromJoints(p) {
  const t1Deg = (p[1] - IK.SH_ZERO) * IK.SH_SIGN;
  const t2Deg = t1Deg + IK.EL_OFF + (p[2] - IK.EL_ZERO) * IK.EL_SIGN;
  const t3Deg = t2Deg + IK.WP_OFF + (p[3] - IK.WP_ZERO) * IK.WP_SIGN;
  const t1 = t1Deg * RAD, t2 = t2Deg * RAD, t3 = t3Deg * RAD;
  const r = IK.L1 * Math.sin(t1) + IK.L2 * Math.sin(t2) + IK.L3 * Math.sin(t3);
  const zRaw = IK.H0 + IK.L1 * Math.cos(t1) + IK.L2 * Math.cos(t2) + IK.L3 * Math.cos(t3);
  const z = zRaw - IK.SAG_Z * Math.max(0, r - 12.0);
  const yaw = (p[0] * 0.4 * IK.BASE_SIGN) * RAD;
  return {x: r * Math.cos(yaw), y: r * Math.sin(yaw), z, pitch: 90.0 - t3Deg};
}

function ikExact(x, y, z, pitchDeg) {
  const r = Math.hypot(x, y);
  if (r < 1.0) return {ok: false, err: 'Quá sát tâm đế (r < 1 cm).'};
  const zComp = z + IK.SAG_Z * Math.max(0, r - 12.0);
  const yawDeg = Math.atan2(y, x) * DEG;
  const base = Math.round((yawDeg / 0.4) * IK.BASE_SIGN);
  const t3 = (90.0 - pitchDeg) * RAD;
  const rw = r - IK.L3 * Math.sin(t3);
  const zw = (zComp - IK.H0) - IK.L3 * Math.cos(t3);
  const d = Math.hypot(rw, zw);
  const maxD = IK.L1 + IK.L2 - 0.05, minD = Math.abs(IK.L1 - IK.L2) + 0.5;
  if (d > maxD) return {ok: false, err: 'Đã tới hết tầm với của cánh tay.'};
  if (d < minD) return {ok: false, err: 'Đã thu sát hết cỡ vào khớp vai.'};
  const clamp1 = v => Math.max(-1, Math.min(1, v));
  const phi = Math.atan2(rw, zw);
  const alpha = Math.acos(clamp1((IK.L1 * IK.L1 + d * d - IK.L2 * IK.L2) / (2 * IK.L1 * d)));
  const beta = Math.acos(clamp1((IK.L1 * IK.L1 + IK.L2 * IK.L2 - d * d) / (2 * IK.L1 * IK.L2)));
  const t1 = phi - alpha;
  const t2 = t1 + (Math.PI - beta);
  const s0 = IK.SH_ZERO + (t1 * DEG) * IK.SH_SIGN;
  const s1 = IK.EL_ZERO + ((t2 - t1) * DEG - IK.EL_OFF) * IK.EL_SIGN;
  const s2 = IK.WP_ZERO + ((t3 - t2) * DEG - IK.WP_OFF) * IK.WP_SIGN;
  const bLim = axisLimits(0), l0 = axisLimits(1), l1 = axisLimits(2), l2 = axisLimits(3);
  if (base < bLim[0] || base > bLim[1]) return {ok: false, err: 'Đế xoay chạm giới hạn.'};
  if (s0 < l0[0] || s0 > l0[1]) return {ok: false, err: 'Khớp Vai chạm giới hạn (' + s0.toFixed(0) + '°).'};
  if (s1 < l1[0] || s1 > l1[1]) return {ok: false, err: 'Khớp Khuỷu chạm giới hạn (' + s1.toFixed(0) + '°).'};
  if (s2 < l2[0] || s2 > l2[1]) return {ok: false, err: 'Cổ tay gập chạm giới hạn (' + s2.toFixed(0) + '°).'};
  return {
    ok: true,
    base,
    s0: Math.round(s0 * 10) / 10,
    s1: Math.round(s1 * 10) / 10,
    s2: Math.round(s2 * 10) / 10,
    pitch: pitchDeg
  };
}

// Thu giai voi goc mui kep uu tien; neu cham bien/gioi han khop thi tu dong tim goc co tay
// gan nhat tren toan dai (-175..+85 deg) de van di tiep duoc dung toa do (X, Y, Z).
function ikToJoints(x, y, z, pitchDeg) {
  const first = ikExact(x, y, z, pitchDeg);
  if (first.ok) return first;
  for (let dp = 2; dp <= 160; dp += 2) {
    for (const sign of [1, -1]) {
      const p = pitchDeg + sign * dp;
      if (p < -175 || p > 85) continue;
      const cand = ikExact(x, y, z, p);
      if (cand.ok) return cand;
    }
  }
  return first;
}

function updateXyzHud(p) {
  xyzCur = p;
  $('hx').textContent = p.x.toFixed(1) + ' cm';
  $('hy').textContent = p.y.toFixed(1) + ' cm';
  $('hz').textContent = p.z.toFixed(1) + ' cm';
  $('hp').textContent = p.pitch.toFixed(0) + '°';
}

function syncXyzInputs() {
  const p = fkFromJoints(localPos);
  xyzPitchTarget = Math.max(-100, Math.min(30, Math.round(p.pitch)));
  updateXyzHud(p);
  $('inX').value = p.x.toFixed(1);
  $('inY').value = p.y.toFixed(1);
  $('inZ').value = p.z.toFixed(1);
  $('xyzWarn').textContent = '';
}

function sendXyzStep(dx, dy, dz, pitchOverride, immediate) {
  if (!canMove()) return false;
  const nx = xyzCur.x + dx, ny = xyzCur.y + dy, nz = xyzCur.z + dz;
  const np = (pitchOverride !== null) ? pitchOverride : xyzPitchTarget;
  const sol = ikToJoints(nx, ny, nz, np);
  if (!sol.ok) { $('xyzWarn').textContent = sol.err; return false; }
  $('xyzWarn').textContent = '';
  localPos[0] = sol.base; localPos[1] = sol.s0; localPos[2] = sol.s1; localPos[3] = sol.s2;
  pendingMask |= 0x0F;
  updateXyzHud({x: nx, y: ny, z: nz, pitch: sol.pitch});
  $('inX').value = nx.toFixed(1); $('inY').value = ny.toFixed(1); $('inZ').value = nz.toFixed(1);
  for (let i = 0; i < 4; i++) {
    const hEl = $('h' + i);
    if (hEl) hEl.textContent = i === 0 ? (localPos[0] * 0.4).toFixed(1) + '°' : localPos[i].toFixed(0) + '°';
    const row = $('axes').children[i];
    if (row) { row.querySelector('[type=range]').value = localPos[i]; row.querySelector('[type=number]').value = localPos[i]; }
  }
  if (immediate && !liveBusy) {
    if (sendTimer) { clearTimeout(sendTimer); sendTimer = null; }
    flushSingle();
    return true;
  }
  const wait = Math.max(0, 65 - (Date.now() - lastSendAt));
  if (!sendTimer) sendTimer = setTimeout(() => { sendTimer = null; flushSingle(); }, wait);
  return true;
}

let xyzUx = 0, xyzUy = 0, xyzUz = 0;
function startXyzJog(btn) {
  if (!canMove()) return;
  stopJog();
  stopXyzJog();
  xyzBtn = btn;
  const rx = Number(btn.dataset.dx || 0), ry = Number(btn.dataset.dy || 0), rz = Number(btn.dataset.dz || 0);
  const len = Math.hypot(rx, ry, rz) || 1;
  xyzUx = rx / len; xyzUy = ry / len; xyzUz = rz / len;
  xyzHeld = false;
  btn.classList.add('holding');
  const spd = 8.5; // 8.5 cm/s S-curve bac 2 sieu em tren ESP32 (di cheo cung dung 8.5 cm/s!)
  const vx = +(xyzUx * spd).toFixed(2), vy = +(xyzUy * spd).toFixed(2), vz = +(xyzUz * spd).toFixed(2);
  $('xyzWarn').textContent = '';
  xyzDelay = setTimeout(() => {
    xyzDelay = null;
    if (!canMove()) { stopXyzJog(); return; }
    xyzHeld = true;
    sendJogApi({kind: 'xyz', vx, vy, vz, pitch: xyzPitchTarget});
    xyzTimer = setInterval(() => {
      if (!canMove()) { stopXyzJog(); return; }
      sendJogApi({kind: 'xyz', vx, vy, vz, pitch: xyzPitchTarget});
    }, 1500);
  }, 150);
}

function stopXyzJog() {
  const wasPendingTap = !!xyzDelay;
  if (xyzDelay) { clearTimeout(xyzDelay); xyzDelay = null; }
  if (xyzTimer) { clearInterval(xyzTimer); xyzTimer = null; }
  if (xyzLinTimer) { clearInterval(xyzLinTimer); xyzLinTimer = null; }
  if (xyzBtn) { xyzBtn.classList.remove('holding'); xyzBtn = null; }
  if (wasPendingTap && (xyzUx || xyzUy || xyzUz) && state && state.armed && !state.halted) {
    // Nhap nhanh (< 150ms): nhich dung 5 mm theo huong thang hoac cheo bang S-curve 260ms!
    const s = 0.5;
    sendJogApi({
      kind: 'nudge-xyz',
      dx: +(xyzUx * s).toFixed(2),
      dy: +(xyzUy * s).toFixed(2),
      dz: +(xyzUz * s).toFixed(2)
    });
  } else if (xyzHeld && state && state.armed && !state.halted) {
    sendJogApi({kind: 'stop'});
  }
  xyzHeld = false;
  xyzUx = xyzUy = xyzUz = 0;
}

function showTab(which) {
  stopJog(); stopXyzJog();
  $('tabPad').classList.toggle('active', which === 'pad');
  $('tabXyz').classList.toggle('active', which === 'xyz');
  $('tabSliders').classList.toggle('active', which === 'sliders');
  $('panelPad').classList.toggle('hidden', which !== 'pad');
  $('panelXyz').classList.toggle('hidden', which !== 'xyz');
  $('panelSliders').classList.toggle('hidden', which !== 'sliders');
  if (which === 'xyz') syncXyzInputs();
}

// Tabs & Speed
$('tabPad').onclick = () => showTab('pad');
$('tabXyz').onclick = () => showTab('xyz');
$('tabSliders').onclick = () => showTab('sliders');
document.querySelectorAll('.spd-btn').forEach(b => b.onclick = () => {
  speedIdx = Number(b.dataset.spd);
  document.querySelectorAll('.spd-btn').forEach(x => x.classList.toggle('active', x === b));
});
document.querySelectorAll('.pitch-btn').forEach(b => b.onclick = () => {
  xyzPitchTarget = Number(b.dataset.pitch);
  document.querySelectorAll('.pitch-btn').forEach(x => x.classList.toggle('active', x === b));
  if (!canMove()) return;
  // Giu nguyen Vai & Khuyu, xoay thang Co tay gap ve dung goc mui kep (0 / -45 / -90 deg)
  const t1Deg = (localPos[1] - IK.SH_ZERO) * IK.SH_SIGN;
  const t2Deg = t1Deg + IK.EL_OFF + (localPos[2] - IK.EL_ZERO) * IK.EL_SIGN;
  const t3Deg = 90.0 - xyzPitchTarget;
  const rawS2 = IK.WP_ZERO + (t3Deg - t2Deg - IK.WP_OFF) * IK.WP_SIGN;
  const [lo2, hi2] = axisLimits(3);
  const clampedS2 = Math.max(lo2, Math.min(hi2, rawS2));
  $('xyzWarn').textContent = (rawS2 < lo2 || rawS2 > hi2)
    ? 'Cổ tay chạm giới hạn (' + clampedS2.toFixed(0) + '°) — hạ nhẹ cẳng tay để chúc thêm.'
    : '';
  queueSingleAxis(3, clampedS2, true);
  const p = fkFromJoints(localPos);
  updateXyzHud(p);
  $('inX').value = p.x.toFixed(1); $('inY').value = p.y.toFixed(1); $('inZ').value = p.z.toFixed(1);
});

// Hold-to-jog pointer events (setPointerCapture giup giu ngon tay khong bi dut khi xich nhe)
document.querySelectorAll('.jog').forEach(btn => {
  btn.addEventListener('pointerdown', e => {
    e.preventDefault();
    try { btn.setPointerCapture(e.pointerId); } catch {}
    startJog(btn);
  });
  btn.addEventListener('pointerup', stopJog);
  btn.addEventListener('pointercancel', stopJog);
  btn.addEventListener('contextmenu', e => e.preventDefault());
});
document.querySelectorAll('.jog-xyz').forEach(btn => {
  btn.addEventListener('pointerdown', e => {
    e.preventDefault();
    try { btn.setPointerCapture(e.pointerId); } catch {}
    startXyzJog(btn);
  });
  btn.addEventListener('pointerup', stopXyzJog);
  btn.addEventListener('pointercancel', stopXyzJog);
  btn.addEventListener('contextmenu', e => e.preventDefault());
});
window.addEventListener('pointerup', () => { stopJog(); stopXyzJog(); });
window.addEventListener('blur', () => { stopJog(); stopXyzJog(); });

$('xyzSync').onclick = syncXyzInputs;
$('xyzGo').onclick = () => {
  if (!canMove()) return;
  stopJog(); stopXyzJog();
  const tx = Number($('inX').value), ty = Number($('inY').value), tz = Number($('inZ').value);
  const endSol = ikToJoints(tx, ty, tz, xyzPitchTarget);
  if (!endSol.ok) { $('xyzWarn').textContent = endSol.err; return; }
  $('xyzWarn').textContent = '';
  act('xyz-go', {x: tx, y: ty, z: tz, pitch: xyzPitchTarget});
};
$('xyzGripOpen').onclick = () => queueSingleAxis(5, 15, true);
$('xyzGripClose').onclick = () => queueSingleAxis(5, 155, true);

$('padGripOpen').onclick = () => queueSingleAxis(5, 15, true);
$('padGripClose').onclick = () => queueSingleAxis(5, 155, true);
$('zero').onchange = updateButtons;
$('arm').onclick = () => act('arm', {zeroConfirmed: $('zero').checked ? 1 : 0});
$('start').onclick = () => act('start');
$('resume').onclick = () => act('resume');
$('release').onclick = () => act('release');
$('calibrate').onclick = () => {
  if (!confirm('Robot sẽ tự di chuyển cả 5 servo qua 2 mốc trong ~20 giây để hiệu chỉnh biến trở. Đã bật nguồn servo và trống vật cản?')) return;
  message('Đang tự động hiệu chỉnh 5 biến trở (~20 giây), vui lòng không chạm vào robot…');
  act('calibrate', {}, 35000);
};
$('calBase').onclick = () => {
  if (!confirm('Đế xoay sẽ tự quay êm 80° (1 vòng trục Stepper) rồi quay trả về chỗ cũ trong ~5 giây để khử lệch tâm AS5600 và lưu Flash. Tiếp tục?')) return;
  message('Đang hiệu chỉnh AS5600 đế xoay (~5 giây), vui lòng không chạm vào robot…');
  act('cal-base', {}, 15000);
};
$('diag').onclick = () => { window.location.href = '/api/diag'; };
$('stop').onclick = () => act('stop');

poll();
setInterval(poll, 500);
</script>
</body></html>)HTML";
