# Water Level Monitor — Pseudocode

This document walks through how the program works, step by step, in plain
English before you look at the real C code in `main.c`. Read each section,
make sure it makes sense, then find the matching lines in `main.c` to see
how C expresses the same idea.

---

## 1 — Reading the sensor (the maths chain)

The pressure sensor outputs a voltage between 0.5 V and 4.5 V depending on
how much water is pressing on it. The Pico cannot measure voltage directly —
it measures a raw number between 0 and 4095 (12-bit ADC). Four conversions
turn that raw number into a depth in centimetres.

```
STEP 1 — raw ADC reading
    raw ← read ADC pin        // gives a whole number: 0 to 4095

STEP 2 — convert to the voltage the Pico actually sees at its pin
    pin_voltage ← raw × (3.3 ÷ 4096)
    // 3.3 V is the maximum the pin can handle
    // 4096 is the number of steps in a 12-bit ADC (2 to the power 12)
    //
    // Why 12-bit and not 10-bit?
    // ---------------------------
    // The number of bits determines how finely the ADC slices the voltage
    // range.  More bits = more slices = more precise readings.
    //
    //   10-bit ADC: 2^10 =  1024 steps → each step ≈ 3.3 ÷ 1024 ≈ 0.003 V
    //   12-bit ADC: 2^12 =  4096 steps → each step ≈ 3.3 ÷ 4096 ≈ 0.001 V
    //
    // After the full conversion chain (voltage → PSI → depth), one ADC step
    // corresponds to roughly:
    //   10-bit: ~0.08 cm of water depth  (coarser)
    //   12-bit: ~0.02 cm of water depth  (4× finer)
    //
    // The Pico's ADC hardware supports 12-bit natively, so we use all of it.
    // Ask yourself: at what point does adding more bits stop being useful?
    // (Hint: sensor noise and resistor tolerances also limit real precision.)

STEP 3 — undo the resistor voltage divider
    sensor_voltage ← pin_voltage ÷ (7.5 ÷ (3.3 + 7.5))
    //
    // Why is there a voltage divider at all?
    // ----------------------------------------
    // The sensor outputs up to 4.5 V.  The Pico's ADC pin is rated for a
    // maximum of 3.3 V — applying 4.5 V would permanently damage the chip.
    // A resistor voltage divider is the simplest way to scale the voltage
    // down to a safe range before it reaches the pin.
    //
    // What does "scale the voltage down" actually mean physically?
    // -------------------------------------------------------------
    // The sensor wire carries an electrical potential (voltage) relative to
    // GND.  At full pressure, that potential is 4.5 V.  "Scaling it down"
    // does not change the signal's meaning — it just changes the number of
    // volts used to represent it.
    //
    // Think of it like unit conversion.  A distance of 1 mile and 1.609 km
    // describe the same physical length — just expressed on different scales.
    // The voltage divider is the conversion factor between the sensor's
    // 0.5–4.5 V scale and the Pico's 0.35–3.12 V scale.
    //
    // Electrically, what happens is this: the two resistors bleed some of
    // the current to GND before it reaches the ADC pin.  The more current
    // that is bled off through R2, the lower the voltage seen at the pin.
    // The ratio R2 / (R1 + R2) controls exactly how much is bled — in our
    // case about 30 % is lost to GND and 70 % reaches the pin, which is
    // why 4.5 V becomes 4.5 × 0.694 = 3.12 V.
    //
    // No information is lost in this process — the relationship between
    // pressure and voltage is still perfectly linear.  Step 3 in the code
    // simply reverses the scaling to restore the original voltage value
    // before converting to PSI.
    //
    // How a voltage divider works
    // ----------------------------
    // Two resistors are connected in series between the signal wire and GND.
    // The ADC pin taps off the junction between them.
    //
    // Full wiring diagram (sensor → breadboard → Pico):
    //
    //   PRESSURE SENSOR          BREADBOARD              PICO 2W
    //   ┌──────────────┐                              ┌───────────────┐
    //   │              │                              │               │
    //   │   5 V supply ├──────────────────────────────┤ VSYS  (pin 39)│
    //   │              │                              │               │
    //   │   GND        ├──────────────────────────────┤ GND   (any)   │
    //   │              │                              │               │
    //   │   Signal OUT ├──[R1  3.3 kΩ]──┬────────────┤ GPIO 26 (ADC0)│
    //   └──────────────┘                │            └───────────────┘
    //                                  [R2  7.5 kΩ]
    //                                   │
    //                                  GND
    //
    // The sensor's signal wire goes through R1 first, then splits:
    //   - one path continues to the Pico's ADC pin (GPIO 26)
    //   - the other path goes through R2 to GND
    //
    // Simplified schematic (just the divider):
    //
    //   sensor OUT ──[R1]──┬──> ADC pin (reads V_out)
    //                      │
    //                     [R2]
    //                      │
    //                     GND
    //
    // By Ohm's law the same current flows through both resistors (series
    // circuit), so the voltage splits in proportion to the resistance values:
    //
    //   V_out = V_in × R2 / (R1 + R2)          ← the voltage divider formula
    //
    // Where does this formula come from?
    // ------------------------------------
    // Total resistance in series: R_total = R1 + R2
    // Current through the circuit: I = V_in / R_total  (Ohm's law: V = IR)
    // Voltage across R2 only:      V_out = I × R2
    //                                    = (V_in / R_total) × R2
    //                                    = V_in × R2 / (R1 + R2)   ✓
    //
    // Why R1 = 3.3 kΩ and R2 = 7.5 kΩ specifically?
    // -------------------------------------------------
    // The constraint is that V_out must stay below 3.3 V even when the
    // sensor is at its maximum output of 4.5 V.  Rearranging the formula:
    //
    //   R2 / (R1 + R2) < 3.3 / 4.5
    //   R2 / (R1 + R2) < 0.733
    //
    // Any pair of resistors satisfying this inequality is safe.  The values
    // 3.3 kΩ and 7.5 kΩ were chosen because:
    //
    //   ratio = 7.5 / (3.3 + 7.5) = 7.5 / 10.8 ≈ 0.694
    //
    //   V_out at 4.5 V sensor output = 4.5 × 0.694 = 3.12 V  ✓  (< 3.3 V)
    //   V_out at 0.5 V sensor output = 0.5 × 0.694 = 0.35 V  ✓  (> 0 V)
    //
    // The ratio 0.694 gives about a 5 % safety margin below the 3.3 V limit,
    // which covers manufacturing tolerances in the resistors (typically ±5 %).
    // Both values are standard E24-series resistors, cheap and widely
    // available.  Many other pairs would also work — 3.3 kΩ / 7.5 kΩ just
    // happens to give a clean ratio with common parts.
    //
    // Undoing the divider in software
    // ---------------------------------
    // The ADC has already measured V_out (the divided-down voltage).
    // To recover the original sensor voltage we rearrange the formula:
    //
    //   V_in = V_out × (R1 + R2) / R2
    //        = V_out ÷ (R2 / (R1 + R2))
    //        = V_out ÷ 0.694
    //
    // That is exactly what the line of code above does.
    // Ask yourself: could you skip this step and work with V_out directly?
    // (Hint: yes — but then steps 4 and 5 would need different constants.)

STEP 4 — sensor voltage to pressure (from the sensor datasheet)
    pressure_psi ← (sensor_voltage − 0.5) ÷ 4.0 × 80
    // At 0 PSI the sensor outputs 0.5 V, at 80 PSI it outputs 4.5 V.
    // Subtracting 0.5 removes the offset.
    // Dividing by 4.0 (the 4 V span) gives a fraction between 0 and 1.
    // Multiplying by 80 scales that fraction to PSI.

STEP 5 — pressure to water depth
    pressure_pascal ← pressure_psi × 6894.76
    depth_metres    ← pressure_pascal ÷ (1000 × 9.81)
    depth_cm        ← depth_metres × 100
    // Physics: pressure = density × gravity × depth
    // Rearranged: depth = pressure ÷ (density × gravity)
    // Water density = 1000 kg/m³, gravity = 9.81 m/s²
    // 6894.76 converts PSI to Pascals (the SI unit for pressure)

RESULT
    return depth_cm
```

