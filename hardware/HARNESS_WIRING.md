# Pre-Crimped Harness & Connector Wiring Guide (Rev A)

All headers use standard **keyed JST connectors** so you can buy pre-crimped harness kits online (zero specialty crimp tools required!).

## Connector Quick Reference

| Designator | Part / Series | Pitch | Pins | Function |
| :--- | :--- | :--- | :--- | :--- |
| **`J1`** | **JST-PH** (`B2B-PH-K-S`) | `2.0 mm` | 2 | **1S 3.7 V LiPo Battery** |
| **`J2`** | **JST-ZH** (`B2B-ZR-SM4-TF` or TH `B2B-ZR`) | `1.5 mm` | 2 | **SMC Solenoid** (3 V / 5 V / 6 V) |
| **`J3`** | **JST-ZH** (`B4B-ZR`) | `1.5 mm` | 4 | **IR Breech Eyes** (break-beam or reflective) |
| **`J4`** | **JST-ZH** (`B3B-ZR`) | `1.5 mm` | 3 | **Trigger Sensor** (microswitch, optical, or Hall) |
| **`J5`** | **JST-ZH** (`B4B-ZR`) | `1.5 mm` | 4 | **Optional 0.91" 128×32 SSD1306 I²C OLED** (`0x3C`) |

> **Tip on Pre-Crimped Kits:** If your marker's grip frame is ultra-tight, you can swap `J2–J5` footprints to **JST-SH (1.0 mm)** — just check pin-1 orientation carefully.

---

## Pin-by-Pin Wiring

### `J1` — 1S 3.7 V LiPo Battery (`JST-PH 2.0 mm`, 2-pin)
- **Pin 1:** `VBAT` (`+`, **Red**)
- **Pin 2:** `GND` (`−`, **Black**)
- **⚠️ ALWAYS double-check LiPo connector polarity** before plugging in! Some drone/toy 1S LiPo packs ship with **reversed** JST-PH polarity.

### `J2` — SMC Solenoid (`JST-ZH 1.5 mm`, 2-pin)
- **Pin 1:** `VSOL` (`+`, **Red**)
- **Pin 2:** `SOL_DRAIN` (`−`, **Black**) — low-side MOSFET switched to GND
- Standard SMC pilot coils without LED indicators are **non-polarized**; if your SMC valve has an internal flyback/LED indicator, **Red (`+`) MUST go to Pin 1 (`VSOL`)**.

### `J3` — Breech Eyes (`JST-ZH 1.5 mm`, 4-pin)
- **Pin 1:** `TX+` (IR Emitter anode, via onboard `150 Ω` resistor)
- **Pin 2:** `GND` (shared IR Emitter cathode & phototransistor emitter)
- **Pin 3:** `RX+` (phototransistor collector / sensor signal; onboard `4.7 kΩ` pull-up to `3V3`)
- **Pin 4:** `3V3` (power for 3-wire active optical eye boards; leave empty for plain 2-wire break-beam eyes)

### `J4` — Trigger (`JST-ZH 1.5 mm`, 3-pin)
- **Pin 1:** `3V3` (**Red** — leave disconnected for a passive microswitch)
- **Pin 2:** `SIG` (**Yellow / White** — active-LOW for microswitch/optical, analog voltage for Hall)
- **Pin 3:** `GND` (**Black**)

### `J5` — Optional 0.91" SSD1306 128×32 OLED (`JST-ZH 1.5 mm`, 4-pin)
Match the silkscreen labels printed on the OLED module (`GND`, `VCC`, `SCL`, `SDA`):
- **Pin 1:** `GND` (**Black**)
- **Pin 2:** `3V3` (**Red**)
- **Pin 3:** `SCL` (**Yellow** → XIAO `D5` / `GPIO23`)
- **Pin 4:** `SDA` (**Blue / Green** → XIAO `D4` / `GPIO22`)
- **No OLED wired?** Leave `J5` unplugged — Kinetic firmware auto-probes `0x3C`/`0x3D` once at boot and skips OLED updates with zero delay.
