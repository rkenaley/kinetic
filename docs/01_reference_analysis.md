# 01 — Reference Audit & Reverse Engineering

## 1. Reference Inventory & Clean-Room Licensing Hygiene

All reference repositories and archives are stored locally inside `references/` (excluded via `.gitignore`) so third-party code is never mixed into our clean-room source tree.

| Reference | Local Path | Target MCU / Toolchain | License | Bolt / Valve Support | Status |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **rMod 4.20 (`VaporB72`)** | `references/rMod/` | 8051 (`AT89S8252`), SDCC (`-mmcs51`) | Unlicensed / community release (Robert Burk) | Open-Bolt (Viking) & Closed-Bolt (Excalibur), 2 solenoids | 2006–2015 snapshot |
| **Tempest** | `references/Tempest/` | ARM Cortex-M3 (`ATSAM3S`), Atmel Studio + ASF | Firmware: **LGPLv3**<br>Hardware: **CC-BY-SA 4.0** | Single-solenoid Open-Bolt (ETek5 / GTek / Drone2 / Clone5 / Shocker) | 2015–2016 |
| **GCode (`v0_9`)** | `references/GCode/` | AVR / Arduino (`.ino` sketches) | **GPLv3** | Open-Bolt & Closed-Bolt, 2 solenoids | 2013 |
| **YAAB** | `references/YAAB/` | AVR / Arduino (`ATmega` / `ATtiny`) | **GPLv3** | Closed-Bolt Autococker (sear + pneumatic), 2 solenoids | 2012 |
| **CodeX v1.3** | `references/CodeX/` | PIC16F648A, HI-TECH PICC | **GPLv3** | Single-solenoid Spool (DM4/5/C) | 2004–2009 |
| **Mini Morlock** | `references/morlock-mini/` | PIC12F629, CCS C | Public release by Curt Hartung (no license header) | Single/dual solenoid + Cocker mode | 2004–2013 |

### Why Clean-Room C++17 Matters
- `GCode`, `YAAB`, and `CodeX` are **GPLv3**, and `Tempest` is **LGPLv3** coupled tightly to Atmel ASF (`<asf.h>`). `rMod` and `Mini Morlock` have no formal OSI license and rely on 8051/PIC compiler extensions (`bit`, `code`, `idata`, `#use delay`).
- Copying source files directly would either force copyleft constraints or drag in obsolete MCU assumptions.
- Instead, we treat `references/` purely as engineering documentation and write a **clean-room C++17 implementation** from scratch under a permissive license (MIT or Apache-2.0) or deliberate GPLv3—with zero third-party code copied.

---

## 2. Deep Reverse-Engineering of `rMod` (`VaporB72` / Version 4.20)

`rMod` (authored by Robert Burk for Pandora/Chaos 8051 boards) is compact (~1,800 lines of C across 11 modules) yet solves subtle real-world pneumatic and optical problems that later hobbyist boards missed.

### 2.1 Execution Model & Timing Architecture (`VaporB72.c`, `ISRs.c`)
- **Pre-main Solenoid Safety (`_sdcc_external_startup`)**: Turns `SOLENOID1` and `SOLENOID2` off before C runtime initialization completes (~10 µs from reset), preventing an energized solenoid on brownout or reset.
- **3-Timer Hardware Timing Design**:
  - **Timer 2 (`TicTimer2ISR`, 1 ms auto-reload)**: Drives global `TICS_BUFFER`, `BOLT_TIMER`, `DEBOUNCE_TIMER`, `CYCLE_INHIBIT_TIMER`, `SHOT_OFFSET_TIMER`, and `QRTR_TIMER` (250 ms quarter-second cadence).
  - **Timer 0 (`TicTimer0ISR`, 0.1 ms = 100 µs auto-reload)**: Tracks sub-millisecond fractional offset via `TICS_BUCKET` (0–9 tenths of a millisecond) and drains `ACE_TIMER` and `BOLT_BUCKET`.
  - **Timer 1 (`Dwell1ISR`, 16-bit one-shot)**: Fires at exact 0.1 ms precision (`DWELL_MAJOR` + `DWELL_MINOR`) to shut off the hammer solenoid immediately in hardware ISR, completely independent of main-loop jitter.
