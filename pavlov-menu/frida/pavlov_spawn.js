'use strict';
// Spawn-time loader for the II Pavlov Unreal/OpenXR menu.
// Writes libIIPavlovMenu.so into the app's own files dir via Frida, dlopens it
// there, then hooks the OpenXR loader and Vulkan dispatch entry points before
// the game's OpenXR session is created.
function log(s) { send({ t: 'log', m: String(s) }); }
function dbg(s) { send({ t: 'dbg', m: String(s) }); }

const DEFAULT_LIB_PATH = '__LIB_PATH__';
let LIB_PATH = DEFAULT_LIB_PATH;

let pvBind = null, pvXrWrapper = null, pvVkWrap = null, pvDebug = null;
let pvStop = null, pvShow = null, pvToggle = null, pvVisible = null, pvClick = null;
let pvFireParams = null, pvFireReady = null, pvPump = null, pvPumpReady = null;
let pvProcAddr = null, pvSetPumpTarget = null;
let fireHookTried = false, fireHookOk = false;
let pumpHookTried = false, pumpHookOk = false;
let lastPumpProbe = 0, pumpWaitLogged = false;
let fireHookAttempts = 0, fireHookNextTry = 0;
const FIRE_HOOK_MAX_ATTEMPTS = 3, FIRE_HOOK_RETRY_MS = 2000;
let pumpProbeAttempts = 0;
const PUMP_PROBE_MAX_ATTEMPTS = 100;  // ~20 s at the 200 ms probe interval
let bound = false, busy = false, libReady = false, xrHooked = false, vkHooked = false;
let boundInst = null;
let xrLoaderName = '';
let xrGipaAddr = null;
const xrCache = new Map();
const vkCache = new Map();
const xrDirectRefs = [];

function libc() { return Process.getModuleByName('libc.so'); }

function errno() {
  try {
    const e = libc().getExportByName('__errno');
    if (!e) return -999;
    const p = new NativeFunction(e, 'pointer', [])();
    return p.readS32();
  } catch (e) { return -998; }
}

// pavlov_test.py can only pass a best-effort path because `adb shell` cannot
// traverse app-private data dirs (0700). Resolve the real profile path inside
// Pavlov's own process from its UID (Android multiuser: uid = user * 100000 +
// appId) so user 0, user 10 and other profiles all work.
function runtimeUserId() {
  try {
    const f = new File('/proc/self/status', 'r');
    const s = f.readText(4096);
    f.close();
    const m = /^Uid:\s*(\d+)/m.exec(s);
    if (!m) return -1;
    const uid = parseInt(m[1], 10);
    if (uid >= 100000) return Math.floor(uid / 100000);
    if (uid >= 10000) return 0;
  } catch (e) { log('uid probe failed: ' + e); }
  return -1;
}

function libCandidates() {
  const out = [];
  const m = /^\/data\/(?:data|user\/\d+)\/([^\/]+)\/files\/([^\/]+)$/.exec(DEFAULT_LIB_PATH);
  if (m) {
    const uid = runtimeUserId();
    if (uid >= 0) out.push('/data/user/' + uid + '/' + m[1] + '/files/' + m[2]);
    out.push('/data/data/' + m[1] + '/files/' + m[2]);
  }
  out.push(DEFAULT_LIB_PATH);
  return out.filter(function (p, i) { return out.indexOf(p) === i; });
}

function ensureDir(path) {
  try {
    const mkdir = new NativeFunction(libc().getExportByName('mkdir'), 'int', ['pointer', 'int']);
    const r = mkdir(Memory.allocUtf8String(path), 0x1ff);
    if (r === 0) { log('mkdir ' + path + ' ok'); return true; }
    const e = errno();
    if (e === 17) return true; // EEXIST
    log('mkdir ' + path + ' failed errno=' + e);
    return false;
  } catch (e) { log('mkdir ' + path + ' err ' + e); return false; }
}

