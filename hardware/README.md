# Kinetic Carrier PCB — Milestone 5 Hardware Design Pack (Rev A)

Tiny, hand-solderable **2-layer carrier PCB (`26.0 × 44.0 × 1.6 mm`)** for the **Seeed Studio XIAO ESP32-C6** (`21.0 × 17.5 mm`). Designed for **one-shot fabrication at OSH Park or JLCPCB** with standard **JST-PH 2.0 mm** (battery) and **JST-ZH 1.5 mm** (solenoid, eyes, trigger, optional OLED) connectors so cheap pre-crimped harnesses plug straight in.

## Two Forkable Variants on One PCB

| Variant | Power Rail | Target Solenoid | Boost Section (`U2/L1/D2/R_FB`) | Est. Carrier Parts Cost (excl. XIAO) |
| :--- | :--- | :--- | :--- | :--- |
| **Variant A (Default — Simplest)** | Direct `1S 3.7 V LiPo` (`3.0–4.2 V`) | **3 VDC SMC** (`S070B-R`, ~`25.7 Ω`, CS1–CS3 / Geo4 / 180R) | **DNP** (bridge solder jumper **`JP1`** `VBAT → VSOL`) | ~`$2.50`–`$3.50` |
| **Variant B (Boosted Fork)** | `1S LiPo` → **`MT3608`** Boost (`5 V / 6 V / 9 V`) | **5 V** (`S070B-S`), **6 V** (`S070B-X197`, Etha/Gtek/170R), or **9 V** legacy | **Populated** (leave **`JP1` OPEN**; pick `R_FB1` for target voltage) | ~`$3.50`–`$4.50` |

> **Why `MT3608` instead of `TPS61023`?** The `TPS61023` caps at `5.5 V` max output (OVP trips at `5.7 V`), so it cannot drive **6 VDC** Planet Eclipse mid-range SMC coils (`S070B-X197`). The **`MT3608`** (SOT-23-6, `2–24 V` in, up to `28 V` out, `4 A` peak switch, `V_FB = 0.6 V`) is easy to hand-solder and covers **5 V, 6 V, and 9 V** with a single resistor change.

> **Variant A Peak-and-Hold Note:** A freshly charged 1S LiPo sits at `4.2 V`, above a `3 V` SMC coil's `3.3 V` continuous spec (`±10%`). Enable Kinetic's 20 kHz Peak-and-Hold PWM (`SET peak_hold_enable 1`, e.g., `peak_time_tenths_ms 30`, `hold_duty_pct 60`) on Variant A builds so the coil runs cool and snappy from `4.2 V` down to `3.2 V`.

## Files in This Folder

- **[SCHEMATIC_AND_NETLIST.md](SCHEMATIC_AND_NETLIST.md)** — Pin-by-pin schematic blocks, exact netlist, `MT3608` feedback resistor table, and safety protections.
- **[HARNESS_WIRING.md](HARNESS_WIRING.md)** — JST-PH / JST-ZH connector pinouts and pre-crimped harness color guide.
- **[BOM_variant_A_3v_direct.csv](BOM_variant_A_3v_direct.csv)** — Direct 3 V SMC bill of materials.
- **[BOM_variant_B_5v_6v_boost.csv](BOM_variant_B_5v_6v_boost.csv)** — Boosted 5 V / 6 V / 9 V SMC bill of materials.
- **`cad/build_carrier_envelope.py`** — Parametric Build123d 3D mechanical model & clearance script (`kinetic_carrier_revA.step` / `.stl` + 4-view render).
- **`kicad/kinetic_carrier_revA.kicad_pcb`** — Native **KiCad 10** 2-layer PCB (ready for direct drag-and-drop upload to **OSH Park**!).
- **`kicad/kinetic_carrier_revA_gerbers.zip`** & **`kicad/gerbers/`** — Complete Gerber + Excellon drill pack (ready for **JLCPCB / PCBWay / OSH Park**).
- **`kicad/kinetic_carrier_revA_pcb.step`** & **`kicad/kinetic_carrier_revA_pcb_3d.png`** — KiCad 10 exported 3D board geometry and rendered top view.
- **`kicad/generate_kinetic_pcb.py`** — Deterministic stdlib-only generator + 2-layer A* router so anyone can fork dimensions/nets cleanly.

## OSH Park & JLCPCB 2-Layer Manufacturing Rules

Use these conservative rules so the board clears **both** OSH Park 2-layer and JLCPCB standard 2-layer with huge margin:

| Rule | Fab Minimum (OSH Park 2L) | Kinetic Rev A Design Rule |
| :--- | :--- | :--- |
| Copper weight / Thickness | 1 oz / 1.6 mm FR-4 | **1 oz / 1.6 mm FR-4** |
| Signal trace width / space | 6 mil / 6 mil | **10 mil / 8 mil** |
| Power traces (`VBAT`, `VSOL`, `SW`, `GND`) | 6 mil | **30–40 mil** + solid **bottom GND pour** |
| Via drill / outer diameter | 10 mil drill / 20 mil pad | **12 mil (0.3 mm) drill / 24 mil (0.6 mm) pad** |
| Solder mask expansion | 0–2 mil | **2 mil** |
| Mounting holes | Non-plated M2 | **2× Ø2.2 mm NPTH** (M2 clearance) at corners |
| Silkscreen min line / height | 5 mil / 30 mil | **6 mil / 40 mil** (`1.0 mm`) |

