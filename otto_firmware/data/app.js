// ============================================================================
// OTTO CONTROL - front-end logic
// ============================================================================

const SERVO_DEFS = [
  {id:'head',       label:'Head'},
  {id:'leftHand',   label:'Left Hand'},
  {id:'rightHand',  label:'Right Hand'},
  {id:'leftLeg',    label:'Left Leg'},
  {id:'rightLeg',   label:'Right Leg'},
  {id:'leftWheel',  label:'Left Wheel'},
  {id:'rightWheel', label:'Right Wheel'},
];

// ---- build servo sliders ----------------------------------------------
const servoContainer = document.getElementById('servoContainer');
SERVO_DEFS.forEach(s => {
  const row = document.createElement('div');
  row.className = 'servo-row';
  row.innerHTML = `
    <div class="servo-label"><span>${s.label}</span><span class="val" id="val_${s.id}">90&deg;</span></div>
    <input type="range" min="0" max="180" value="90" id="slider_${s.id}">
  `;
  servoContainer.appendChild(row);
  row.querySelector('input').addEventListener('input', (e) => {
    document.getElementById('val_' + s.id).innerHTML = e.target.value + '&deg;';
    send({type:'servo', id:s.id, angle: parseInt(e.target.value)});
  });
});

// ---- WebSocket -----------------------------------------------------------
let socket, reconnectDelay = 1000;

function connectWS() {
  const proto = location.protocol === 'https:' ? 'wss://' : 'ws://';
  socket = new WebSocket(proto + location.hostname + '/ws');
  socket.onopen  = () => { setConnected(true); reconnectDelay = 1000; };
  socket.onclose = () => { setConnected(false); setTimeout(connectWS, reconnectDelay); reconnectDelay = Math.min(reconnectDelay * 1.5, 8000); };
  socket.onerror = () => socket.close();
  socket.onmessage = (evt) => {
    try { handleMessage(JSON.parse(evt.data)); } catch (e) { /* ignore malformed frame */ }
  };
}

function setConnected(state) {
  document.getElementById('connDot').classList.toggle('on', state);
  document.getElementById('connText').textContent = state ? 'Connected' : 'Disconnected';
}

function send(obj) {
  if (socket && socket.readyState === WebSocket.OPEN) socket.send(JSON.stringify(obj));
}

function formatUptime(ms) {
  let s = Math.floor(ms / 1000);
  const h = Math.floor(s / 3600); s %= 3600;
  const m = Math.floor(s / 60); s %= 60;
  return `${h}h ${m}m ${s}s`;
}

function handleMessage(msg) {
  if (msg.type === 'status') {
    document.getElementById('diagHeap').textContent   = msg.heap + ' bytes';
    document.getElementById('diagRssi').textContent    = msg.rssi + ' dBm';
    document.getElementById('diagIp').textContent      = msg.ip;
    document.getElementById('diagUptime').textContent  = formatUptime(msg.uptime);
    document.getElementById('diagServos').textContent  = msg.servosOk + '/7 OK';
    document.getElementById('diagMode').textContent    = msg.mode;
    document.getElementById('diagObstacle').textContent= msg.obstacleAvoid ? 'ON' : 'OFF';
    document.getElementById('diagDance').textContent   = msg.danceMode ? 'ON' : 'OFF';

    document.getElementById('rssiVal').textContent = msg.rssi + ' dBm';
    document.getElementById('modeVal').textContent  = msg.mode === 'walk' ? 'Walk' : 'Wheel';
    document.getElementById('distanceVal').textContent = msg.distanceCm > 0 ? msg.distanceCm.toFixed(0) + ' cm' : '-- cm';

    // keep mode buttons + obstacle toggle in sync if changed from another tab
    document.getElementById('btnWheelMode').classList.toggle('active', msg.mode !== 'walk');
    document.getElementById('btnWalkMode').classList.toggle('active', msg.mode === 'walk');
    document.getElementById('toggleObstacle').checked = !!msg.obstacleAvoid;
  }
  else if (msg.type === 'servoUpdate') {
    const slider = document.getElementById('slider_' + msg.id);
    const val = document.getElementById('val_' + msg.id);
    if (slider) slider.value = msg.angle;
    if (val) val.innerHTML = msg.angle + '&deg;';
  }
}

// ---- circular D-pad (pointer-based, works for mouse + touch) -------------
const dpad = document.getElementById('dpad');
const dpadLabel = document.getElementById('dpadLabel');
let activeDir = null;

function setDir(dir) {
  if (dir === activeDir) return;
  activeDir = dir;
  document.querySelectorAll('.dpad-zone').forEach(z => z.classList.toggle('pressed', z.dataset.dir === dir));
  dpadLabel.textContent = dir ? dir.toUpperCase() : 'STOP';
  send({type:'move', dir: dir || 'stop'});
}

