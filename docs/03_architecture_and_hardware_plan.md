# 03 — Kinetic Architecture, Testing & Hardware Plan

---

## 1. Software Architecture (Hardware-Agnostic C++17)

Legacy paintball firmware (`rMod`, `GCode`, `YAAB`, `Tempest`) couples firing state machines directly to MCU-specific registers (`AT89S8252.h`, `Arduino.h`, `<asf.h>`, `TCCR1A`). **Kinetic** fixes this with a strict boundary between pure deterministic logic (`core/`) and thin platform adapters (`hal/` + `targets/`).

### 1.1 Repository Layout
```text
kinetic/
├── core/                      # PURE C++17 — zero MCU/Arduino/RTOS headers, zero heap alloc
│   ├── include/kinetic/
│   │   ├── types.hpp          # TimestampUs, kNxlLegalFloorUs, kMaxSafeDwellUs, IO structs
│   │   ├── config.hpp         # 4-profile ConfigBlob, IEEE CRC32, Tournament Lock clamps
│   │   ├── trigger_filter.hpp # Pull/Release time, Debounce, Slow-pull, Cycle Inhibit
│   │   ├── eye_controller.hpp # 4-stage ACE cycle, ambient IR subtraction, 3-strike fault
│   │   ├── fire_mode.hpp      # Semi, NXL, Ramp, Burst, Auto, Response, Mech, DryFire
│   │   ├── sequencer.hpp      # Single-solenoid open-bolt + FSDO + Peak/Hold PWM + safety clamp
│   │   ├── telemetry.hpp      # Session/lifetime counters, live/peak ROF, game timer, fault ring
│   │   ├── protocol.hpp       # Zero-heap line protocol (GET/SET/PROFILE/TIMER/STATS)
│   │   └── board_engine.hpp   # Top-level deterministic tick(now_us, inputs) orchestrator
│   └── src/                   # Clean-room implementations
├── hal/                       # Abstract C++17 interfaces (IBoardHal, IStorageHal)
├── targets/
│   ├── host_sim/              # Native PC simulator (--scenario & --repl)
│   ├── esp32/                 # PlatformIO target (XIAO ESP32-C6 & DevKitC-1 + Wokwi)
│   ├── wasm/                  # Zero-import WebAssembly bridge
│   └── rp2040/                # Optional future RP2040 target
├── web-simulator/             # WASM simulator + Web Serial / Web Bluetooth UI (EN/ES/FR/DE/PT)
├── tests/                     # Automated unit & NXL compliance test suites
├── hardware/                  # Milestone 5: Tiny KiCad carrier PCB, BOM, JLCPCB Gerbers
├── docs/                      # Design specs, reverse engineering, v2 roadmap
└── references/                # Gitignored third-party reference codebases
```

### 1.2 Hard Rules for `core/`
1. **Zero Platform Includes**: Only standard C++17 headers (`<cstdint>`, `<cstddef>`, `<array>`, `<algorithm>`, `<cstring>`, `<cstdio>`). Never `#include <Arduino.h>`, `driver/gpio.h`, or `asf.h`.
2. **Injected Microsecond Clock**: `BoardEngine::tick(uint64_t now_us, const HardwareInputs& in)` takes exact integer microseconds and returns `HardwareOutputs` (`solenoid_active`, `solenoid_pwm_pct`, `solenoid_remaining_us`, `eye_tx_enable`, `led_r/g/b`, `led_pattern`, `buzzer_hz`, `sleep_requested`).
3. **Zero Heap Allocation**: Fixed-size structs and ring buffers only (`new` / `malloc` / `std::string` forbidden in `core/`).
4. **Defense-in-Depth Safety**:
   - Solenoid is forced off at reset, on brownout (`battery_mv < low_battery_mv`), in `Mech` mode, and on any `Dwell > kMaxSafeDwellUs` (`35,000 µs`).
   - `TournamentLock` clamping lives inside `ConfigStore` and `BoardEngine`, so even raw serial/BLE commands cannot bypass locked NXL limits.
5. **MCU Hardware Timer Integration (Milestone 2)**:
   - On ESP32-C6 (`targets/esp32/`), `hal` schedules exact hardware-timer (`esp_timer` / RMT / MCPWM) one-shot cutoffs and GPIO ISR trigger edge timestamps so solenoid dwell precision stays within `±10 µs` regardless of BLE or OLED traffic.

---

## 2. Testing & CI Strategy

