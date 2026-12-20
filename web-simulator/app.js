(function () {
  "use strict";

  const PARAM_SPECS = {
    firing: [
      { key: "fire_mode", type: "mode" },
      { key: "rof_cap_eyes_on_tenths", min: 0, max: 250, step: 1 },
      { key: "rof_cap_eyes_off_tenths", min: 40, max: 150, step: 1 },
      { key: "ramp_kick_in_shots", min: 2, max: 6, step: 1 },
      { key: "ramp_kick_in_bps_tenths", min: 30, max: 80, step: 1 },
      { key: "ramp_sustain_bps_tenths", min: 30, max: 80, step: 1 }
    ],
    trigger: [
      { key: "pull_time_tenths_ms", min: 5, max: 200, step: 1 },
      { key: "release_time_tenths_ms", min: 5, max: 200, step: 1 },
      { key: "debounce_tenths_ms", min: 10, max: 300, step: 5 },
      { key: "slow_pull_extra_tenths_ms", min: 0, max: 150, step: 5 },
      { key: "cycle_inhibit_ms", min: 0, max: 40, step: 1 }
    ],
    eyes: [
      { key: "eye_mode", min: 0, max: 3, step: 1 },
      { key: "empty_time_tenths_ms", min: 5, max: 200, step: 1 },
      { key: "bip_delay_tenths_ms", min: 5, max: 200, step: 1 }
    ],
    valve: [
      { key: "dwell_tenths_ms", min: 10, max: 300, step: 1 },
      { key: "fsdo_dwell_tenths_ms", min: 0, max: 100, step: 1 },
      { key: "fsdo_idle_sec", min: 5, max: 120, step: 1 },
      { key: "peak_hold_enable", min: 0, max: 1, step: 1 },
      { key: "hold_duty_pct", min: 20, max: 100, step: 5 }
    ]
  };

  let lang = "en";
  let ex = null;
  let inPtr = 0, outPtr = 0, telemPtr = 0, cmdPtr = 0, respPtr = 0;
  const enc = new TextEncoder();
  const dec = new TextDecoder();
  const transport = new window.KineticTransport();
  let hwPollTimer = null;
  let lastHwTelem = null;
  let lastFireMode = 0;

  let nowUs = 0;
  let manualTrigger = false;
  let bounceUntilUs = 0;
  let autoWalkBps = 0;
  let nextWalkPullUs = 0;
  let tourneyLock = false;
  let batteryMv = 4000;
  let loaderMode = "force"; // force, gravity, empty, fault
  let eyeHw = 0; // 0 digital, 1 analog
  let sunlight = false;
  let scopePaused = false;

  // Virtual 3VDC 0.35W SMC S070B-R pilot coil (R=25.7 Ohm, ~117 mA @ 3V / ~144 mA @ 3.7V) + bolt model
  let coilCurrentMa = 0;
  let prevSolActive = false;
  let lastShotStartUs = -1;
  let nextBallReadyUs = 0;
  const shotStampsUs = [];

  const SCOPE_LEN = 500; // 500 samples @ 500 us = 250 ms window
  const scopeBuf = [];

  function t(key) {
    return window.KINETIC_I18N[lang]?.[key] ?? window.KINETIC_I18N.en[key] ?? key;
  }

  async function runCmd(cmd) {
    if (transport.isConnected()) {
      try {
        const resp = await transport.sendCommand(cmd);
        logCli(`> [${transport.mode.toUpperCase()}] ${cmd}\n${resp}`);
        return resp;
      } catch (err) {
        logCli(`! [${transport.mode.toUpperCase()}] ${err.message}`);
        return "";
      }
    }
    if (!ex) return "";
    const bytes = enc.encode(cmd);
    const cmdMem = new Uint8Array(ex.memory.buffer, cmdPtr, 256);
    cmdMem.fill(0);
    cmdMem.set(bytes.subarray(0, 255));
    const n = ex.wasm_handle_cmd(BigInt(Math.floor(nowUs)));
    const resp = dec.decode(new Uint8Array(ex.memory.buffer, respPtr, n)).trim();
    logCli(`> ${cmd}\n${resp}`);
    return resp;
  }

  function updateConnUi() {
    const dict = window.KINETIC_I18N[lang] || window.KINETIC_I18N.en;
    const badge = document.getElementById("connBadge");
    const discBtn = document.getElementById("connDiscBtn");
    const serialBtn = document.getElementById("connSerialBtn");
    const bleBtn = document.getElementById("connBleBtn");
    if (transport.mode === "serial") {
      badge.textContent = "USB SERIAL";
      badge.classList.add("hw-live");
      discBtn.hidden = false;
      serialBtn.hidden = true;
      bleBtn.hidden = true;
    } else if (transport.mode === "ble") {
      badge.textContent = "BLE LIVE";
      badge.classList.add("hw-live");
      discBtn.hidden = false;
      serialBtn.hidden = true;
      bleBtn.hidden = true;
    } else {
      badge.textContent = dict.connWasm || "WASM SIM";
      badge.classList.remove("hw-live");
      discBtn.hidden = true;
      serialBtn.hidden = false;
      bleBtn.hidden = false;
    }
  }

  function startHwPolling() {
    stopHwPolling();
    hwPollTimer = setInterval(async () => {
      if (!transport.isConnected()) return;
      try {
        const raw = await transport.sendCommand("GET TELEM");
        if (raw.startsWith("{")) {
          const obj = JSON.parse(raw);
          lastHwTelem = {
            shots: obj.shots,
            lifetime: obj.lifetime,
            liveBps: obj.live_bps,
            peakBps: obj.peak_bps,
            battMv: obj.batt_mv,
            fireMode: obj.mode !== undefined ? Number(obj.mode) : lastFireMode,
            eyeHealth: obj.eye_health,
            lastFault: obj.fault,
            trigPulled: obj.trig !== 0,
            ramping: obj.ramp !== 0,
            ballReady: obj.ball !== 0,
          };
          renderHud({ ledR: obj.ball ? 0 : 255, ledG: obj.ball ? 255 : 0, ledB: 0, ledPat: 1 }, lastHwTelem);
        }
      } catch (_err) {
        // Ignore transient poll timeout
      }
    }, 250);
  }

  function stopHwPolling() {
    if (hwPollTimer) {
      clearInterval(hwPollTimer);
      hwPollTimer = null;
    }
    lastHwTelem = null;
  }

  function logCli(txt) {
    const box = document.getElementById("cliLog");
    box.textContent += (box.textContent ? "\n" : "") + txt;
    box.scrollTop = box.scrollHeight;
  }

  function readOutputs() {
    const dv = new DataView(ex.memory.buffer);
    return {
      solActive: dv.getUint8(outPtr + 10) !== 0,
      pwmPct: dv.getUint8(outPtr + 11),
      eyeTx: dv.getUint8(outPtr + 12) !== 0,
      ledR: dv.getUint8(outPtr + 13),
      ledG: dv.getUint8(outPtr + 14),
      ledB: dv.getUint8(outPtr + 15),
      ledPat: dv.getUint8(outPtr + 16),
    };
  }

  function readTelem() {
    const dv = new DataView(ex.memory.buffer);
    return {
      shots: dv.getUint32(telemPtr + 0, true),
      lifetime: dv.getUint32(telemPtr + 4, true),
      pulls: dv.getUint32(telemPtr + 8, true),
      eyeDelta: dv.getInt32(telemPtr + 12, true),
      liveBps: dv.getUint16(telemPtr + 16, true),
      peakBps: dv.getUint16(telemPtr + 18, true),
      battMv: dv.getUint16(telemPtr + 24, true),
      profile: dv.getUint8(telemPtr + 28),
      fireMode: dv.getUint8(telemPtr + 29),
      eyeHealth: dv.getUint8(telemPtr + 30),
      lastFault: dv.getUint8(telemPtr + 31),
      trigPulled: dv.getUint8(telemPtr + 32) !== 0,
      ramping: dv.getUint8(telemPtr + 33) !== 0,
      ballReady: dv.getUint8(telemPtr + 34) !== 0,
    };
  }

  function stepFirmware500us() {
    const dtUs = 500;
    nowUs += dtUs;

    // Auto-walk generator
    let walkTrigger = false;
    if (autoWalkBps > 0) {
      const periodUs = 1000000 / autoWalkBps;
      if (nowUs >= nextWalkPullUs) {
        nextWalkPullUs = nowUs + periodUs;
      }
      const phase = nowUs - (nextWalkPullUs - periodUs);
      walkTrigger = phase >= 0 && phase < 22000;
    }

    const trigRaw = manualTrigger || walkTrigger || nowUs < bounceUntilUs;

    // Virtual breech & bolt physics
    let ballPresent = false;
    if (loaderMode === "fault") {
      ballPresent = true; // permanently stuck blocked
    } else if (loaderMode === "empty") {
      ballPresent = false;
    } else {
      const inBoltClear = lastShotStartUs >= 0 && (nowUs - lastShotStartUs >= 3000) && (nowUs - lastShotStartUs < 11000);
      if (inBoltClear) {
        ballPresent = false;
      } else if (nowUs >= nextBallReadyUs) {
        ballPresent = true;
      } else if (lastShotStartUs < 0) {
        ballPresent = true;
      }
    }

    const ambientAdc = sunlight ? 2200 : 120;
    const eyeAdcOn = ambientAdc + (ballPresent ? 950 : 120);

    const dv = new DataView(ex.memory.buffer);
    dv.setUint8(inPtr + 0, trigRaw ? 1 : 0);
    dv.setUint8(inPtr + 1, ballPresent ? 1 : 0);
    dv.setUint8(inPtr + 2, tourneyLock ? 1 : 0);
    dv.setUint8(inPtr + 3, 0);
    dv.setUint16(inPtr + 4, 0, true);
    dv.setUint16(inPtr + 6, eyeAdcOn, true);
    dv.setUint16(inPtr + 8, ambientAdc, true);
    dv.setUint16(inPtr + 10, batteryMv, true);

    ex.wasm_tick(BigInt(nowUs));
    const out = readOutputs();
    const telem = readTelem();

    if (out.solActive && !prevSolActive) {
      lastShotStartUs = nowUs;
      const dropDelayUs = loaderMode === "force" ? 18000 : 85000;
      nextBallReadyUs = nowUs + dropDelayUs;
      shotStampsUs.push(nowUs);
      if (shotStampsUs.length > 20) shotStampsUs.shift();
    }
    prevSolActive = out.solActive;

    // 3VDC 0.35W SMC S070B-R RL coil current response (R = 25.7 Ohm, scales with batteryMv)
    const targetMa = out.solActive ? ((batteryMv / 25.7) * (out.pwmPct / 100)) : 0;
    coilCurrentMa += (targetMa - coilCurrentMa) * 0.65;

    if (!scopePaused) {
      scopeBuf.push({
        trigRaw: trigRaw ? 1 : 0,
        trigDebounced: telem.trigPulled ? 1 : 0,
        eye: ballPresent ? 1 : 0,
        pwm: out.solActive ? out.pwmPct / 100 : 0,
        ma: Math.min(1, coilCurrentMa / 200),
      });
      if (scopeBuf.length > SCOPE_LEN) scopeBuf.shift();
    }
    return { out, telem };
  }

  function renderScope() {
    const canvas = document.getElementById("scope");
    const ctx = canvas.getContext("2d");
    const w = canvas.width;
    const h = canvas.height;
    ctx.fillStyle = "#060a0f";
    ctx.fillRect(0, 0, w, h);

    // Grid
    ctx.strokeStyle = "#16202e";
    ctx.lineWidth = 1;
    for (let x = 0; x < w; x += w / 10) {
      ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, h); ctx.stroke();
    }
    for (let i = 1; i < 4; i++) {
      const y = (h / 4) * i;
      ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(w, y); ctx.stroke();
    }

    const drawChannel = (getter, bandIdx, color, dashed = false) => {
      const top = bandIdx * (h / 4) + 10;
      const bot = (bandIdx + 1) * (h / 4) - 10;
      ctx.strokeStyle = color;
      ctx.lineWidth = 2;
      ctx.setLineDash(dashed ? [4, 4] : []);
      ctx.beginPath();
      for (let i = 0; i < scopeBuf.length; i++) {
        const x = (i / (SCOPE_LEN - 1)) * w;
        const y = bot - getter(scopeBuf[i]) * (bot - top);
        if (i === 0) ctx.moveTo(x, y);
        else ctx.lineTo(x, y);
      }
      ctx.stroke();
      ctx.setLineDash([]);
    };

    drawChannel((s) => s.trigRaw, 0, "#64748b", true);
    drawChannel((s) => s.trigDebounced, 0, "#38bdf8", false);
    drawChannel((s) => s.eye, 1, "#22c55e", false);
    drawChannel((s) => s.pwm, 2, "#f59e0b", false);
    drawChannel((s) => s.ma, 3, "#a855f7", false);
  }

  function renderHud(out, telem) {
    const dict = window.KINETIC_I18N[lang] || window.KINETIC_I18N.en;
    const modeName = dict.fireModes[telem.fireMode] ?? telem.fireMode;
    const eyeName = dict.eyeHealths[telem.eyeHealth] ?? telem.eyeHealth;
    const faultName = dict.faults[telem.lastFault] ?? telem.lastFault;
    let lastGapMs = "--";
    if (shotStampsUs.length >= 2) {
      const gapUs = shotStampsUs[shotStampsUs.length - 1] - shotStampsUs[shotStampsUs.length - 2];
      lastGapMs = (gapUs / 1000).toFixed(1);
    }

    document.getElementById("oledScreen").innerHTML =
      `<div>${dict.oledMode}: <b>${modeName}</b> ${telem.ramping ? "[RAMP]" : ""}</div>` +
      `<div>${dict.oledShots}: <b>${telem.shots}</b> &nbsp; ${dict.oledRof}: <b>${(telem.liveBps / 10).toFixed(1)}</b> (PK ${(telem.peakBps / 10).toFixed(1)})</div>` +
      `<div>${dict.oledEyes}: <b>${eyeName}</b> &nbsp; Δt: <b>${lastGapMs}ms</b></div>` +
      `<div>${dict.oledBatt}: <b>${(telem.battMv / 1000).toFixed(2)}V</b> &nbsp; FLT: ${faultName}</div>`;

    const blinkOn =
      out.ledPat === 1 ||
      (out.ledPat === 2 && Math.floor(nowUs / 250000) % 2 === 0) ||
      (out.ledPat === 3 && Math.floor(nowUs / 65000) % 2 === 0);
    const dot = document.getElementById("ledDot");
    const col = blinkOn ? `rgb(${out.ledR},${out.ledG},${out.ledB})` : "#1e293b";
    dot.style.background = col;
    dot.style.boxShadow = blinkOn ? `0 0 14px ${col}` : "none";
  }

  async function syncParamsFromWasm() {
    const raw = await runCmd("GET CONFIG");
    if (!raw || !raw.startsWith("{")) return;
    const cfg = JSON.parse(raw);
    if (cfg.fire_mode !== undefined) lastFireMode = Number(cfg.fire_mode);
    const map = {
      fire_mode: cfg.fire_mode,
      rof_cap_eyes_on_tenths: cfg.rof_on,
      rof_cap_eyes_off_tenths: cfg.rof_off,
      ramp_kick_in_shots: cfg.kick_shots,
      ramp_kick_in_bps_tenths: cfg.kick_bps,
      ramp_sustain_bps_tenths: cfg.sustain_bps,
      pull_time_tenths_ms: cfg.pull_tm,
      release_time_tenths_ms: cfg.rel_tm,
      debounce_tenths_ms: cfg.debounce,
      slow_pull_extra_tenths_ms: cfg.slow_db,
      cycle_inhibit_ms: cfg.cycle_inhibit,
      eye_mode: cfg.eye_mode,
      empty_time_tenths_ms: cfg.empty_tm,
      bip_delay_tenths_ms: cfg.bip,
      dwell_tenths_ms: cfg.dwell,
      fsdo_dwell_tenths_ms: cfg.fsdo_dwell,
      fsdo_idle_sec: cfg.fsdo_idle_s,
      peak_hold_enable: cfg.peak_hold,
      hold_duty_pct: cfg.hold_duty
    };
    for (const [k, v] of Object.entries(map)) {
      const el = document.getElementById(`param_${k}`);
      if (el && v !== undefined) el.value = String(v);
    }
    document.getElementById("profileSel").value = String(cfg.profile);
  }

  function renderParamPanels() {
    const dict = window.KINETIC_I18N[lang] || window.KINETIC_I18N.en;
    const root = document.getElementById("paramGroups");
    root.innerHTML = "";
    for (const [groupKey, list] of Object.entries(PARAM_SPECS)) {
      const box = document.createElement("div");
      box.className = "param-box";
      const h = document.createElement("h3");
      h.textContent = dict.groups[groupKey];
      box.appendChild(h);

      for (const spec of list) {
        const row = document.createElement("div");
        row.className = "param-row";
        const lbl = document.createElement("label");
        lbl.textContent = dict.params[spec.key];
        lbl.htmlFor = `param_${spec.key}`;
        row.appendChild(lbl);

        let inp;
        if (spec.type === "mode") {
          inp = document.createElement("select");
          dict.fireModes.forEach((m, idx) => {
            const opt = document.createElement("option");
            opt.value = String(idx);
            opt.textContent = m;
            inp.appendChild(opt);
          });
        } else {
          inp = document.createElement("input");
          inp.type = "number";
          inp.min = String(spec.min);
          inp.max = String(spec.max);
          inp.step = String(spec.step);
        }
        inp.id = `param_${spec.key}`;
        inp.addEventListener("change", async () => {
          await runCmd(`SET ${spec.key} ${inp.value}`);
          await syncParamsFromWasm();
        });
        row.appendChild(inp);
        box.appendChild(row);
      }
      root.appendChild(box);
    }
    if (ex) syncParamsFromWasm();
  }

  function applyI18n() {
    const dict = window.KINETIC_I18N[lang] || window.KINETIC_I18N.en;
    document.querySelectorAll("[data-i18n]").forEach((el) => {
      const key = el.getAttribute("data-i18n");
      if (dict[key]) el.textContent = dict[key];
    });
    const lockBtn = document.getElementById("tourneyLockBtn");
    lockBtn.textContent = `${dict.tourneyLock}: ${tourneyLock ? dict.locked : dict.unlocked}`;
    lockBtn.className = tourneyLock ? "lock-on" : "";
    renderParamPanels();
  }

  async function boot() {
    const resp = await fetch("./kinetic.wasm");
    const bytes = await resp.arrayBuffer();
    const { instance } = await WebAssembly.instantiate(bytes, {});
    ex = instance.exports;
    if (typeof ex._initialize === "function") ex._initialize();
    const expected = (12 << 16) | (24 << 8) | 36;
    if (ex.wasm_struct_layout_hash() !== expected) {
      throw new Error("WASM ABI layout mismatch");
    }
    ex.wasm_init(0n);
    inPtr = ex.wasm_in_ptr();
    outPtr = ex.wasm_out_ptr();
    telemPtr = ex.wasm_telem_ptr();
    cmdPtr = ex.wasm_cmd_ptr();
    respPtr = ex.wasm_resp_ptr();

    runCmd("GET INFO");
    applyI18n();
    syncParamsFromWasm();

    // Main animation loop (~60 Hz -> 32 * 500 us = 16 ms simulated time per frame)
    let latest = null;
    function frame() {
      if (!transport.isConnected()) {
        for (let i = 0; i < 32; i++) {
          latest = stepFirmware500us();
        }
        if (latest) {
          renderHud(latest.out, latest.telem);
        }
        renderScope();
      }
      requestAnimationFrame(frame);
    }
    requestAnimationFrame(frame);
  }

  window.addEventListener("DOMContentLoaded", () => {
    transport.onDisconnect = () => {
      stopHwPolling();
      updateConnUi();
      logCli("Disconnected from hardware — switched back to WASM simulator.");
      syncParamsFromWasm();
    };

    document.getElementById("connSerialBtn").addEventListener("click", async () => {
      try {
        await transport.connectSerial();
        updateConnUi();
        await runCmd("GET INFO");
        await syncParamsFromWasm();
        startHwPolling();
      } catch (err) {
        logCli(`USB ERROR: ${err.message}`);
      }
    });

    document.getElementById("connBleBtn").addEventListener("click", async () => {
      try {
        await transport.connectBle();
        updateConnUi();
        await runCmd("GET INFO");
        await syncParamsFromWasm();
        startHwPolling();
      } catch (err) {
        logCli(`BLE ERROR: ${err.message}`);
      }
    });

    document.getElementById("connDiscBtn").addEventListener("click", async () => {
      stopHwPolling();
      await transport.disconnect();
      updateConnUi();
    });

    document.getElementById("langSel").addEventListener("change", (e) => {
      lang = e.target.value;
      applyI18n();
      updateConnUi();
    });

    document.getElementById("profileSel").addEventListener("change", async (e) => {
      await runCmd(`PROFILE ${e.target.value}`);
      await syncParamsFromWasm();
    });

    document.getElementById("tourneyLockBtn").addEventListener("click", () => {
      tourneyLock = !tourneyLock;
      applyI18n();
    });

    const trigBtn = document.getElementById("triggerBtn");
    const setTrig = (down) => {
      manualTrigger = down;
      trigBtn.classList.toggle("pulled", down);
    };
    trigBtn.addEventListener("pointerdown", () => setTrig(true));
    window.addEventListener("pointerup", () => setTrig(false));
    window.addEventListener("keydown", (e) => {
      if (e.code === "Space" && document.activeElement.tagName !== "INPUT") {
        e.preventDefault();
        setTrig(true);
      }
    });
    window.addEventListener("keyup", (e) => {
      if (e.code === "Space") setTrig(false);
    });

    document.getElementById("bounceBtn").addEventListener("click", () => {
      bounceUntilUs = nowUs + 1000;
    });

    document.querySelectorAll("[data-walk]").forEach((btn) => {
      btn.addEventListener("click", () => {
        autoWalkBps = Number(btn.getAttribute("data-walk"));
        nextWalkPullUs = nowUs;
        document.querySelectorAll("[data-walk]").forEach((b) => b.classList.remove("active"));
        if (autoWalkBps > 0) btn.classList.add("active");
      });
    });

    document.getElementById("loaderSel").addEventListener("change", (e) => {
      loaderMode = e.target.value;
    });
    document.getElementById("eyeHwSel").addEventListener("change", (e) => {
      eyeHw = Number(e.target.value);
      runCmd(`SET eye_hardware ${eyeHw}`);
    });
    document.getElementById("sunlightBtn").addEventListener("click", (e) => {
      sunlight = !sunlight;
      e.target.classList.toggle("active", sunlight);
    });
    document.getElementById("battRange").addEventListener("input", (e) => {
      batteryMv = Number(e.target.value);
      document.getElementById("battVal").textContent = `${batteryMv} mV`;
    });

    document.getElementById("pauseScopeBtn").addEventListener("click", (e) => {
      scopePaused = !scopePaused;
      e.target.classList.toggle("active", scopePaused);
    });
    document.getElementById("clearScopeBtn").addEventListener("click", () => {
      scopeBuf.length = 0;
    });
    document.getElementById("resetBtn").addEventListener("click", async () => {
      await runCmd("RESET DEFAULTS");
      await syncParamsFromWasm();
    });
    document.getElementById("exportBtn").addEventListener("click", async () => {
      const cfg = await runCmd("GET CONFIG");
      if (!cfg) return;
      const blob = new Blob([cfg], { type: "application/json" });
      const a = document.createElement("a");
      a.href = URL.createObjectURL(blob);
      a.download = "kinetic_profile.json";
      a.click();
    });
    document.getElementById("importBtn").addEventListener("click", () => {
      document.getElementById("importFile").click();
    });
    document.getElementById("importFile").addEventListener("change", async (e) => {
      const file = e.target.files?.[0];
      if (!file) return;
      const obj = JSON.parse(await file.text());
      const rev = {
        fire_mode: obj.fire_mode, rof_cap_eyes_on_tenths: obj.rof_on,
        rof_cap_eyes_off_tenths: obj.rof_off, ramp_kick_in_shots: obj.kick_shots,
        ramp_kick_in_bps_tenths: obj.kick_bps, ramp_sustain_bps_tenths: obj.sustain_bps,
        pull_time_tenths_ms: obj.pull_tm, release_time_tenths_ms: obj.rel_tm,
        debounce_tenths_ms: obj.debounce, slow_pull_extra_tenths_ms: obj.slow_db,
        cycle_inhibit_ms: obj.cycle_inhibit, eye_mode: obj.eye_mode,
        empty_time_tenths_ms: obj.empty_tm, bip_delay_tenths_ms: obj.bip,
        dwell_tenths_ms: obj.dwell, fsdo_dwell_tenths_ms: obj.fsdo_dwell,
        fsdo_idle_sec: obj.fsdo_idle_s, peak_hold_enable: obj.peak_hold,
        peak_time_tenths_ms: obj.peak_tm, hold_duty_pct: obj.hold_duty
      };
      for (const [k, v] of Object.entries(rev)) {
        if (v !== undefined) await runCmd(`SET ${k} ${v}`);
      }
      await syncParamsFromWasm();
    });

    const sendCli = async () => {
      const inp = document.getElementById("cliInput");
      if (!inp.value.trim()) return;
      await runCmd(inp.value.trim());
      await syncParamsFromWasm();
      inp.value = "";
    };
    document.getElementById("cliSendBtn").addEventListener("click", sendCli);
    document.getElementById("cliInput").addEventListener("keydown", (e) => {
      if (e.key === "Enter") sendCli();
    });

    boot().catch((err) => logCli(`BOOT ERROR: ${err.message}`));
  });
})();