- **Sub-Tick Phase Compensation (`TICS_BUCKET`)**: Whenever a software timer (`DEBOUNCE_TIMER`, `SHOT_OFFSET_TIMER`, `BOLT_TIMER`) is armed mid-millisecond, `rMod` checks `if (TICS_BUCKET)` and adds `+1 ms` (or stores `TICS_BUCKET` in `BOLT_BUCKET` to drain 0.1 ms slices first) so a 1 ms timer never expires early at 0.05 ms.
- **Main Loop Structure**: Runs unblocked (`VikFIRINGLOOP` / `ExcalFIRINGLOOP` at ~90–120 µs per iteration on a 12 MHz 8051): high-priority checks (`FIRECHECK`, `BOLT_PROCESS`, `EYE_PROCESS`, `POLL`) run every pass; housekeeping (`LED`, `COUNT_PULLS`, `EF_PROCESS`, `QRTR_SECOND`) runs once per 1 ms tick.

### 2.2 Trigger Filtering (`Trigger.c`, `ISRs.c`)
`rMod` uses a **3-layer defense** against switch chatter, slow-pull bounce, and pneumatic kick:
1. **Interrupt-Latched Pull (`TriggerISR` on `INT0`)**: Falling edge latches `TRIGGER_USER_REQUEST = 1` immediately, disables `EX0`, and arms `DEBOUNCE_TIMER = DEBOUNCE`.
2. **Continuous Resetting Debounce + Slow-Pull Adaptive Margin (`POLL`)**: Every loop pass while `EX0 == 0`, any change on the trigger pin resets `DEBOUNCE_TIMER`. Crucially, if the pull rate is slower than ~4 BPS (`TriggerTics >= 250 ms`), it automatically adds `SLOW_DEBOUNCE` extra margin (`DEBOUNCE + SLOW_DEBOUNCE`)—catching slow, hesitant finger releases that cause "roll"/double-fires without hurting fast tournament pulls.
3. **Post-Shot Recoil Blanking (`CYCLE_INHIBIT_TIMER`)**: Enabled via `CYCLIC`, sets `TRIGGER_INHIBIT = 1` for `DWELL_MAJOR + CYCLE_INHIBIT` ms after firing so hammer/bolt forward recoil cannot kick the trigger back into the user's finger and register a phantom pull.

### 2.3 Break-Beam ACE Eye State Machine (`Eyes.c`, `OpenBolt.c`, `CloseBolt.c`, `Led.c`)
Rather than a naive `if (beam_broken) fire()`, `rMod` models the physical breech cycle:
- **4-Stage Cycle State Machine**:
  1. `ACE_OPEN_BREAK`: Wait for bolt face to break the beam (`OPEN_BREAK_COUNT` = 30 × 0.1 ms = 3 ms).
  2. `ACE_OPEN_CONNECT`: Wait for bolt to retract clear of the beam (`OPEN_CONNECT_COUNT` = 3 ms).
  3. `ACE_BREAK_ONCE`: Wait for first beam break by a dropping paintball.
  4. `ACE_BEAM_BREAK`: Debounce ball presence for `ACE_DEBOUNCE` (in 0.5 ms units) before setting `bBallReady = 1` (Viking) or calling `BOLT_CLOSE_PROCESS(1)` (Excalibur).