To check your understanding, work through an example by hand:
- If the ADC reads 2048 (exactly halfway), what depth does the formula give?
- Does that answer seem physically reasonable for the 0–80 PSI sensor range?

---

## 2 — The main monitoring loop

The program takes one baseline reading at startup (the "normal" water level)
and then repeatedly compares new readings to it. The alert fires once when the
level drops enough, and resets only after the level recovers — so the phone
is not flooded with repeated alerts while the water is still low.

```
ON STARTUP
    baseline_depth ← read_sensor()     // the normal, full water level
    alert_active   ← FALSE
    start Bluetooth advertising as "WaterMonitor"

EVERY 10 SECONDS (driven by a Bluetooth timer, not a sleep loop)
    current_depth ← read_sensor()
    drop          ← baseline_depth − current_depth

    build message ← "depth=X.XX cm  drop=X.XX cm"

    IF drop ≥ 4 cm AND alert_active = FALSE
        append to message ← "*** WATER LEVEL ALERT: dropped X cm ***"
        alert_active ← TRUE
        // alert_active = TRUE means: do not send another alert
        // until the level recovers, even if we keep measuring a big drop

    IF drop < 1 cm AND alert_active = TRUE
        // The water level has come back up — re-arm the alert
        append to message ← "Level recovered."
        baseline_depth ← current_depth   // update the baseline
        alert_active   ← FALSE
        // Ask yourself: why update baseline_depth here instead of
        // keeping the original startup reading forever?

    send message to phone over Bluetooth (if phone is connected)
    print message to USB serial console (always)
```

