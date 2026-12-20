# Kinetic Carrier PCB (Rev A) — Schematic Blocks & Netlist

Single-source reference for capturing the Rev A carrier PCB in KiCad (or any ECAD tool). All components use hobbyist-friendly footprints (**0603** passives, **SOT-23** MOSFET, **SOT-23-6** optional boost, **SMA** diodes, standard JST headers).

---

## 1. Power Input & Battery Sensing (`J1`, `R5`, `R6`, `C1`, `C2`)

```text
J1 (JST-PH 2.0mm, 2-pin)
  Pin 1 ──► VBAT ──┬──► XIAO BAT+ pad (charges 1S LiPo over USB-C!)
                   ├──► C1 (10µF 16V 0805) ── GND
                   ├──► R5 (100kΩ 1%) ── BATT_ADC (XIAO D0 / GPIO0) ── R6 (100kΩ 1%) ── GND
                   ├──► JP1 (Variant A solder jumper) ──► VSOL
                   └──► [Variant B only] MT3608 Boost Input
  Pin 2 ──► GND  ──► Solid bottom GND plane + XIAO BAT- / GND
```

- **Divider ratio:** `2.0x` (`4.20 V` full LiPo → `2.10 V` at ADC, safely inside ESP32-C6's `0–3.3 V` ADC range). Matches `kBattDividerRatio = 2.0f` in [board_pins.hpp](../targets/esp32/include/board_pins.hpp).
- **Quiescent draw:** `4.2 V / 200 kΩ = 21 µA`.
- **Reverse-polarity note:** Standard JST-PH 2.0 mm is keyed. **Always verify LiPo polarity before plugging in** (red/black wire polarity is NOT universal across off-brand Amazon LiPo packs!). Optional upgrade: add a P-MOSFET (`AO3401A`) ideal-diode on `VBAT`.

---

## 2. Optional Solenoid Boost Converter — Variant B Only (`U2`, `L1`, `D2`, `R7`, `R8`, `C3`, `C4`)

> **Variant A (Direct 3 V SMC):** Leave `U2`, `L1`, `D2`, `R7`, `R8`, `C3`, `C4` **DNP**, and bridge **`JP1`**.
> **Variant B (5 V / 6 V / 9 V SMC):** Leave **`JP1` OPEN**, populate all parts below.

```text
VBAT ──┬──► U2.5 (IN) & U2.4 (EN)
       ├──► C3 (22µF 16V 0805) ── GND
       └──► L1 (4.7µH, Isat >= 2.0A, shielded SMD) ── SW ──┬──► U2.1 (SW)
                                                           └──► D2 (SS34 SMA, anode→SW, cathode→VSOL)

VSOL ──┬──► C4 (22µF 25V 0805) ── GND
       ├──► C5 (100nF 25V 0603) ── GND
       └──► R7 (top FB resistor, 1%) ── FB (U2.3) ── R8 (10.0kΩ 1%) ── GND

U2.2 (GND) ──► GND (short, wide star connection to C3/C4 GND)
```

### `MT3608` Feedback Divider Table ($V_{OUT} = 0.6\text{ V} \times (1 + R_7 / R_8)$, $R_8 = 10.0\text{ k}\Omega$ 1%)

| Target Solenoid Rail | `R7` (E96 1%) | `R8` (E96 1%) | Resulting $V_{OUT}$ | Compatible SMC Coils |
| :--- | :--- | :--- | :--- | :--- |
| **5.0 VDC** | `73.2 kΩ` | `10.0 kΩ` | **`4.99 V`** | `S070B-S` / `SY114` 5 V (`~71 Ω`) |
| **6.0 VDC** | `90.9 kΩ` | `10.0 kΩ` | **`6.05 V`** | `S070B-X197` 6 V (`~103 Ω`, Gtek/160R/170R/Etha 2–3) |
| **9.0 VDC** | `140 kΩ` | `10.0 kΩ` | **`9.00 V`** | Legacy 9 V pilot coils (verify `C4` is `>= 16–25 V`!) |

- **Peak-and-Hold / Layout Rules:** Keep `SW` node copper compact and away from `FB`, `EYE_RX`, and `TRIGGER`. Keep `C4` right next to `D2` cathode and `U2.2` GND.

---

## 3. Low-Side Solenoid Driver Stage (`Q1`, `D1`, `R1`, `R2`, `J2`)

Works identically for **3 V, 5 V, 6 V, and 9 V** coils (up to `30 V` / `5.7 A` continuous!).

```text
J2 (JST-ZH 1.5mm, 2-pin — SMC Solenoid)
  Pin 1 ──► VSOL ──┬──► D1 Cathode (SS14 SMA Schottky flyback diode!)
                   └──► C6 (100µF 16V bulk electrolytic OR 2x 22µF 16V 1206 ceramic) ── GND
  Pin 2 ──► SOL_DRAIN ──┬──► D1 Anode
                        └──► Q1.D (AO3400A SOT-23, N-MOSFET)

SOL_PWM (XIAO D6 / GPIO16) ──► R1 (100Ω 0603) ──┬──► Q1.G (Gate)
                                                └──► R2 (10kΩ 0603) ── GND
Q1.S (Source) ──► GND (wide return trace directly to C6 / J1 GND)
```

- **Why `R2` (`10 kΩ`) matters:** Guarantees `Q1` stays **hard OFF** during MCU reset, bootloader flashing, and deep sleep.
- **Why `D1` (`SS14`) is mandatory:** Clamps the inductive flyback spike from the SMC coil (`L ≈ 2–6 mH`) to `VSOL + 0.4 V`, protecting `Q1` and preventing board resets.

---

## 4. Breech Eye Conditioning (`J3`, `R3`, `R4`, `C7`)

Supports **both** digital break-beam eyes (Emitter LED + NPN phototransistor) **and** analog reflective eyes!

```text
J3 (JST-ZH 1.5mm, 4-pin — IR Breech Eyes)
  Pin 1 (TX+) ◄── R3 (150Ω 0603) ◄── EYE_TX (XIAO D7 / GPIO17)   [~13 mA @ 3.3V w/ 1.2V IR LED]
  Pin 2 (GND) ──► GND  (shared return for TX− and RX Emitter)
  Pin 3 (RX+) ──► EYE_RX (XIAO D1 / GPIO1) ──┬──► R4 (4.7kΩ 0603) ──► 3V3
                                             └──► C7 (100pF DNP, optional RF filter) ── GND
  Pin 4 (3V3) ──► 3V3  (spare rail for active/powered optical eye boards)
```

- **Compatibility:**
  - *2-wire Emitter + 2-wire Phototransistor break-beam:* wire Emitter (`Pin 1 → Pin 2`) and Phototransistor (`Pin 3 → Pin 2`). Leave `Pin 4` unused.
  - *3-wire active optical eye sensor (`VCC/GND/OUT`):* use `Pin 4`, `Pin 2`, `Pin 3`.

---

## 5. Trigger Input (`J4`, `R9`, `C8`)

Supports **microswitch**, **digital optical interrupter**, and **analog Hall-effect sensor** (`3V3` powered).

```text
J4 (JST-ZH 1.5mm, 3-pin — Trigger)
  Pin 1 (3V3) ──► 3V3 (for Hall/optical sensors; leave unused for microswitch)
  Pin 2 (SIG) ──► TRIGGER (XIAO D2 / GPIO2) ──┬──► R9 (10kΩ 0603, DNP ok; internal pull-up also on) ──► 3V3
                                              └──► C8 (1nF 0603, DNP for Hall/fast optical) ── GND
  Pin 3 (GND) ──► GND
```

---

## 6. Optional Commodity OLED, Piezo Buzzer & Controls (`J5`, `BZ1`, `SW1`, `SW2`)

```text
J5 (JST-ZH 1.5mm, 4-pin — Optional 0.91" 128x32 SSD1306 I2C OLED, addr 0x3C)
  Pin 1 (GND) ──► GND
  Pin 2 (VCC) ──► 3V3
  Pin 3 (SCL) ──► I2C_SCL (XIAO D5 / GPIO23)  [SSD1306 modules include 4.7k-10k pull-ups]
  Pin 4 (SDA) ──► I2C_SDA (XIAO D4 / GPIO22)

BZ1 (Passive Piezo Buzzer, 5mm-9mm SMD or THT)
  Pin 1 ◄── R10 (100Ω 0603) ◄── BUZZER (XIAO D9 / GPIO20)
  Pin 2 ──► GND

SW1 (Tournament Lock — Recessed SPDT Slide Switch or 2-pin jumper)
  Pin 1 ──► TOURNEY_LOCK (XIAO D10 / GPIO18, internal pull-up active)
  Pin 2 ──► GND (closed = LOCKED)

SW2 (Power / Menu Momentary Tact Switch)
  Pin 1 ──► POWER_BTN (XIAO D8 / GPIO19, internal pull-up active)
  Pin 2 ──► GND (pressed = LOW)
```

---

## 7. Complete Netlist Summary

| Net Name | Connected Pins |
| :--- | :--- |
| `GND` | `J1.2`, `U1.GND`, `U1.BAT-`, `C1.2`, `R6.2`, `U2.2`, `C3.2`, `C4.2`, `C5.2`, `R8.2`, `C6.2`, `Q1.S`, `R2.2`, `J3.2`, `C7.2`, `J4.3`, `C8.2`, `J5.1`, `BZ1.2`, `SW1.2`, `SW2.2` |
| `VBAT` | `J1.1`, `U1.BAT+`, `C1.1`, `R5.1`, `JP1.1`, `U2.5`, `U2.4`, `C3.1`, `L1.1` |
| `VSOL` | `JP1.2`, `D2.K`, `C4.1`, `C5.1`, `C6.1`, `R7.1`, `J2.1`, `D1.K` |
| `3V3` | `U1.3V3`, `R4.1`, `J3.4`, `J4.1`, `R9.1`, `J5.2` |
| `BATT_ADC` | `U1.D0 (GPIO0)`, `R5.2`, `R6.1` |
| `EYE_RX` | `U1.D1 (GPIO1)`, `J3.3`, `R4.2`, `C7.1` |
| `TRIGGER` | `U1.D2 (GPIO2)`, `J4.2`, `R9.2`, `C8.1` |
| `I2C_SDA` | `U1.D4 (GPIO22)`, `J5.4` |
| `I2C_SCL` | `U1.D5 (GPIO23)`, `J5.3` |
| `SOL_PWM` | `U1.D6 (GPIO16)`, `R1.1` |
| `SOL_GATE` | `R1.2`, `R2.1`, `Q1.G` |
| `SOL_DRAIN` | `Q1.D`, `D1.A`, `J2.2` |
| `EYE_TX` | `U1.D7 (GPIO17)`, `R3.1` |
| `EYE_TX_LED` | `R3.2`, `J3.1` |
| `POWER_BTN` | `U1.D8 (GPIO19)`, `SW2.1` |
| `BUZZER` | `U1.D9 (GPIO20)`, `R10.1` |
| `BUZZER_DRV` | `R10.2`, `BZ1.1` |
| `TOURNEY_LOCK` | `U1.D10 (GPIO18)`, `SW1.1` |
| `SW_NODE` | `L1.2`, `U2.1`, `D2.A` (Variant B only) |
| `BOOST_FB` | `U2.3`, `R7.2`, `R8.1` (Variant B only) |