- **Power-Gated IR Emitter (`ACE_XMIT`)**: Turns the IR LED off (`ACE_OFF`) once a ball is confirmed or during idle, saving battery.
- **3-Strike Progressive Fault Escalation (`BEAM_GOOD` → `BEAM_Failed_1` → `BEAM_Failed_2` → `BEAM_SoftOverRide`)**: If the eye cycle times out (`EYES_BOLT_OPEN` = 125 ms) without seeing the bolt/ball sequence for 3 consecutive shots, `rMod` drops into `BEAM_SoftOverRide` (switching to `BYPASS_MAX_ROF` and fallback `BOLT_OPEN` timing) and blinks dim—and **automatically recovers** back to `BEAM_GOOD` if a subsequent shot completes a valid eye cycle.
- **Eye Operating Modes (`EYES_MODE`)**:
  - `EYES_OFF` (0), `EYES_ALWAYS` (1, with 0.5 s Force-Shot on held trigger), `EYES_NORM` (2, 5 s trigger hold toggles `BEAM_HardOverRide`), `EYES_DRYFIRE` (3, **inverted safety interlock**: refuses to cycle if a ball is detected in the breech, and cuts hammer dwell in Excalibur mode), `EYES_TEST` (4, live beam alignment check).
- **Observed Edge Case in `rMod`**: In `VaporB72.c` v4.20 changelog & `rMod 4_20.doc`, Burk noted he stopped continuously re-scanning the Viking breech once `bBallReady = 1` because ball rollback could stall firing. A modern optical/ADC eye with hysteresis or optional continuous-scan mode handles rollback cleanly without blind latching.

### 2.4 Dual-Platform Pneumatic Sequencer (`CommonFiring.c`, `OpenBolt.c`, `CloseBolt.c`)
- **Open-Bolt (`VikFIRINGLOOP`)**: Checks `bBallReady` (or `ForceShot` / override) → fires `SOLENOID2` for exact `DWELL` → cycles eyes (`ACE_OPEN_BREAK`..`ACE_BEAM_BREAK`) → clears `TRIGGER_FIRING`.
- **Closed-Bolt (`ExcalFIRINGLOOP`)**: Fires `SOLENOID1` (hammer) → on `Dwell1ISR` completion waits `BOLT_DELAY` (0.1 ms resolution) → energizes `SOLENOID2` (opens bolt) → waits for eyes to confirm ball seated (or `BOLT_OPEN` fallback) → de-energizes `SOLENOID2` → waits `BOLT_CLOSE` (26 ms default) for bolt to seat before permitting next shot.
- **Sniper Mode (`MOD_EF == SNIPER`)**: Closed-bolt split-cycle mode where pull 1 fires the chambered ball and pull 2 opens/re-cocks/closes the bolt to load the next ball (above `EFS_ROF`, reverts to normal cycle).

### 2.5 Anti-Ram Stick / FSDO (`ISRs.c`, `Memory.c`)
- `CALC_DWELL()` precomputes two timer reload values: normal dwell (`DWELL_MAJOR + DWELL_MINOR`) and boosted dwell (`DWELL_MAJOR + ARS + DWELL_MINOR`).
- On idle (`QRTRSEC >= ARS_TIME * 60`, i.e., 15 s / 30 s / 45 s), `QRTR_SECOND()` preloads `TL1/TH1` with `DWELL_*_ARS`. After that first shot fires, `Dwell1ISR()` automatically restores `TL1/TH1` to normal dwell—zero runtime math in the firing path.

### 2.6 What to Retire from `rMod`
1. **8051 Hardware Coupling**: `AT89S8252.h`, `bit`/`code`/`idata` keywords, 8-bit 255 ms counter overflows (`TICS`), 12 MHz cycle-math reloads.
2. **2006 Ramping & `SHOT_BUFFER` (`Ramp.c`)**: `SlowRamp` (+50%), `MedRamp` (+100%), `FastRamp` (+150%), `HardRamp` (+200%) queue up to `3 * SHOTVALUE` shots inside `SHOT_BUFFER` and use a 1-second sustain window (`QRTRSEC >= 4`). **Illegal under modern NXL/Millennium rules** (which mandate 3 semi-auto shots first, 5 BPS / ≤200 ms kick-in and sustain, 10.5 BPS / ≥95 ms floor, and no trailing buffered shots after stopping trigger pulls).
3. **Incomplete Tournament Lock & Single-LED Trigger Programming**: `ToDo - Tourney Lock` was never finished in `VaporB72.c`, and 18-slot single-LED blink-counting (`Memory.c`, `Led.c`) is slow at the field compared to BLE/OLED/USB.