---

## 3 — How Bluetooth delivery works

The Pico uses a standard BLE profile called **Nordic UART Service (NUS)**.
NUS is designed to behave like a wireless serial cable — anything the Pico
sends appears as text in a BLE terminal app on the phone.

```
BLUETOOTH SETUP (runs once at startup)
    initialise BLE hardware
    register the NUS service (TX characteristic = Pico → phone)
    start advertising:
        broadcast the name "WaterMonitor" so phones can find it

WHEN A PHONE CONNECTS
    phone opens the NUS service
    phone enables notifications on the TX characteristic
        ("I want to receive text from the Pico")
    con_handle ← a number identifying this specific connection

WHEN A MESSAGE NEEDS TO BE SENT
    IF phone is connected
        ask the BLE stack "can you send now?"
        WHEN the stack says yes → send the text over BLE

WHEN THE PHONE DISCONNECTS
    con_handle ← INVALID
    restart advertising so another phone can connect

    // The Bluetooth stack handles all of the radio timing, packet
    // splitting, and acknowledgement automatically.
    // Ask yourself: why does the Pico ask "can you send now?" instead
    // of sending immediately?
    // (Answer: BLE has strict timing windows; the stack needs to
    //  schedule the transmission in the next available slot.)
```

---

## 4 — The big picture (everything together)

```
PROGRAM STARTS
    │
    ├── initialise ADC hardware
    ├── take baseline depth reading
    ├── initialise BLE (CYW43 chip + BTstack library)
    ├── register NUS service and event handlers
    ├── start advertising as "WaterMonitor"
    │
    └── hand control to the BLE run loop ─────────────────────────────┐
                                                                      │
        BLE run loop fires sensor timer every 10 seconds              │
            │                                                         │
            ├── read sensor → 5-step conversion → depth_cm           │
            ├── drop = baseline − depth_cm                            │
            ├── build text message with depth + drop                  │
            │                                                         │
            │   drop ≥ 4 cm AND not already alerted?                  │
            │        YES → append alert text to message               │
            │                                                         │
            │   drop < 1 cm AND alert was active?                     │
            │        YES → append recovery text, reset baseline       │
            │                                                         │
            ├── print message to USB serial (always)                  │
            └── send message over BLE (if phone connected)            │
                                                                      │
        BLE run loop also handles:                                    │
            phone connects    → record connection, stop advertising   │
            phone disconnects → restart advertising                   │
            │                                                         │
            └──────────────────────────────────────── loop forever ───┘
```

---

## Where to find each section in main.c

| Pseudocode section | Function in main.c |
|---|---|
| 1 — Sensor maths | `read_water_level_cm()` |
| 2 — Main loop | `sensor_poll()` — the BTstack timer callback |
| 3 — BLE send | `ble_send()`, `nordic_can_send()`, `nordic_spp_packet_handler()` |
| 4 — Big picture | `main()` — full function top to bottom |