Because `BoardEngine` is deterministic C++17, `.github/workflows/ci.yml` compiles and runs the full compliance test suite on Ubuntu, Windows, and macOS on every push:
- **Trigger Filter Tests**: Microswitch contact bounce rejection, independent `PULL_TM`/`REL_TM`, `rMod` slow-pull extra debounce (`> 250 ms`), `CYCLE_INHIBIT` recoil blanking, Hall analog Schmitt hysteresis.
- **NXL 2025/2026 Compliance Suite**: Sweeps synthetic trigger cadences (4.9 BPS, 5.0 BPS, 5.1 BPS, 12 BPS) and asserts:
  - Shots 1–3 are strictly 1:1 with pulls.
  - Pull 4 engages ramp only when every pull spacing `<= 200,000 µs`.
  - Inter-shot spacing is **never** `< 95,239 µs` (`<= 10.50 BPS`) and defaults to `>= 98,040 µs` (`10.2 BPS`).
  - **Zero trailing buffered shots** once `(now_us - last_pull_us) > 200,000 µs`.
- **Eye Controller Tests**: `EMPTY` bolt-slot flicker rejection, `BIP` debounce, continuous rollback guard, 3-strike `Fault` fallback + automatic recovery, ambient IR subtraction, `ForceShot`, `DryFire` ball-safety block.
- **Sequencer & Config Tests**: `0.1 ms` dwell, `FSDO` boost + immediate reset, Peak-and-Hold PWM duty phase, `35 ms` hard safety clamp, IEEE CRC32 corruption recovery, and `TournamentLock` write rejection + runtime clamp.

---

## 3. Hardware Strategy: Off-the-Shelf MCU + Tiny Carrier PCB (v1 Single-Solenoid)

### 3.1 Electrical Reality Check
A bare 3.3 V microcontroller dev board cannot directly switch a paintball solenoid (inductive load up to ~0.1–0.8 A @ 3–12 V) or bias raw IR eyes. However, the external driver stage for **single-solenoid v1** is tiny (~8–10 cheap parts, `< $2` BOM):
- **1× Low-side N-MOSFET** (`AO3400A` / `IRLML2502`) + **1× Schottky flyback diode** (`SS14` / `1N5819`) + `10 kΩ` gate pulldown + `100 Ω` gate resistor.
- **Eye conditioning**: `100–220 Ω` IR TX current-limiting resistor + `4.7–10 kΩ` RX pull-up resistor.
- **Battery ADC divider**: 2× `100 kΩ` resistors (for 1S LiPo) + decoupling caps.

### 3.2 Real-World SMC Solenoid Voltage Matrix & Open-Source Carrier Variants

Official SMC **S070B / SY114 / V114** low-voltage pilot coils are rated at **0.35 W** standard (**0.1 W** with power-saving circuit) with **±10%** allowable voltage fluctuation:

| SMC Coil Code | Rated Voltage | Nominal Resistance ($V^2/0.35\text{ W}$) | Nominal Current | Paintball Ecosystem |
| :--- | :--- | :--- | :--- | :--- |
| **`R`** (e.g. `S070B-R`) | **3 VDC** | ~`25.7 Ω` | ~`117 mA` | **Planet Eclipse flagship** (CS1, CS1.5, CSR, Geo 4, CS2, CS3, 180R) |
| **`S`** (e.g. `S070B-S` / `SY114`) | **5 VDC** | ~`71.4 Ω` | ~`70 mA` | Off-the-shelf industrial / legacy aftermarket boards |
| **`V`** (e.g. `S070B-X197`) | **6 VDC** | ~`102.8 Ω` | ~`58 mA` | **Planet Eclipse mid-range** (Gtek, 160R, 170R, Etha 2, Etha 3) |

Because Kinetic is open source and hardware-agnostic, the **Milestone 5** carrier PCB stays ultra-simple by offering **two forkable BOM options on one PCB footprint**:

- **Variant A (Default — Direct `1S 3.7 V LiPo` → `3 VDC` SMC, Zero Boost):** Fewest parts, smallest board, zero boost switching noise. Use Kinetic's **20 kHz Peak-and-Hold PWM** (`peak_hold_enable = 1`, e.g., 100% pull-in / ~60–70% hold duty) so a 3 V coil stays snappy and cool across the full 3.0–4.2 V LiPo charge range (since 4.2 V exceeds 3.3 V continuous rating).
- **Variant B (Optional Fork — `1S 3.7 V LiPo` + `MT3608` Boost → `5 V` / `6 V` / `9 V` SMC):** Populate the DNP `MT3608` SOT-23-6 boost footprint (2–24 V in, up to 28 V out, ~$0.12 IC) to drive off-the-shelf **5 V** (`S070B-S` / `SY114`), **6 V** (`S070B-X197`, Etha/Gtek/170R), or **9 V** legacy solenoids with regulated voltage independent of battery state. *(Note: `TPS61023` caps at 5.5 V max output / 5.7 V OVP, so `MT3608` is used to cover both 5 V and 6 V coils cleanly.)*