## XIAO ESP32-C6 Rev A Pin Map (vs. Bench Breadboard)

> **Important Note on Deep-Sleep Wakeup:** On ESP32-C6, true deep-sleep GPIO wake (`esp_sleep_enable_ext1_wakeup_io`) only works on **LP GPIOs (`GPIO0`–`GPIO7`)**. On the XIAO ESP32-C6, those are **`D0` (`GPIO0`)**, **`D1` (`GPIO1`)**, and **`D2` (`GPIO2`)**.
>
> The current firmware ([board_pins.hpp](../targets/esp32/include/board_pins.hpp)) keeps `POWER_BTN` on `D8`/`GPIO19` (light-sleep fallback) so it matches breadboard wiring cleanly. For Rev A PCB deep-sleep wake, `POWER_BTN` can either stay on `D8` (light sleep, still very low draw) or swap with `D0` (`GPIO0`) via a build flag (`-DKINETIC_HW_REV_A=1`) in a follow-up firmware tweak.

| XIAO Pin | ESP32-C6 GPIO | LP Wake? | Rev A Function | Notes |
| :--- | :--- | :--- | :--- | :--- |
| `D0` | `GPIO0` (ADC1_CH0) | Yes | `BATT_ADC` | `100 kΩ / 100 kΩ` divider from `VBAT` |
| `D1` | `GPIO1` (ADC1_CH1) | Yes | `EYE_RX` | `4.7 kΩ` pull-up to `3V3`; digital OR analog reflective |
| `D2` | `GPIO2` (ADC1_CH2) | Yes | `TRIGGER` | Internal pull-up + `10 kΩ` ext / `10 nF` RC optional filter |
| `D3` | `GPIO21` | No | `BUZZER` | Passive piezo via `100 Ω` (inaudible to `<10 µs` reset blip) |
| `D4` | `GPIO22` | No | `I2C_SDA` | Optional `0.91"` 128×32 SSD1306 OLED (`0x3C`) |
| `D5` | `GPIO23` | No | `I2C_SCL` | Optional `0.91"` 128×32 SSD1306 OLED (`0x3C`) |
| `D6` | `GPIO16` | No | **NC (`U0TXD`)** | **Kept unused** so ROM UART0 boot logs never glitch solenoid/IO |
| `D7` | `GPIO17` | No | `EYE_TX` | `150 Ω` current limit → IR emitter LED (`U0RXD`, quiet at boot) |
| `D8` | `GPIO19` | No | `POWER_BTN` | Active-LOW momentary button to `GND` |
| `D9` | `GPIO20` | No | **`SOL_PWM`** | `10 kΩ` pulldown `R2` + `100 Ω` `R1` → `AO3400A` gate (zero boot log!) |
| `D10` | `GPIO18` | No | `TOURNEY_LOCK` | Recessed slide switch / 2-pin jumper to `GND` |
| Thru-hole `BAT+ / BAT-` | `BAT+ / BAT-` | — | `VBAT` / `GND` | Thru-hole jumper pads inside `U1` footprint connect `J1` (JST-PH 2.0 mm) to XIAO underside battery pads |

## KiCad 10 DRC & Manufacturing Verification Status

Generated and verified with **KiCad 10.0.9** (`kicad-cli pcb drc --refill-zones`):
- **Board:** `26.0 × 44.0 × 1.6 mm`, **34 footprints** (including DNP `C7`/`C8`, diode cathode bars, IC pin-1 dots, `+` polarity marks, and thru-hole `BAT+`/`BAT-` jumper taps), **20 nets**, **332 track segments**, **49 vias**, dual **`F.Cu` + `B.Cu` `GND` copper pours**.
- **Unconnected items:** **`0`**
- **Electrical / Clearance / Crossing / Short / Mask Bridge / Hole / Thermal / Silkscreen violations:** **`0`**
- *(Only 34 benign `lib_footprint_issues` warnings remain because inline footprints `Kinetic:*` aren't registered in the user's global KiCad library table.)*

> **Rebuilding / tweaking the PCB:** Run `py generate_kinetic_pcb.py` in `hardware/kicad/` (requires only Python stdlib) and re-run `kicad-cli pcb drc --refill-zones kinetic_carrier_revA.kicad_pcb`.
>
> **Ordering:** Upload **`hardware/kicad/kinetic_carrier_revA.kicad_pcb`** directly to **OSH Park**, or upload **`hardware/kicad/kinetic_carrier_revA_gerbers.zip`** to **JLCPCB / PCBWay** (2-layer, `1.6 mm` FR-4, `1 oz` copper).

## Bench Bring-Up Checklist

1. **Before plugging in XIAO or solenoid:** inspect `VSOL`/`GND` and `3V3`/`GND` continuity (zero shorts).
2. **Variant A:** verify `JP1` is bridged and `U2/L1/D2` are unpopulated. **Variant B:** verify `JP1` is **OPEN** and measure `VSOL` **before** attaching the solenoid (`5.0 V ± 0.2 V` or `6.0 V ± 0.2 V`).
3. Verify `SOL_PWM` gate is `0 V` at reset/power-up (`10 kΩ` pulldown `R2` holds `AO3400A` off even if MCU pins float).
4. Attach a **330 Ω test LED** on `J2` (solenoid connector) first and dry-test NXL 10.2 BPS cycling, eye fault, and tournament lock before connecting a real SMC coil.
5. For real **3 V SMC** coils on Variant A, verify `peak_hold_enable = 1` over USB/BLE before prolonged dry firing.
