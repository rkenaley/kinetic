import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const wasmPath = path.resolve(__dirname, '../web-simulator/kinetic.wasm');
const wasmBytes = fs.readFileSync(wasmPath);

const { instance } = await WebAssembly.instantiate(wasmBytes, {});
const ex = instance.exports;

if (typeof ex._initialize === 'function') {
  ex._initialize();
}

const expectedHash = (12 << 16) | (24 << 8) | 36;
assert.equal(ex.wasm_struct_layout_hash(), expectedHash, 'ABI struct layout mismatch');
assert.equal(ex.wasm_init(0n), 1, 'wasm_init failed');

const inPtr = ex.wasm_in_ptr();
const outPtr = ex.wasm_out_ptr();
const telemPtr = ex.wasm_telem_ptr();
const cmdPtr = ex.wasm_cmd_ptr();
const respPtr = ex.wasm_resp_ptr();

const encoder = new TextEncoder();
const decoder = new TextDecoder();

function runCmd(nowUs, cmd) {
  const bytes = encoder.encode(cmd);
  const cmdMem = new Uint8Array(ex.memory.buffer, cmdPtr, 256);
  cmdMem.fill(0);
  cmdMem.set(bytes.subarray(0, 255));
  const n = ex.wasm_handle_cmd(BigInt(nowUs));
  const respMem = new Uint8Array(ex.memory.buffer, respPtr, n);
  return decoder.decode(respMem).trim();
}

function setInputs({ triggerRaw = 0, eyeBallRaw = 1, tourneyLock = 0, batteryMv = 4000 }) {
  const dv = new DataView(ex.memory.buffer);
  dv.setUint8(inPtr + 0, triggerRaw ? 1 : 0);
  dv.setUint8(inPtr + 1, eyeBallRaw ? 1 : 0);
  dv.setUint8(inPtr + 2, tourneyLock ? 1 : 0);
  dv.setUint8(inPtr + 3, 0);
  dv.setUint16(inPtr + 4, 0, true);
  dv.setUint16(inPtr + 6, 0, true);
  dv.setUint16(inPtr + 8, 0, true);
  dv.setUint16(inPtr + 10, batteryMv, true);
}

function readSolenoidActive() {
  const dv = new DataView(ex.memory.buffer);
  return dv.getUint8(outPtr + 10) !== 0;
}

function readTelem() {
  const dv = new DataView(ex.memory.buffer);
  return {
    sessionShots: dv.getUint32(telemPtr + 0, true),
    rampingActive: dv.getUint8(telemPtr + 33) !== 0,
  };
}

// 1. Protocol checks
const info = JSON.parse(runCmd(0, 'GET INFO'));
assert.equal(info.fw, 'kinetic-1.0.0');
assert.equal(info.nxl_floor_us, 95239);
assert.equal(runCmd(0, 'SET dwell_tenths_ms 100'), 'OK');

// 2. 4-pull NXL string in WASM
const pulls = [100_000, 260_000, 420_000, 580_000];
const shots = [];
let prevSol = false;

for (let t = 0; t <= 950_000; t += 500) {
  const trig = pulls.some((p) => t >= p && t < p + 20_000);
  let ball = true;
  if (shots.length > 0) {
    const dtShot = t - shots[shots.length - 1];
    if (dtShot >= 3000 && dtShot < 10_000) ball = false;
  }
  setInputs({ triggerRaw: trig ? 1 : 0, eyeBallRaw: ball ? 1 : 0, tourneyLock: 1 });
  ex.wasm_tick(BigInt(t));
  const sol = readSolenoidActive();
  if (sol && !prevSol) {
    shots.push(t);
  }
  prevSol = sol;
}

assert.ok(shots.length >= 5, `Expected >=5 shots, got ${shots.length}`);
for (let i = 1; i < shots.length; i++) {
  assert.ok(shots[i] - shots[i - 1] >= 95239, 'Violated NXL 95239 us floor');
}
assert.ok(shots[shots.length - 1] <= 780_000, 'Trailing uncommanded shot after sustain cutoff');

const telem = readTelem();
assert.equal(telem.sessionShots, shots.length);
assert.equal(telem.rampingActive, false);

// 3. Tournament lock blocks ROF writes
assert.equal(runCmd(950_000, 'SET rof_cap_eyes_on_tenths 180'), 'ERR TOURNEY_LOCKED');

console.log(`WASM test passed (${shots.length} shots, zero errors).`);
