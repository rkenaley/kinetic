# 02 — Planet Eclipse Parity & Tournament Specification (Kinetic v1)

This document defines the exact feature set, tournament algorithms, tuning parameters, and user experience for **Kinetic v1** (scoped strictly to **single-solenoid open-bolt** spool & poppet markers) to match modern **Planet Eclipse** electronics (**CS3 / CS3 Pro / Geo R5 / LV2 / 180R** with **MME** & **E-Portal**).

*(Dual-solenoid closed-bolt sequencing, Dual-Stage Predictive Eyes, and Kinetic Differential Trigger DSP are deferred to [04_v2_roadmap.md](04_v2_roadmap.md).)*

---

## 1. Feature Comparison Matrix

| Capability | `rMod 4.20` | `GCode v0_9` | `Tempest` | Modern Planet Eclipse (CS3 / LV2 / MME) | **Kinetic v1** |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **2025/2026 NXL 10.5 BPS Rules** | No (2006 PSP 15 BPS) | No (2013 PSP) | Partial (untested ramp) | **Yes** (NXL '25 preset, 10.2/10.5 cap) | **Yes** (strict unit-tested engine) |
| **Configurable Millennium / Custom Ramp** | Legacy % multipliers | Fixed 4 BPS / 3 pulls | Partial | **Yes** (Kick-in, Sustain, Restart, Cap) | **Yes** (0.1 BPS resolution) |
| **Trigger Filtering** | Debounce + Slow Debounce + Cycle Inhibit | Sequential / Delay / Fine | Fixed debounce | Pull Time + Release Time + Debounce + Filter | **Yes** (Pull, Release, Debounce, Slow-Pull, Cycle Inhibit) |
| **Trigger Sensor Types** | Microswitch | Microswitch | Microswitch | Microswitch / Optical (hardware) | **Microswitch, Optical Digital, & Hall Analog (ADC)** |
| **Eye Sensor Types** | Break-beam digital | Break-beam digital | Break-beam + ADC (ifdef) | Deftek BBSS (Break-beam + `Empty` filter) | **Break-beam Digital + Reflective ADC** (with ambient IR cancellation) |
| **Eye Filters & Safety** | 3-strike fallback, Force-Shot, Dry-Fire interlock | Force-shot, manual off | Basic on/off | `Empty` time, `BIP` delay, BS Fault ROF cap | **All of the above** + live ADC signal readout |
| **Solenoid Architecture (v1)** | 1-solenoid & 2-solenoid | 1-solenoid & 2-solenoid | 1-solenoid | 1-solenoid | **1-solenoid Open-Bolt** *(2-solenoid in v2)* |
| **FSDO / ABS Compensation** | **Yes** (ARS dwell + time) | Basic 1st-shot dwell | No | **Yes** (`FSD COMP` + `FSD DLY`) | **Yes** (0.1 ms boost + configurable idle timeout) |
| **Solenoid PWM / Peak-and-Hold** | No | No | No | Low-power 3V/5V pilot valve control | **Optional Peak-and-Hold PWM** (cooler coil, higher battery efficiency) |
| **Mech / Telemetry-Only Mode** | No | No | No | **Yes** (MME Mech Mode: counter, ROF, timer) | **Yes** (Mech Mode + Dry-Fire Training Mode) |
| **User Profiles** | 1 active (plus DIP defaults) | 1 active | 1 active | Multiple presets / user profiles | **4 instant-switchable Profiles** (NXL, Rec Semi, Cold Weather, Mech) |
| **Tournament Lock** | `ToDo` (unimplemented) | None | None | Physical PCB lock switch | **Hardware Lock Pin** + CLI lock enforcement |
| **Configuration UX** | Trigger + 1 LED blink | Trigger + 1 RGB LED | External BLE UART + Android APK | OLED + 3 buttons + **E-Portal (BLE/USB)** | **Web Bluetooth + USB Serial + Optional OLED/RGB** (no app install needed) |
| **Automated Testability** | None | None | None | Internal QA | **100% deterministic PC microsecond test suite** |

---

## 2. Exact Tournament & Firing Mode Specifications

All timing calculations inside `kinetic::core` execute in **integer microseconds (`uint64_t`)** using ceiling division `(10,000,000ULL + bps_tenths - 1) / bps_tenths` so `10.5 BPS` yields `95,239 µs` (`<= 10.500 BPS`), eliminating floating-point drift near legal ROF checker limits.

### 2.1 NXL Standard (2025/2026 Compliance)
- **Hard Shot-Spacing Floor:** Never fire two shots closer than **`95,239 µs`** (`10.50 BPS`). Default NXL profile cap is **`10.2 BPS` (`98,040 µs`)** for chronograph safety margin, adjustable up to `10.5 BPS` and clamped under `tournament_lock`.
- **Opening Semi-Auto Shots (`3` pulls):** Shots 1, 2, and 3 are strictly 1:1 semi-auto (1 debounced pull = at most 1 shot). Ramping cannot engage before the **4th trigger pull**.
- **Kick-In Pacing (`<= 200,000 µs` = `5.0 BPS`):** Consecutive pulls `1 -> 2 -> 3 -> 4` must occur with pull-to-pull spacing `<= 200,000 µs`. Any gap `> 200,000 µs` resets `pulls_in_string = 1`.
- **Sustain & Zero-Runaway Drop-Out (`<= 200,000 µs` = `5.0 BPS`):** Once active on pull 4, Kinetic schedules shots at `cap_period_us` **only while `(now_us - last_pull_us) <= 200,000 µs`**. No multi-shot `SHOT_BUFFER` is ever used; the instant `(now_us - last_pull_us) > 200,000 µs`, ramping drops immediately back to `pulls_in_string = 0` with **zero trailing uncommanded shots**.
- **Restart Window:** Disabled (`0 ms`) in strict NXL mode.

### 2.2 Complete Firing Mode Roster
1. **Semi-Auto (`Semi`)**: Strict 1 pull = 1 shot, uncapped (`0`) or capped in `0.1 BPS` steps.
2. **NXL Tournament (`Nxl`)**: Strict 3-pull semi + `5.0 BPS` kick-in/sustain + `<= 10.5 BPS` floor.
3. **Millennium / Custom Ramp (`Ramp`)**: Configurable `kick_in_shots` (`2–6`), `kick_in_bps` (`3.0–8.0`), `sustain_bps` (`3.0–8.0`), `restart_ms` (`0–1000`), and `rof_cap` (`4.0–25.0 BPS`).
4. **Burst (`Burst`)**: Fires `burst_count` (`2–3`) shots per pull (disabled under Tournament Lock).
5. **Full Auto (`Auto`)**: Continuous fire at configured ROF cap while trigger is held (disabled under Tournament Lock).
6. **Binary / Response (`Response`)**: Fires on debounced pull and debounced release (disabled under Tournament Lock).
7. **Mech Telemetry Mode (`Mech`)** *(Planet Eclipse MME parity)*: Disables solenoid output (`solenoid_active = false`), while keeping trigger tracking, shot counter, live/peak ROF, and game timer active.
8. **Dry-Fire Training Mode (`DryFire`)** *(rMod-inspired safety interlock)*: Allows cycling when the breech is **empty**; refuses to fire if the breech eye detects a paintball.

---

## 3. Kinetic v1 Parameter Parity Map

Every setting is stored in integer physical units (`0.1 ms` = `100 µs`, `0.1 BPS`, or `ms`/`s`), bounds-checked, and exposed uniformly over the text/BLE/Serial protocol.

### 3.1 Trigger & Filter Parameters
| Parameter Key | Range (Step) | Default | Description & Origin |
| :--- | :--- | :--- | :--- |
| `trigger_type` | `0=Microswitch`, `1=OpticalDigital`, `2=HallAnalog` | `0` | Input polarity/type (`HallAnalog` uses Schmitt `hall_pull_threshold` / `hall_release_threshold`). |
| `pull_time_tenths_ms` (`PULL TM`) | `0.5 – 20.0 ms` (`5 – 200`) | `20` (`2.0 ms`) | Continuous time trigger must stay asserted before registering a pull. |
| `release_time_tenths_ms` (`REL TM`) | `0.5 – 20.0 ms` (`5 – 200`) | `20` (`2.0 ms`) | Continuous time trigger must stay released before re-arming. |
| `debounce_tenths_ms` | `1.0 – 30.0 ms` (`10 – 300`) | `50` (`5.0 ms`) | Minimum post-event lockout window. |
| `slow_pull_extra_tenths_ms` | `0.0 – 15.0 ms` (`0 – 150`) | `30` (`3.0 ms`) | *rMod:* Extra release margin applied when pull interval `> 250 ms` (<4 BPS) to stop slow-pull bounce. |
| `cycle_inhibit_ms` (`MECH DB`) | `0 – 40 ms` (`1 ms`) | `0` | *rMod/CodeX:* Post-shot trigger blanking from shot start so marker kick cannot bounce the switch. |

### 3.2 Breech Sensor (Eye) Parameters
| Parameter Key | Range | Default | Description & Origin |
| :--- | :--- | :--- | :--- |
| `eye_mode` | `0=Off`, `1=Normal`, `2=AlwaysOn`, `3=Test` | `1` | `Normal` supports long-hold trigger toggle; `AlwaysOn` locks eyes on + Force-Shot. |
| `eye_hardware` | `0=BreakBeamDigital`, `1=ReflectiveAnalog` | `0` | Supports digital break-beam or ADC reflective sensors. |
| `eye_ambient_cancel` | `0=Off`, `1=On` | `1` | Subtracts ambient IR (`adc_on - adc_off`) in analog reflective mode. |
| `empty_time_tenths_ms` (`EMPTY`) | `0.5 – 20.0 ms` (`5 – 200`) | `30` (`3.0 ms`) | *PE CS3/LV2 & rMod:* Minimum clear-beam time post-shot so slotted bolts don't spoof paint. |
| `bip_delay_tenths_ms` (`BIP`) | `0.5 – 20.0 ms` (`5 – 200`) | `20` (`2.0 ms`) | Ball-in-Place debounce before firing (`rMod` `ACE_DEBOUNCE`). |
| `eye_timeout_ms` | `50 – 500 ms` | `125 ms` | Max wait for ball to clear/seat before recording a strike. |
| `eye_fault_strikes` | `0 – 5` (`0` = never fault) | `3` | Consecutive failed cycles before `Fault` fallback (auto-recovers on next valid cycle). |
| `rof_cap_eyes_on_tenths` | `0` (uncapped) or `40 – 250` (`4.0–25.0 BPS`) | `102` (`10.2 BPS`) | Max ROF with healthy eyes (clamped `<= 105` in NXL / Tourney Lock). |
| `rof_cap_eyes_off_tenths` | `40 – 150` (`4.0–15.0 BPS`) | `80` (`8.0 BPS`) | Safety ROF cap when eyes are off or in `Fault`. |
| `force_shot_hold_ms` | `0` (off) or `250 – 2000 ms` | `500 ms` | Hold trigger while breech empty to force one shot. |
| `eye_toggle_hold_ms` | `0` (off) or `1500 – 8000 ms` | `5000 ms` | Hold trigger in `Normal` mode to toggle eyes on/off. |

### 3.3 Valve / Solenoid Timing Parameters (Single-Solenoid v1)
| Parameter Key | Range | Default | Description & Origin |
| :--- | :--- | :--- | :--- |
| `dwell_tenths_ms` | `1.0 – 30.0 ms` (`10 – 300`) | `100` (`10.0 ms`) | Solenoid energize duration (clamped by compile-time `35.0 ms` safety ceiling). |
| `fsdo_dwell_tenths_ms` (`FSD COMP`) | `0.0 – 10.0 ms` (`0 – 100`) | `15` (`1.5 ms`) | Extra dwell added to first shot after idle (`PE FSD COMP` / `rMod ARS`). |
| `fsdo_idle_sec` (`FSD DLY`) | `5 – 120 s` | `15 s` | Idle duration before next shot gets `fsdo_dwell_tenths_ms`. |
| `loader_delay_tenths_ms` | `0.0 – 15.0 ms` (`0 – 150`) | `0` | Extra post-BIP wait for gravity/slow hoppers (`GCode`). |
| `peak_hold_enable` | `0=Off`, `1=On` | `0` | 100% duty for `peak_time_tenths_ms`, then `hold_duty_pct` for remaining dwell. |
| `peak_time_tenths_ms` | `0.5 – 10.0 ms` (`5 – 100`) | `20` (`2.0 ms`) | Full-power pull-in phase when `peak_hold_enable = 1`. |
| `hold_duty_pct` | `20 – 100 %` | `50 %` | Holding PWM duty percentage when `peak_hold_enable = 1`. |

---

## 4. UX, Tournament Lock & Telemetry

1. **Hardware Tournament Lock (`tourney_lock` input pin)**:
   - Locks `fire_mode` to `Semi`, `Nxl`, `Mech`, or `DryFire` (clamping `Ramp`/`Burst`/`Auto`/`Response` to `Nxl`).
   - Clamps `rof_cap_eyes_on_tenths <= 105` (`10.5 BPS`).
   - Forces `ramp_kick_in_shots >= 3`, `ramp_kick_in_bps >= 5.0`, `ramp_sustain_bps >= 5.0`, `ramp_restart_ms = 0`, and `pull_time / release_time / debounce >= 1.0 ms`.
   - Rejects CLI/BLE writes to locked parameters with `ERR TOURNEY_LOCKED`.
2. **4 CRC-Protected Profiles**: `NXL 10.2`, `Rec Semi 10.0`, `Cold Weather`, and `Mech Telemetry`.
3. **Telemetry & Diagnostics**: Session shots, lifetime shots, live & peak trigger/shot BPS, game countdown timer, battery mV, and 8-entry fault log.
4. **Zero-App-Store Configuration**: Line-based protocol over USB Serial & BLE GATT + planned Web Bluetooth/Serial browser UI.