function writeBytes(path, bytes) {
  const open = new NativeFunction(libc().getExportByName('open'), 'int', ['pointer', 'int', 'int']);
  const write = new NativeFunction(libc().getExportByName('write'), 'int', ['int', 'pointer', 'size_t']);
  const close = new NativeFunction(libc().getExportByName('close'), 'int', ['int']);
  const fd = open(Memory.allocUtf8String(path), 0x241 /* O_WRONLY|O_CREAT|O_TRUNC */, 0x1ed);
  if (fd < 0) { log('open ' + path + ' failed fd=' + fd + ' errno=' + errno()); return false; }
  let off = 0;
  const u8 = new Uint8Array(bytes);
  const chunk = 65536;
  const buf = Memory.alloc(chunk);
  while (off < u8.length) {
    const n = Math.min(chunk, u8.length - off);
    buf.writeByteArray(u8.subarray(off, off + n));
    const w = write(fd, buf, n);
    if (w <= 0) { log('write failed at ' + off + ' ret ' + w + ' errno=' + errno()); close(fd); return false; }
    off += w;
  }
  close(fd);
  return true;
}

function initLib() {
  try {
    const dl = Process.getModuleByName('libdl.so');
    const dlopen = new NativeFunction(dl.getExportByName('dlopen'), 'pointer', ['pointer', 'int']);
    const dlsym = new NativeFunction(dl.getExportByName('dlsym'), 'pointer', ['pointer', 'pointer']);
    const dlerror = new NativeFunction(dl.getExportByName('dlerror'), 'pointer', []);
    const h = dlopen(Memory.allocUtf8String(LIB_PATH), 2 /* RTLD_NOW */);
    if (h.isNull()) {
      const e = dlerror();
      log('dlopen failed: ' + (e.isNull() ? '?' : e.readCString()));
      return false;
    }
    log('dlopen ok ' + h);
    function sym(name) {
      const p = dlsym(h, Memory.allocUtf8String(name));
      return p.isNull() ? null : p;
    }
    const pBind = sym('pv_bind');
    const pXr = sym('pv_xr_wrapper');
    const pVk = sym('pv_vk_wrapper');
    const pDbg = sym('pv_debug');
    const pStop = sym('pv_stop');
    const pShow = sym('pv_show');
    const pToggle = sym('pv_toggle');
    const pVisible = sym('pv_visible');
    const pClick = sym('pv_click_point');
    const pFire = sym('pv_fire_params');
    const pFireReady = sym('pv_fire_hook_ready');
    const pPump = sym('pv_game_pump');
    const pPumpReady = sym('pv_pump_hook_ready');
    const pProcAddr = sym('pv_process_event_addr');
    const pSetPumpTarget = sym('pv_set_pump_target');
    log('syms bind=' + pBind + ' xr=' + pXr + ' vk=' + pVk + ' dbg=' + pDbg +
        ' toggle=' + pToggle + ' show=' + pShow + ' visible=' + pVisible + ' click=' + pClick +
        ' fire=' + pFire + ' fireReady=' + pFireReady + ' pump=' + pPump + ' pumpReady=' + pPumpReady +
        ' procAddr=' + pProcAddr + ' setPumpTarget=' + pSetPumpTarget);
    if (!pBind || !pXr || !pVk || !pDbg) { log('missing required exports'); return false; }
    pvBind = new NativeFunction(pBind, 'int', ['pointer', 'pointer']);
    pvXrWrapper = new NativeFunction(pXr, 'pointer', ['pointer']);
    pvVkWrap = new NativeFunction(pVk, 'pointer', ['pointer', 'pointer']);
    pvDebug = new NativeFunction(pDbg, 'pointer', []);
    if (pStop) pvStop = new NativeFunction(pStop, 'void', []);
    if (pShow) pvShow = new NativeFunction(pShow, 'void', ['int']);
    if (pToggle) pvToggle = new NativeFunction(pToggle, 'void', []);
    if (pVisible) pvVisible = new NativeFunction(pVisible, 'int', []);
    if (pClick) pvClick = new NativeFunction(pClick, 'int', ['int', 'int', 'int']);
    if (pFire) pvFireParams = new NativeFunction(pFire, 'int', ['pointer', 'pointer']);
    else fireHookTried = true;
    if (pFireReady) pvFireReady = new NativeFunction(pFireReady, 'void', ['int']);
    if (pPump) pvPump = new NativeFunction(pPump, 'void', []);
    else pumpHookTried = true;
    if (pPumpReady) pvPumpReady = new NativeFunction(pPumpReady, 'void', ['int']);
    if (pProcAddr) pvProcAddr = new NativeFunction(pProcAddr, 'pointer', []);
    if (pSetPumpTarget) pvSetPumpTarget = new NativeFunction(pSetPumpTarget, 'void', ['pointer']);
    libReady = true;
    return true;
  } catch (e) {
    log('initLib error: ' + e.stack);
    return false;
  }
}

