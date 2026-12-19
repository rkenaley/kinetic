# 04 — Kinetic v2 Roadmap (Deferred Features & IP/Engineering Notes)

To keep **Kinetic v1** lean, ultra-reliable, and easy to wire with minimal off-the-shelf IO, three exciting advanced features are deliberately scoped to **v2**.

---

## 1. Dual-Stage Predictive Eyes ("4C-Style" Velocity Tracking)

### 1.1 Patent & Trademark Audit (4C Eye System)
- **Trademark:** **`4C®`** is a registered trademark of **Extreme Paintball Design, LLC** (popularized on Bob Long Marq / Vice / Protege / G6R / Insight / Onslaught / Field One Force markers and Kila eye kits). **Do not use the "4C" name** in Kinetic; refer to the feature generically as **Dual-Stage Predictive Eyes** (or **Two-Stage Velocity Eyes**).
- **How It Works (`4cpaintball.com` technical description):** Standard break-beam eyes sit at the bottom of the breech and only trigger after the ball settles, leaving ~15–20+ ms of solenoid + pneumatic lag per cycle. A dual-stage breech setup adds an **upper breech sensor** above the **lower staging sensor**. By timestamping bolt retraction past the sensors and measuring `Δt` as the incoming paintball crosses the upper sensor and arrives at the lower sensor, the board estimates ball feed velocity (distinguishing force-fed vs. gravity hoppers) and **pre-energizes the solenoid early** so the bolt starts moving the exact millisecond the ball seats.
- **Patent Status & Timeline:**
  - Throughout 2006–2009 Bob Long / Tadao / Kila manuals, Extreme Paintball Design LLC marked 4C as **"patent pending"**, and `4cpaintball.com` later described it as **"patented System Enhancing Eye logic"** (without listing a patent number; public USPTO searches under `"Extreme Paintball Design"` do not surface an issued utility patent under that assignee name).
  - For comparison, Dye Precision's foundational anti-chop eye patent (**US 7,765,998 B2**, *"Anti-chop eyes for a paintball marker"*) was filed **September 28, 2006** and issued **August 3, 2010**—reaching its 20-year statutory expiration window around **September 28, 2026** (subject to any Patent Term Adjustment).
  - **Bottom line:** Any U.S. utility patent claiming priority to the 2006–2008 era is either expired or reaching the end of its 20-year term in 2026–2028. If Kinetic v2 ever commercializes hardware, perform a quick final check on [USPTO Patent Center](https://patentcenter.uspto.gov/) for exact expiration/PTA dates and avoid Extreme Paintball Design's trademarks.

### 1.2 v2 Software Integration Plan
- Extend `HardwareInputs` with `eye_upper_raw` / `eye_upper_adc` and extend `EyeController` with:
  - Upper→Lower transit timer (`t_lower - t_upper`) + Exponential Moving Average (`estimated_drop_us`)
  - Configurable `solenoid_preempt_us` (clamped safely so `preempt_us <= solenoid_lag_us` and firing never begins unless the upper sensor actually confirmed a ball entering the feedneck/breech)
  - Automatic fallback to standard single-stage lower-eye behavior if the upper sensor misses or fails.

---

## 2. Kinetic Differential Trigger (Analog Rapid-Trigger)

![Ryan's original Kinetic Differential Trigger schematic](assets/kinetic_differential_trigger_2000s.jpg)

### 2.1 Origin & Core Idea (from Ryan's `trigger explanation.doc` + Schematic)
Years before modern gaming keyboards popularized "Rapid Trigger," Ryan designed the **Kinetic Differential Trigger** around an analog optical break-beam (or Hall-effect) trigger sensor and a dual-op-amp window comparator (`741` + `1N914` diodes) comparing:
- **`Vin` (Unfiltered instantaneous sensor voltage):** tracks exact physical trigger position continuously across the full stroke (even 0.5–1.0 inch of comfortable travel).
- **`Vref` (RC low-pass filtered moving reference):** tracks recent average position.

As Ryan wrote in `trigger explanation.doc`:
> *"With optical sensors, and some clever coding, you could create a trigger that fires every time the trigger moves back at all... and resets and is ready for a pull as soon as the trigger has moved [forward] at all... Within that inch of trigger play, you have infinite firing and return points... Basically, it IS the NPPL rule."*

Even though unlimited semi-auto has given way to **10.5 BPS NXL ramping**, a Differential / Rapid-Trigger mode in **v2** still gives players a noticeably lighter, zero-deadzone feel during fast walking and eliminates finicky microswitch set-screw tuning.

### 2.2 Modern v2 Digital DSP Formulation (Zero Op-Amps Required)
Instead of external `741` op-amps, resistors, and diodes, an ESP32-C6 / STM32 **12-bit ADC** connected directly to an optical phototransistor or linear Hall sensor (`DRV5055` / `SS49E`) implements the exact differential logic cleanly in `TriggerFilter`:
1. **Peak/Valley Tracking (Modern Rapid Trigger) OR EMA Baseline (`Vin` vs `Vref`):**
   - Track directional extrema `(v_peak, v_valley)` as the trigger travels along its stroke (once past a configurable deadzone near rest):
   - **Pull Triggered:** when `v_now >= v_valley + pull_delta_counts` (e.g., `0.15 mm` inward motion from any reversal point), fire pull event and reset `v_peak = v_now`.
   - **Reset Triggered:** when `v_now <= v_peak - release_delta_counts` (e.g., `0.15 mm` outward return from any point), re-arm immediately and reset `v_valley = v_now`.
   - **EMA Variant (Direct Digital Equivalent of the 2000s Schematic):** `v_ref += (v_in - v_ref) >> alpha`, firing when `v_in - v_ref > +pull_delta` and resetting when `v_in - v_ref < -release_delta`.
2. **Tournament Legality Guard:** Feed the synthesized digital pull/release events into the exact same `PULL_TM`, `REL_TM`, `DEBOUNCE`, `CYCLE_INHIBIT`, and `NXL 10.5 BPS` stages so differential responsiveness never violates debounce or ROF limits.

---

## 3. Dual-Solenoid / Closed-Bolt Support (v2)
- Add a second MOSFET channel (`SOLENOID2`) and closed-bolt sequencer (`dwell -> bolt_delay -> bolt_open -> eyes/fallback -> bolt_close`, plus optional Sniper split-cycle mode), building on the `rMod` (`CloseBolt.c`) and `YAAB` patterns analyzed in [01_reference_analysis.md](01_reference_analysis.md).