---

## 3. Audit of Other Reference Codebases

### 3.1 `Tempest` (`references/Tempest/Software/Firmware/Tempest/src/`)
- **Strengths to Adopt**:
  - **Modular Layered Structure**: Clean separation across `IO_*` (HAL: Discretes, SysTick @ 10 kHz / 100 µs ticks, ExtInt, PWM/OneShot, Analog ADC, Serial UART, EEPROM), `ACT_*` (Solenoid, Eye, BatteryMonitor, LED), `TRG_*` (Trigger), `FM_*` (FireMode & ROF calculation), `CFG_*` (bounds-checked parameter table `Min/Max/Default` + EEPROM load/save), and `COM_*` (UART command interpreter for an external BLE module `COM_Ams001`).
  - **Hardware One-Shot Dwell (`ACT_Solenoid.c`)**: Uses `IO_Pwm_OneShotTcc1(...)` for jitter-free solenoid pulses, avoiding the 100 µs tick quantization noted in commented-out Method 1.
  - **Multi-Sensor Eye Abstraction (`ACT_Eye.c`)**: Demonstrates break-beam PWM TX + ExtInt RX (`ETEK5`), direct digital RX (`DRONE2`), and analog ADC threshold (`SHOCKER < 768`).
  - **Live Telemetry Protocol (`COM_CommandInterpreter.c`)**: Streams compact status packets (trigger state, ball detected, solenoid ROF, trigger ROF, battery voltage, shot count) and parameter get/set commands over BLE/UART.
- **Gaps to Fix**:
  - `FM_FireMode.c` only supports `SEMI` and a rudimentary `RAMP` (`AUTO` falls back to semi, no burst, no mech/dry-fire mode). Its `FM_HandleRamp` fires on `>= KickinRofTicks` timer expiry without enforcing strict NXL sustain/zero-buffer edge semantics.
  - `TRG_Trigger.c` uses a single fixed `TRG_TRIGGER_DEBOUNCE_TICKS` lockout without separate `PULL_TM` / `REL_TM` / adaptive slow-debounce / cycle-inhibit filters.
  - Single-solenoid only; no FSDO/ABS compensation; no tournament lock; tightly coupled to `<asf.h>` (Atmel SAM3S).

### 3.2 `GCode v0_9` (`references/GCode/`)
- **Strengths to Adopt**:
  - **Configurable Debounce Modes (`Trigger.ino`)**: Sequential stable reads (`DEBOUNCE_MODE_SEQUENTIAL`, Ganssle-style), ms delay, and 100 µs fine-grain delay.
  - **Fractional ROF Cap (`GCode.ino`, `config.h`)**: Integer + 0.1 BPS fractional registers (`10.2 BPS`, `10.5 BPS`, etc.) rather than integer-only BPS arrays.
  - **Feature Breadth (`Firing.ino`)**: Open & closed bolt, FSDO dwell (`Conf_FSDODwell`), loader delay, CodeX-inspired mech debounce above 8 BPS, force shot (500 ms hold), eye toggle (2 s hold), and AVR `PWR_DOWN` sleep with interrupt wake.
- **Gaps to Fix**:
  - **Blocking `delay()` Calls Everywhere**: `activateSolenoid()` (`delay(dwell)`), `debounceTriggerDelay()`, `loaderDelay()`, and closed-bolt sequencing (`delay(Conf_ClosedBoltEyeDelay * 20)`, `delay(Conf_ClosedBoltBoltDelay)`) block the entire MCU—freezing trigger reads, eyes, and comms during every shot.
  - **PSP 2013 Ramping (`Op_RampShotsLeft = 2`)**: Hardcoded 1-second kick-in and 4 BPS sustain with 2 queued shots per pull (obsolete for 2025/2026 NXL).
  - Global macro/variable soup (`globals.h`), `delay()`-dependent `millis()` comparisons, and no unit tests.

