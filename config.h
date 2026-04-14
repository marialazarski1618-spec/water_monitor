#pragma once

/* ============================================================================
 * config.h — User-configurable settings for the water level monitor
 * ========================================================================== */

/* ── Alert behaviour ───────────────────────────────────────────────────────── */

/* Send an alert when the water level drops this many centimetres from the
 * baseline reading taken at startup. */
#define ALERT_DROP_CM       4.0f

/* Re-check the sensor this often (milliseconds).  10 000 = 10 seconds. */
#define SAMPLE_INTERVAL_MS  10000

/* ── Hardware ──────────────────────────────────────────────────────────────────
 * Pressure sensor wiring
 * ----------------------
 * Sensor supply : 5 V   (VSYS pin on Pico, or external 5 V rail)
 * Sensor GND    : GND
 * Sensor output : 0.5 V (0 PSI) … 4.5 V (80 PSI)
 *
 * IMPORTANT — voltage divider required:
 *   The Pico ADC input is 3.3 V maximum.  The sensor can output up to 4.5 V,
 *   which would damage the pin.  Use a resistor divider on the signal wire:
 *
 *   Sensor OUT ──[R1 3.3 kΩ]──┬── GPIO 26 (ADC0)
 *                              │
 *                           [R2 7.5 kΩ]
 *                              │
 *                             GND
 *
 *   Scale factor = R2 / (R1 + R2) = 7.5 / 10.8 ≈ 0.694
 *   At 4.5 V sensor output → 4.5 × 0.694 = 3.12 V at ADC pin  ✓  (< 3.3 V)
 * ─────────────────────────────────────────────────────────────────────────── */
#define SENSOR_ADC_CHANNEL  0           /* ADC0 = GPIO 26                     */
#define DIVIDER_R1_KOHM     3.3f         /* top resistor   (kΩ)                */
#define DIVIDER_R2_KOHM     6.8f        /* bottom resistor (kΩ)               */