function dirFromPointer(clientX, clientY) {
  const rect = dpad.getBoundingClientRect();
  const cx = rect.left + rect.width / 2;
  const cy = rect.top + rect.height / 2;
  const dx = clientX - cx, dy = clientY - cy;
  const dist = Math.hypot(dx, dy);
  if (dist < rect.width * 0.18) return null; // dead-zone at the very center
  const angle = Math.atan2(dy, dx) * 180 / Math.PI; // -180..180, 0 = right
  if (angle > -45 && angle <= 45)   return 'right';
  if (angle > 45 && angle <= 135)   return 'backward';
  if (angle > 135 || angle <= -135) return 'left';
  return 'forward';
}

function pointerActive(e) {
  const dir = dirFromPointer(e.clientX, e.clientY);
  setDir(dir);
}

dpad.addEventListener('pointerdown', (e) => { dpad.setPointerCapture(e.pointerId); pointerActive(e); });
dpad.addEventListener('pointermove', (e) => { if (e.pressure > 0 || e.buttons > 0) pointerActive(e); });
dpad.addEventListener('pointerup',   () => setDir(null));
dpad.addEventListener('pointercancel', () => setDir(null));
dpad.addEventListener('pointerleave', (e) => { if (e.buttons === 0) setDir(null); });

// ---- quick-action tiles -----------------------------------------------
document.querySelectorAll('.tile[data-preset]').forEach(btn => {
  btn.addEventListener('click', () => send({type:'preset', name: btn.dataset.preset}));
});
// Dance is a ONE-SHOT trigger now: firmware plays exactly one sequence
// then auto-stops, so the button always just fires a fresh "start".
document.getElementById('tileDance').addEventListener('click', () => {
  send({type:'toggle', feature:'dance', state: true});
});
document.getElementById('tileFace').addEventListener('click', () => showTab('face'));

// ---- Home / Reset ---------------------------------------------------------
document.getElementById('btnHome').addEventListener('click', () => send({type:'preset', name:'home'}));
document.getElementById('btnReset').addEventListener('click', () => send({type:'preset', name:'reset'}));

// ---- mode switch --------------------------------------------------------
document.getElementById('btnWheelMode').addEventListener('click', () => setMode('wheel'));
document.getElementById('btnWalkMode').addEventListener('click', () => setMode('walk'));
function setMode(mode) {
  send({type:'mode', value: mode});
  document.getElementById('btnWheelMode').classList.toggle('active', mode === 'wheel');
  document.getElementById('btnWalkMode').classList.toggle('active', mode === 'walk');
}

// ---- feature toggles ------------------------------------------------------
document.getElementById('toggleObstacle').addEventListener('change', (e) => {
  send({type:'toggle', feature:'obstacleAvoid', state: e.target.checked});
});

// ---- servo presets / center-all -------------------------------------------
document.getElementById('btnCenter').addEventListener('click', () => send({type:'preset', name:'center'}));

// ---- OLED face buttons ------------------------------------------------------
document.querySelectorAll('#faceButtons button').forEach(btn => {
  btn.addEventListener('click', () => send({type:'oled', expr: btn.dataset.expr}));
});

// ---- OTA firmware update ----------------------------------------------
document.getElementById('btnOtaUpload').addEventListener('click', () => {
  const fileInput = document.getElementById('otaFile');
  const statusEl = document.getElementById('otaStatus');
  const fillEl = document.getElementById('otaProgressFill');
  if (!fileInput.files.length) { statusEl.textContent = 'Choose a .bin file first'; return; }

  const formData = new FormData();
  formData.append('update', fileInput.files[0]);

  const xhr = new XMLHttpRequest();
  xhr.open('POST', '/update');
  xhr.upload.onprogress = (e) => {
    if (e.lengthComputable) {
      const pct = Math.round((e.loaded / e.total) * 100);
      fillEl.style.width = pct + '%';
      statusEl.textContent = pct + '%';
    }
  };
  xhr.onload = () => {
    statusEl.textContent = xhr.status === 200 ? 'Success - rebooting...' : 'Failed (see Serial log)';
  };
  xhr.onerror = () => { statusEl.textContent = 'Upload error - connection lost'; };
  statusEl.textContent = 'Uploading...';
  fillEl.style.width = '0%';
  xhr.send(formData);
});

// ---- tab bar ----------------------------------------------------------------
function showTab(name) {
  document.querySelectorAll('.tab-panel').forEach(p => p.hidden = true);
  document.querySelectorAll('.tab').forEach(t => t.classList.toggle('active', t.dataset.tab === name));
  const panel = document.getElementById('panel-' + name);
  if (panel) panel.hidden = false;
}
document.querySelectorAll('.tab').forEach(t => t.addEventListener('click', () => showTab(t.dataset.tab)));

// hamburger just cycles to diagnostics for quick access; back arrow returns to control
document.getElementById('btnMenu').addEventListener('click', () => showTab('diag'));
document.getElementById('btnBack').addEventListener('click', () => showTab('control'));

connectWS();