recv('lib', function (msg, data) {
  try {
    if (!data) { log('lib recv: no data'); send({ t: 'lib-ready', ok: false }); return; }
    const bytes = data instanceof ArrayBuffer ? data : data.buffer.slice(data.byteOffset, data.byteOffset + data.byteLength);
    const cands = libCandidates();
    let ok = false;
    for (let i = 0; i < cands.length && !ok; i++) {
      const path = cands[i];
      const dir = path.substring(0, path.lastIndexOf('/'));
      if (!ensureDir(dir)) continue;
      ok = writeBytes(path, bytes);
      if (ok) LIB_PATH = path;
    }
    log('lib written ' + bytes.byteLength + ' bytes ok=' + ok);
    if (ok) {
      log('lib path ' + LIB_PATH);
      initLib();
    }
    send({ t: 'lib-ready', ok: ok && libReady });
  } catch (e) {
    log('lib recv error: ' + e.stack);
    send({ t: 'lib-ready', ok: false });
  }
});

function xrWrap(name) {
  if (!pvXrWrapper) return null;
  if (xrCache.has(name)) return xrCache.get(name);
  const p = pvXrWrapper(Memory.allocUtf8String(name));
  if (p.isNull()) return null;
  xrCache.set(name, p);
  return p;
}

function vkWrap(name, original) {
  if (!pvVkWrap) return original;
  if (vkCache.has(name)) return vkCache.get(name);
  const p = pvVkWrap(Memory.allocUtf8String(name), original);
  if (p.isNull()) return original;
  vkCache.set(name, p);
  return p;
}

const XR_WRAPPED = new Set([
  'xrCreateSession', 'xrDestroySession', 'xrDestroyInstance', 'xrEndFrame', 'xrPollEvent',
  'xrSuggestInteractionProfileBindings', 'xrCreateAction', 'xrGetActionStateFloat',
  'xrGetActionStateBoolean', 'xrGetActionStateVector2f', 'xrAttachSessionActionSets',
  'xrSyncActions', 'xrCreateActionSpace'
]);

// Direct loader-export hooks cover game code that resolves OpenXR symbols at
// link/dlsym time instead of going through xrGetInstanceProcAddr. Until
// pv_bind has run the callback falls back to the saved original function.
const XR_DIRECT_SIGNATURES = {
  xrCreateSession: ['pointer', 'pointer', 'pointer'],
  xrDestroySession: ['pointer'],
  xrDestroyInstance: ['pointer'],
  xrEndFrame: ['pointer', 'pointer'],
  xrPollEvent: ['pointer', 'pointer'],
  xrSuggestInteractionProfileBindings: ['pointer', 'pointer'],
  xrCreateAction: ['pointer', 'pointer', 'pointer'],
  xrGetActionStateFloat: ['pointer', 'pointer', 'pointer'],
  xrGetActionStateBoolean: ['pointer', 'pointer', 'pointer'],
  xrGetActionStateVector2f: ['pointer', 'pointer', 'pointer'],
  xrAttachSessionActionSets: ['pointer', 'pointer'],
  xrSyncActions: ['pointer', 'pointer'],
  xrCreateActionSpace: ['pointer', 'pointer', 'pointer']
};
const xrDirectHooked = new Set();

// Bind the C++ overlay to the OpenXR instance. Called from the gipa hook on
// the first instance-level lookup, or from the direct xrCreateSession hook if
// the game never resolves its entry points through gipa.
function tryBind(inst, gipaAddr, via) {
  if (busy || !inst || inst.isNull() || !gipaAddr || !pvBind) return;
  if (bound && boundInst && inst.equals(boundInst)) return;
  busy = true;
  try {
    const r = pvBind(inst, gipaAddr);
    let d = '';
    try { d = pvDebug().readCString(); } catch (e) { }
    log('pv_bind via ' + via + ' -> ' + r + ' (' + d + ')');
    if (r) { bound = true; boundInst = inst; }
  } catch (e) {
    log('pv_bind threw: ' + e.stack);
  }
  busy = false;
}

