# Kinetic — Open-Source Paintball Marker Firmware & Simulator

**Kinetic** is an MIT-licensed, hardware-agnostic, unit-tested firmware platform designed to bring **modern Planet Eclipse-class configurability, strict NXL 2025/2026 tournament compliance, and reliability** to affordable off-the-shelf microcontrollers and drop-in carrier boards.

## v1 Scope & Default Solenoid Baseline

- **Single-Solenoid Open-Bolt Markers** (compatible with industry-standard **0.35 W SMC S070B / SY114** pilot solenoids: **3 V** `S070B-R` ~25.7 Ω on CS1–CS3/Geo4/180R, **5 V** `S070B-S`, and **6 V** `S070B-X197` on Gtek/170R/Etha 2–3; default hardware fork is **1S 3.7 V LiPo → 3 V SMC** with optional DNP 5 V/6 V boost footprint).
- **Strict 2025/2026 NXL 10.5 BPS Compliance** (`95,239 µs` hard spacing floor, `10.2 BPS` default cap, 3 semi-auto pulls before ramp, `<= 200 ms` kick-in & sustain, zero runaway trailing buffered shots).
- **Planet Eclipse Parameter Parity**: `PULL TM`, `REL TM`, `DEBOUNCE`, `rMod` adaptive `SLOW_DEBOUNCE` + `CYCLE_INHIBIT`, `EMPTY` bolt-clear filter, `BIP` delay, 3-strike auto-recovering eye fault fallback, `FSDO/ABS` dwell boost, optional Peak-and-Hold solenoid PWM, Mech Telemetry Mode, Dry-Fire safety interlock, 4 profiles, and Hardware Tournament Lock.
- **Multi-Language Bindings & Zero-Dependency Core**:
  - **C++17 Core (`core/`)**: zero MCU headers, zero heap allocation, deterministic `uint64_t` microsecond clock.
  - **C99 ABI (`core/include/kinetic/kinetic_c.h`)** + shared library (`kinetic.dll` / `libkinetic.so` / `libkinetic.dylib`).
  - **Python `ctypes` (`bindings/python/kinetic.py`)**: zero-dependency Python 3 wrapper + `unittest` suite.
  - **Rust FFI (`bindings/rust/`)**: `#[repr(C)]` safe RAII bindings (`kinetic-board` crate).
  - **WebAssembly (`web-simulator/kinetic.wasm`) + 5-Language Browser UI (`EN / ES / FR / DE / PT`)**: runs the exact compiled firmware in any browser with a 4-channel SMC solenoid oscilloscope.

*(Dual-Stage Predictive Eyes, Kinetic Differential Trigger DSP, and Dual-Solenoid Closed-Bolt support are intentionally scoped to **[v2](docs/04_v2_roadmap.md)** so v1 stays lean and rock-solid.)*

## Interactive Browser Board Simulator & Live Hardware Configurator

Serve the self-contained WebAssembly simulator + Web Serial / Web Bluetooth configurator locally (zero external CDN dependencies):

```bat
cd /d c:\AGProj\Tabs\kinetic && py -m http.server 8080 -d web-simulator
```
Then open `http://localhost:8080` in Chrome or Edge. Click **USB Serial** (115200 baud) or **BLE** (Nordic UART Service `Kinetic-PB`) to switch seamlessly from the in-browser WASM simulator to a live ESP32-C6 board.

To rebuild `web-simulator/kinetic.wasm` from source (requires Zig):

```powershell
cd c:\AGProj\Tabs\kinetic; .\scripts\build_wasm.ps1   # or ./scripts/build_wasm.sh on Linux/macOS
```

## ESP32-C6 Firmware (PlatformIO + Wokwi Simulation)

The `targets/esp32/` project compiles the exact same zero-heap C++17 `core/` with `esp_timer` one-shot solenoid dwell cutoff, 20 kHz LEDC PWM Peak-and-Hold drive, NVS CRC32 storage, USB Serial CLI, BLE GATT Nordic UART Service (`Kinetic-PB`), optional auto-detected **0.91" 128×32 SSD1306 I²C OLED** (`0x3C`/`0x3D`), and non-blocking **passive piezo buzzer** cues:

```bat
:: Build for Seeed Studio XIAO ESP32-C6 (default)
cd /d c:\AGProj\Tabs\kinetic\targets\esp32 && pio run -e xiao_esp32c6

:: Build for ESP32-C6-DevKitC-1 (Wokwi virtual simulation)
cd /d c:\AGProj\Tabs\kinetic\targets\esp32 && pio run -e esp32c6_devkit

:: Flash connected XIAO ESP32-C6 over USB-C
cd /d c:\AGProj\Tabs\kinetic\targets\esp32 && pio run -e xiao_esp32c6 -t upload
```

See `targets/esp32/include/board_pins.hpp` for full pin assignments and `targets/esp32/wokwi.toml` + `diagram.json` for virtual ESP32-C6 simulation in VS Code / Wokwi CLI.

## Build & Test (Native Host + Bindings)

```bat
cd /d c:\AGProj\Tabs\kinetic && cmake -B build -G Ninja && cmake --build build
cd /d c:\AGProj\Tabs\kinetic && ctest --test-dir build --output-on-failure --verbose
cd /d c:\AGProj\Tabs\kinetic && py bindings/python/test_kinetic.py -v
cd /d c:\AGProj\Tabs\kinetic && node tests/test_wasm.mjs
```

## Documentation

1. **[01_reference_analysis.md](docs/01_reference_analysis.md)** — Clean-room license audit and reverse-engineering of `rMod` (`VaporB72` / 4.20), `Tempest`, `GCode (v0_9)`, `YAAB`, `CodeX v1.3`, and `Mini Morlock`.
2. **[02_planet_eclipse_and_tournament_spec.md](docs/02_planet_eclipse_and_tournament_spec.md)** — Feature parity matrix against modern Planet Eclipse MME / E-Portal boards (CS3, Geo R5, LV2, 180R), tournament mode rules, and parameter definitions.
3. **[03_architecture_and_hardware_plan.md](docs/03_architecture_and_hardware_plan.md)** — Portable `core/` + thin `hal/` C++17 architecture, deterministic PC simulator & CI tests, Seeed XIAO ESP32-C6 + tiny KiCad carrier PCB plan, and milestones.
4. **[04_v2_roadmap.md](docs/04_v2_roadmap.md)** — v2 roadmap: Dual-Stage Predictive Eyes (with 4C patent/trademark audit), Kinetic Differential Trigger (analog Rapid-Trigger DSP), and Dual-Solenoid Closed-Bolt sequencing.