### 3.3 `YAAB` (`references/YAAB/`)
- **Strengths to Adopt**:
  - **0.1 ms State-Machine Sequencer (`timers.h`, `YAAB.ino`)**: Clean `CS_Ready_To_Fire -> CS_Sear_Firing -> CS_Breech_Opening -> CS_Breech_Closing` state machine driven off a 10 kHz (0.1 ms) hardware timer interrupt, plus **multi-profile structs** (`MarkerProfile`: Semi, Pump, Auto, Burst, React) and ADC-based reflective eye support (`onADCReadComplete`).
- **Gaps to Fix**:
  - Eye logic inside `CS_Breech_Opening` is an unfinished `// TODO: INSERT EYE LOGIC HERE` stub; no ramping, no tournament lock, AVR register-coupled (`TCCR1A`, `ADCH`).

### 3.4 `CodeX v1.3` & `Mini Morlock`
- **CodeX (`references/CodeX/`)**: Good historical reference for **AMB (Anti-Mechanical Bounce)** and **eye malfunction tracking** (detecting when the ball fails to leave the breech after a shot, not just failing to load).
- **Mini Morlock (`references/morlock-mini/`)**: Shows how Curt Hartung packed single/dual-solenoid + Cocker timing, polarity-selectable eye sense (`ceEyeSense`), and serial tuning into 1 KB of PIC12F629 flash—useful baseline for minimal universal IO.

---

## 4. Synthesis: What We Carry Forward

| Subsystem | Best Reference Pattern | How We Modernize It |
| :--- | :--- | :--- |
| **Software Architecture** | `Tempest` (`IO/ACT/TRG/FM/CFG/COM`) | Pure C++17 `core/` with zero MCU headers + dependency-injected clock/HAL, enabling 100% deterministic PC simulation & unit tests. |
| **Solenoid Timing** | `rMod` (`Dwell1ISR`) + `Tempest` (`OneShotTcc1`) | Microsecond (`uint64_t`) non-blocking sequencer + hardware timer / RMT / PWM one-shot output + optional peak-and-hold PWM. |
| **Trigger Filtering** | `rMod` (3-layer + `SLOW_DEBOUNCE` + `CYCLE_INHIBIT`) + `GCode` (sequential reads) | Planet Eclipse-style `PULL_TM` + `REL_TM` + `DEBOUNCE` + optional adaptive `SLOW_DEBOUNCE` + `CYCLE_INHIBIT`, working identically for microswitch, optical, or Hall-effect triggers. |
| **Eye State Machine** | `rMod` (`ACE_*` 4-stage + 3-strike fallback) + `Tempest`/`YAAB` (ADC eyes) | Unified digital break-beam + analog reflective ADC eye driver with ambient IR subtraction, `EMPTY` time, `BIP` delay, 3-strike fallback, and live signal diagnostic. |
| **Open & Closed Bolt** | `rMod` + `YAAB` | First-class 1-solenoid (spool/poppet) and 2-solenoid (Autococker/Excalibur) sequencers, plus `FSDO/ABS` boost and Dry-Fire safety interlock. |
| **Tournament Ramping** | *(Replaced — all refs are 2006–2015)* | Strict 2025/2026 NXL 10.5 BPS (`95.24 ms` floor, `10.2 BPS` default) & configurable Millennium engines, verified by microsecond timeline tests. |
| **Config & UX** | `Tempest` BLE + `Morlock MK4` phone/Wi-Fi | Zero-install **Web Bluetooth / Web Serial** browser configurator + USB JSON CLI + optional SSD1306 OLED / RGB LED + hardware Tournament Lock. |