function installDirectXrHooks(mod) {
  for (const name of Object.keys(XR_DIRECT_SIGNATURES)) {
    if (xrDirectHooked.has(name)) continue;
    const argTypes = XR_DIRECT_SIGNATURES[name];
    let exp = null;
    try { exp = mod.findExportByName(name); } catch (e) { }
    if (!exp) { log('direct xr hook missing export ' + name + ' in ' + mod.name); continue; }
    // Must be created before Interceptor.replace so the callback can invoke
    // the original export without recursing back into the replacement.
    const original = new NativeFunction(exp, 'int', argTypes);
    let cachedFn = null;
    const cb = new NativeCallback(function () {
      const args = [];
      for (let i = 0; i < arguments.length; i++) args.push(arguments[i]);
      if (!busy && name === 'xrCreateSession' && args.length >= 2 && args[0] && !args[0].isNull() &&
          (!bound || !boundInst || !args[0].equals(boundInst)) && xrGipaAddr) {
        tryBind(args[0], xrGipaAddr, 'direct');
      }
      if (!busy && name === 'xrSuggestInteractionProfileBindings' && args.length >= 1 && args[0] && !args[0].isNull() &&
          (!bound || !boundInst || !args[0].equals(boundInst)) && xrGipaAddr) {
        // Bind on the game's very first profile suggestion so our action
        // bindings are merged into its call instead of replacing them.
        tryBind(args[0], xrGipaAddr, 'direct-suggest');
      }
      if (bound) {
        try {
          if (!cachedFn) {
            const w = xrWrap(name);
            if (w && !w.isNull()) cachedFn = new NativeFunction(w, 'int', argTypes);
          }
          if (cachedFn) return cachedFn.apply(null, args);
        } catch (e) {
          log('direct xr ' + name + ' wrapper error: ' + e);
        }
      }
      try { return original.apply(null, args); } catch (e) {
        log('direct xr ' + name + ' original error: ' + e);
        return -1;
      }
    }, 'int', argTypes);
    try {
      Interceptor.replace(exp, cb);
      xrDirectRefs.push({ name: name, cb: cb, original: original });
      xrDirectHooked.add(name);
      log('direct xr hook ' + name + ' @ ' + exp);
    } catch (e) {
      log('direct xr hook ' + name + ' failed: ' + e);
    }
  }
}

function hookXr(mod) {
  if (xrHooked) return;
  const gipa = mod.findExportByName('xrGetInstanceProcAddr');
  if (!gipa) { log('xrGetInstanceProcAddr export missing in ' + mod.name); return; }
  xrHooked = true;
  xrLoaderName = mod.name;
  xrGipaAddr = gipa;
  installDirectXrHooks(mod);
  log('hooking xrGetInstanceProcAddr in ' + mod.name + ' @ ' + gipa);
  Interceptor.attach(gipa, {
    onEnter(args) {
      this.fn = null;
      this.outPtr = args[2];
      try { this.fn = args[1].isNull() ? null : args[1].readCString(); } catch (e) { }
      if (!busy && !args[0].isNull() && (!bound || !boundInst || !args[0].equals(boundInst)))
        tryBind(args[0], gipa, 'gipa');
    },
    onLeave(retval) {
      if (busy || !bound || !this.fn || !this.outPtr || this.outPtr.isNull()) return;
      if (retval.toInt32() < 0) return;
      if (!XR_WRAPPED.has(this.fn)) return;
      try {
        const w = xrWrap(this.fn);
        if (w && !w.isNull()) this.outPtr.writePointer(w);
      } catch (e) { log('xr wrap error ' + this.fn + ': ' + e); }
    }
  });
}

function hookVk(mod) {
  if (vkHooked) return;
  for (const fnName of ['vkGetDeviceProcAddr', 'vkGetInstanceProcAddr']) {
    let exp = null;
    try { exp = mod.findExportByName(fnName); } catch (e) { }
    if (!exp) { log(fnName + ' missing in ' + mod.name); continue; }
    if (!vkHooked) { vkHooked = true; log('hooking ' + fnName + ' in ' + mod.name + ' @ ' + exp); }
    Interceptor.attach(exp, {
      onEnter(args) {
        this.fn = null;
        try { this.fn = args[1].isNull() ? null : args[1].readCString(); } catch (e) { }
      },
      onLeave(retval) {
        if (!this.fn || retval.isNull()) return;
        const n = this.fn;
        if (n === 'vkQueueSubmit' || n === 'vkQueueSubmit2' || n === 'vkQueueSubmit2KHR' ||
            n === 'vkQueueWaitIdle' || n === 'vkQueueBindSparse' || n === 'vkQueuePresentKHR') {
          try {
            const w = vkWrap(n, retval);
            if (w && !w.isNull()) retval.replace(w);
          } catch (e) { log('vk wrap error ' + n + ': ' + e); }
        }
      }
    });
  }
}

