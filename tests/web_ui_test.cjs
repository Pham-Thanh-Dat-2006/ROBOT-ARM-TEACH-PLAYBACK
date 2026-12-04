// Run with Node.js. Exercises the actual embedded JS with a minimal DOM fixture.
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const html = fs.readFileSync('robot_arm_web/WebUI.h', 'utf8');
const script = html.match(/<script>([\s\S]*?)<\/script>/)[1]
  .replace('setInterval(poll,500); poll();', '');
const elements = new Map();
function element() {
  return {value:0, checked:false, disabled:false, textContent:'', children:[],
    classList:{toggle() {}, remove() {}}, reportValidity:()=>true};
}
function get(id) { if(!elements.has(id)) elements.set(id,element()); return elements.get(id); }
const rows = Array.from({length:6},()=>{
  const fields = new Map(['[type=range]','[type=number]','.readout','.select-axis'].map(k=>[k,element()]));
  fields.get('.select-axis').checked=true;
  return {querySelector:k=>fields.get(k),classList:{toggle() {}}};
});
get('axes').children = rows;
const context = vm.createContext({document:{getElementById:get, querySelectorAll:()=>[]},
  AbortController, URLSearchParams, setTimeout, clearTimeout, console, confirm:()=>true});
vm.runInContext(script, context);
const fixture = {armed:true, halted:false, moving:false, playing:false, pca:true, storage:true,
  dirty:false, base:60, targetBase:60, baseMin:-200, baseMax:200, pointCount:0, maxPoints:60,
  epoch:1, poseRevision:1, notice:'', servos:Array.from({length:5},()=>({value:110,target:110,start:90}))};
function render(s) { context.fixture=s; vm.runInContext('state=fixture; online=true; render(state);',context); }
function targets() {return rows.map(r=>Number(r.querySelector('[type=number]').value));}
render(fixture);
assert.deepEqual(targets(),[60,110,110,110,110,110]);
rows[1].querySelector('[type=number]').value=123;
render(fixture);
assert.equal(targets()[1],123,'normal status polling must preserve an unsent edit');
fixture.poseRevision++; fixture.moving=true; fixture.targetBase=0;
fixture.servos.forEach(s=>s.target=90);
render(fixture);
assert.deepEqual(targets(),[0,90,90,90,90,90],'home acceptance must reset all targets immediately');
assert.equal(rows[1].querySelector('[type=range]').value,90);
assert.equal(rows[1].querySelector('.readout').textContent,'110.0°','readout still reports current command');
fixture.poseRevision++; fixture.epoch++; fixture.halted=true; fixture.moving=false;
fixture.base=fixture.targetBase=35;
fixture.servos.forEach(s=>s.value=s.target=103.4);
render(fixture);
assert.deepEqual(targets(),[35,103,103,103,103,103],'stop must sync to stopped pose');
assert.equal(get('start').disabled,true);
fixture.poseRevision++; fixture.epoch++; fixture.armed=false;
render(fixture);
fixture.poseRevision++; fixture.armed=true; fixture.halted=false;
fixture.base=fixture.targetBase=0; fixture.servos.forEach(s=>s.value=s.target=90);
render(fixture);
assert.deepEqual(targets(),[0,90,90,90,90,90],'arming again must clear stale targets');
assert.equal(get('start').disabled,false);
get('moveMs').value='2.5'; get('holdMs').value='0.5';
assert.equal(vm.runInContext("readTime('moveMs')",context),2500);
assert.equal(vm.runInContext("readTime('holdMs')",context),500);
vm.runInContext("selectAxes('servos')",context);
assert.equal(rows[0].querySelector('.select-axis').checked,false);
assert.equal(get('selectedCount').textContent,'5 khớp được chọn');
let group=JSON.parse(vm.runInContext('JSON.stringify(collectGroup())',context));
assert.deepEqual(group,{mask:62,ms:2500,a1:90,a2:90,a3:90,a4:90,a5:90});
vm.runInContext("selectAxes('none')",context);
assert.equal(get('moveGroup').disabled,true);
assert.equal(vm.runInContext('collectGroup()',context),null);
rows[1].querySelector('.select-axis').checked=true;
rows[3].querySelector('.select-axis').checked=true;
rows[1].querySelector('[type=number]').value='105';
rows[3].querySelector('[type=number]').value='75';
group=JSON.parse(vm.runInContext('JSON.stringify(collectGroup())',context));
assert.deepEqual(group,{mask:10,ms:2500,a1:105,a3:75});
rows[3].querySelector('[type=number]').value='';
assert.equal(vm.runInContext('collectGroup()',context),null);
rows[3].querySelector('[type=number]').value='75';
fixture.moving=true; render(fixture);
assert.equal(get('moveGroup').disabled,true);
fixture.moving=false; fixture.halted=true; render(fixture);
assert.equal(get('moveGroup').disabled,true);
fixture.halted=false; render(fixture);
assert.equal(get('moveGroup').disabled,false);
console.log('PASS: web reset on arm/home/stop; preserve idle edits; current vs target; start button lock');
console.log('PASS: group selection masks, seconds conversion, empty/invalid input, moving/stop locks');