**Connectors:** **JST-PH 2.0 mm** for the 1S LiPo (matches standard LiPo packs; XIAO ESP32-C6 only has bottom SMD `BAT+`/`BAT-` pads) and **JST-ZH 1.5 mm** for solenoid, eyes, trigger, and optional **0.91" 128×32 SSD1306 I²C OLED** (use `JST-SH 1.0 mm` only for ultra-tight grip frames).

### 3.3 Recommended Hardware Tiers (v1)

| Tier | Hardware | Approx. Cost | Why It Fits Kinetic v1 |
| :--- | :--- | :--- | :--- |
| **Tier 1A (Bench Dev)** | **Seeed Studio XIAO ESP32-C6** (~$6) on breadboard + MOSFET/resistor breakout | ~$10–$12 | Native USB-C, **BLE 5.3 + Wi-Fi 6**, built-in 1S LiPo charger, 21 × 17.5 mm, Arduino/PlatformIO & ESP-IDF ready. |
| **Tier 1B (Pre-Built Universal)** | **Morlock MK4** (`morlockboards.com`) | ~$140 kit | Also **ESP32-C6** based, includes 4–20 V programmable boost, FETs, LiPo charger, 128×32 OLED — viable secondary board profile once GPIO mapping is verified. |
| **Tier 2 (v1 Target — Milestone 5)** | **Seeed XIAO ESP32-C6 + Tiny KiCad Carrier PCB** (~22 × 38 mm, 2-layer) | ~$6 MCU + ~$4–$7/board (JLCPCB / OSH Park) | **Dead-simple IO:** Castellate/socket the XIAO onto a tiny carrier with 1× MOSFET+diode, Variant A (direct 3 V SMC) or Variant B (DNP 5 V/6 V boost), eye resistors, tournament lock switch, piezo buzzer, optional SSD1306 I²C header, and **JST-PH/ZH** headers. |

### 3.4 Minimal v1 XIAO ESP32-C6 Pin Budget (9 Pins)
1. `GPIO_SOLENOID` (PWM-capable MOSFET gate)
2. `GPIO_EYE_TX` (pulsed IR emitter)
3. `GPIO_EYE_RX` (ADC-capable, supports digital break-beam & analog reflective)
4. `GPIO_TRIGGER` (interrupt + ADC-capable, supports microswitch, optical digital, & Hall analog)
5. `GPIO_BTN_POWER` (power/mode button)
6. `GPIO_TOURNEY_LOCK` (physical hardware tournament lock switch)
7. `GPIO_BATT_ADC` (battery voltage divider)
8. `I2C_SDA` / `I2C_SCL` (optional 128×32 SSD1306 OLED) or `GPIO_RGB_LED` (WS2812 status LED)

---

## 4. Phased Implementation Roadmap

- **Milestone 1 (Complete):** Pure C++17 `kinetic_core` + `hal` interfaces + `kinetic_sim` PC simulator + comprehensive NXL/PE/rMod automated test suite + C99 ABI + Python/Rust/WASM bindings + GitHub Actions CI.
- **Milestone 2 (Complete):** PlatformIO `targets/esp32/` HAL for **Seeed XIAO ESP32-C6** & **ESP32-C6-DevKitC-1** (`esp_timer` dwell safety cutoff, 20 kHz LEDC PWM, GPIO ISR trigger, NVS CRC32 storage, USB Serial + BLE GATT Nordic UART Service, Wokwi `wokwi.toml`/`diagram.json`). Note: ESP32-C6 deep-sleep GPIO wakeup requires LP GPIOs (`GPIO0`–`GPIO7`); current XIAO `D8`/`GPIO19` uses light sleep until the carrier PCB routes `POWER_BTN` to an LP pin.
- **Milestone 3 (Complete):** Browser-based **WebAssembly Simulator + Web Bluetooth / Web Serial Configurator** (`web-simulator/`, 5-language i18n, live telemetry polling, serialized command queue, JSON profile import/export).
- **Milestone 4 (Complete — Firmware Ready for Bench Validation):** Zero-dependency **0.91" SSD1306 128×32 I²C OLED** status driver (auto-probes `0x3C`/`0x3D`, silently skipped when absent, updated only when solenoid idle) + non-blocking **passive piezo buzzer** cues (boot, tournament lock/unlock, eye fault, brownout, CLI config save).
- **Milestone 5 (Complete — Ready for Fab!):** Native **KiCad 10** 2-layer carrier PCB (`hardware/kicad/kinetic_carrier_revA.kicad_pcb`, 26×44 mm, 32 footprints, 312 tracks, 48 vias, dual GND pours, **0 unconnected / 0 electrical/clearance/mask/silk DRC violations**), **OSH Park / JLCPCB Gerbers + `.zip`**, 3D `.STEP` + Build123d mechanical envelope, dual BOMs (Variant A direct 3 V SMC / Variant B `MT3608` 5 V–9 V boost), and JST-PH/ZH harness guide.