// Authoritative bullet-spawn hook. When Pavlov has local authority (offline or
// locally hosted private lobby) the gun Fired path calls the native bullet-spawn
// implementation with params+0 = shooter pawn and params+8 = the aim vector in
// avatar-local space. The native callback redirects that vector to the current
// aim target before the game computes HitLocation/velocity.
//
// Game updates move native code, so the function is located at runtime by its
// position-independent 88-byte entry signature (expected unique in the verified
// build). Scan executable libUnreal mappings only. The scan is retried a
// bounded number of times (the mapping may still be settling right after
// launch); an ambiguous match or a missing signature leaves fire-time aim
// disabled with a log, and the bullet-velocity fallback remains.
const FIRE_HOOK_PATTERN =
  'ee 0f 16 fc ed 33 01 6d eb 2b 02 6d e9 23 03 6d fd 7b 04 a9 fd 03 01 91 ' +
  'fc 6f 05 a9 fa 67 06 a9 f8 5f 07 a9 f6 57 08 a9 f4 4f 09 a9 ff 83 09 d1 ' +
  '5a d0 3b d5 f3 03 00 aa 48 17 40 f9 f4 03 01 aa a8 83 1a f8 00 03 00 b4 ' +
  '68 02 40 f9 e0 03 13 aa 08 91 42 f9 00 01 3f d6';

function findFireHookTargets(mod) {
  const out = [];
  let maps = '';
  try {
    const f = new File('/proc/self/maps', 'r');
    maps = f.readText();
    f.close();
  } catch (e) {
    log('fire hook maps read failed: ' + e);
    return out;
  }
  const rows = maps.split('\n');
  for (const row of rows) {
    if (row.indexOf(mod.name) < 0) continue;
    const m = /^([0-9a-f]+)-([0-9a-f]+)\s+([rwxps-]{4})/.exec(row);
    if (!m || m[3].indexOf('x') < 0) continue;
    const loNum = parseInt(m[1], 16);
    const hiNum = parseInt(m[2], 16);
    const size = hiNum - loNum;
    if (!isFinite(loNum) || !isFinite(hiNum) || size <= 0) continue;
    const lo = ptr(loNum);
    try {
      const hits = Memory.scanSync(lo, size, FIRE_HOOK_PATTERN);
      for (const h of hits) out.push(h.address.sub(mod.base));
    } catch (e) {
      log('fire hook scan failed @ ' + lo + ': ' + e);
    }
  }
  return out;
}

function hookFire(mod) {
  if (fireHookTried || fireHookOk) return;
  const now = Date.now();
  if (now < fireHookNextTry) return;
  fireHookAttempts++;
  try {
    const offs = findFireHookTargets(mod);
    if (offs.length === 0) {
      if (fireHookAttempts >= FIRE_HOOK_MAX_ATTEMPTS) {
        fireHookTried = true;
        log('fire hook target not found in ' + mod.name + ' after ' + fireHookAttempts +
            ' scans (entry signature changed); fire-time aim disabled');
      } else {
        fireHookNextTry = Date.now() + FIRE_HOOK_RETRY_MS;
        log('fire hook target not found in ' + mod.name + ' (scan ' + fireHookAttempts + '/' +
            FIRE_HOOK_MAX_ATTEMPTS + '); retrying');
      }
      return;
    }
    if (offs.length !== 1) {
      fireHookTried = true;
      log('fire hook signature is ambiguous in ' + mod.name + ' (' + offs.length +
          ' matches); refusing to hook, fire-time aim disabled');
      return;
    }
    const off = offs[0];
    const addr = mod.base.add(off);
    Interceptor.attach(addr, {
      onEnter(args) {
        try { pvFireParams(args[0], args[1]); } catch (e) { }
      }
    });
    fireHookOk = true;
    fireHookTried = true;
    if (pvFireReady) pvFireReady(1);
    log('fire hook attached in ' + mod.name + ' @ +0x' + off.toString(16) +
        ' (matches=1, scan ' + fireHookAttempts + ')');
  } catch (e) {
    fireHookTried = true;
    log('fire hook failed: ' + e.stack);
  }
}

// Game-thread pump hook. The ProcessEvent wrapper (UObject::ProcessEvent) runs
// constantly on the game thread; its entry calls pv_game_pump(), which executes
// queued spawner/OP-action calls on this thread instead of the OpenXR overlay
// thread. The native library resolves ProcessEvent from the live vtable slot
// (so it survives game updates) and exports that address; we register it, hook
// it, then signal readiness so the native prologue validation accepts the
// Interceptor-rewritten entry instructions.
let pumpInCall = false;

function hookPump(mod) {
  if (pumpHookTried || pumpHookOk) return;
  if (!pvProcAddr || !pvSetPumpTarget) {
    pumpHookTried = true;
    log('game pump hook disabled: library lacks pv_process_event_addr/pv_set_pump_target');
    return;
  }
  const now = Date.now();
  if (now - lastPumpProbe < 200) return;
  lastPumpProbe = now;
  pumpProbeAttempts++;
  if (pumpProbeAttempts > PUMP_PROBE_MAX_ATTEMPTS) {
    pumpHookTried = true;
    log('game pump hook gave up after ' + PUMP_PROBE_MAX_ATTEMPTS +
        ' ProcessEvent resolution probes; queued actions will be skipped');
    return;
  }
  let addr = null;
  try {
    const p = pvProcAddr();
    if (p && !p.isNull()) addr = p;
  } catch (e) { log('process event addr query failed: ' + e); }
  if (!addr) {
    if (!pumpWaitLogged) {
      pumpWaitLogged = true;
      log('game pump hook waiting for ProcessEvent resolution');
    }
    return;
  }
  try {
    pvSetPumpTarget(addr);
    Interceptor.attach(addr, {
      onEnter(args) {
        if (pumpInCall) return;
        pumpInCall = true;
        try { pvPump(); } catch (e) { } finally { pumpInCall = false; }
      }
    });
    pumpHookOk = true;
    pumpHookTried = true;
    if (pvPumpReady) pvPumpReady(1);
    log('game pump hook attached in ' + mod.name + ' @ ' + addr +
        ' (off=+0x' + addr.sub(mod.base).toString(16) + ')');
  } catch (e) {
    pumpHookTried = true;
    log('game pump hook failed: ' + e.stack);
  }
}

const poll = setInterval(function () {
  if (!xrHooked) {
    let m = null;
    try { m = Process.findModuleByName('libopenxr_loader.so'); } catch (e) { }
    if (!m) {
      try { m = Process.findModuleByName('libopenxr_loader_real.so'); } catch (e) { }
    }
    if (m) hookXr(m);
  }
  if (!vkHooked) {
    let m = null; try { m = Process.findModuleByName('libvulkan.so'); } catch (e) { }
    if (m) hookVk(m);
  }
  if (!fireHookTried || !pumpHookTried) {
    let m = null;
    try { m = Process.findModuleByName('libUnreal.so'); } catch (e) { }
    if (m) {
      if (!fireHookTried && pvFireParams) hookFire(m);
      if (!pumpHookTried && pvPump) hookPump(m);
    }
  }
  if (xrHooked && vkHooked && fireHookTried && pumpHookTried) clearInterval(poll);
}, 4);

let lastDbg = '';
const dbgTimer = setInterval(function () {
  if (!pvDebug) return;
  try {
    const s = pvDebug().readCString();
    if (s !== lastDbg) { lastDbg = s; dbg(s); }
  } catch (e) { }
}, 250);

function readDebug() {
  if (!pvDebug) return '';
  try { return pvDebug().readCString(); } catch (e) { return 'ERR ' + e; }
}

rpc.exports = {
  state() {
    return {
      libReady: libReady, bound: bound, xrHooked: xrHooked, vkHooked: vkHooked,
      xrLoaderName: xrLoaderName, libPath: LIB_PATH, debug: readDebug(),
      fireHooked: fireHookOk, pumpHooked: pumpHookOk,
      visible: pvVisible ? pvVisible() : -1
    };
  },
  debug() { return readDebug(); },
  visible() { return pvVisible ? pvVisible() : -1; },
  toggle() { if (pvToggle) pvToggle(); return pvVisible ? pvVisible() : -1; },
  show(v) { if (pvShow) pvShow(v ? 1 : 0); return pvVisible ? pvVisible() : -1; },
  click(x, y, down) { return pvClick ? pvClick(x, y, down ? 1 : 0) : 0; },
  stop() { if (pvStop) pvStop(); return 0; }
};
