/**
 * water_monitor/main.c
 *
 * Water Level Alert System for Raspberry Pi Pico 2W (RP2350)
 * ===========================================================
 * Reads a G1/4 pressure transducer (0–80 PSI, 0.5–4.5 V output) through a
 * resistor voltage divider into ADC0 (GPIO 26) and converts the reading to
 * centimetres of water depth.
 *
 * Alerts are delivered two ways:
 *   1. USB serial (always) — visible in PuTTY or minicom when a cable is
 *      plugged in.
 *   2. Bluetooth Low Energy (BLE) using the Nordic UART Service (NUS) —
 *      visible in any BLE terminal app on a phone or tablet.
 *
 * How to connect with a phone
 * ---------------------------
 * Android: install "Serial Bluetooth Terminal" by Kai Morich (free).
 *   Open the app → Devices → scan → tap "WaterMonitor" → Connect.
 *   Enable notifications when prompted.
 *
 * iOS:     install "LightBlue" by Punch Through (free).
 *   Tap "WaterMonitor" in the scan list → tap the TX characteristic
 *   (UUID ends in ...0003) → tap "Listen for notifications".
 *
 * The Pico will send a depth reading every 10 seconds and a prominent alert
 * message when the water level drops 4 cm or more.
 */

#include <stdio.h>
#include <string.h>
#include <math.h>

#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"
#include "pico/btstack_cyw43.h"
#include "hardware/adc.h"
#include "btstack.h"
#include "ble/gatt-service/nordic_spp_service_server.h"

#include "./build/generated/water_monitor_gatt_header/water_monitor.h"   /* generates water_monitor.gatt */
#include "config.h"

/* ── Sensor / physics constants ──────────────────────────────────────────── */

#define ADC_VREF            3.3f
#define ADC_COUNTS          4096.0f

#define DIVIDER_RATIO \
    (DIVIDER_R2_KOHM / (DIVIDER_R1_KOHM + DIVIDER_R2_KOHM))

#define SENSOR_V_ZERO       0.5f
#define SENSOR_V_SPAN       4.0f
#define SENSOR_PSI_MAX      80.0f

#define PSI_TO_PA           6894.76f
#define WATER_DENSITY_KGM3  1000.0f
#define GRAVITY_MS2         9.81f

#define ADC_OVERSAMPLE      16

/* ── BLE state ────────────────────────────────────────────────────────────── */

static hci_con_handle_t  con_handle  = HCI_CON_HANDLE_INVALID;

/* Buffer holding the message queued for the next BLE send */
static char     ble_buf[160];
static uint16_t ble_buf_len;

static btstack_context_callback_registration_t send_request;

/* ── Application state ────────────────────────────────────────────────────── */

static float baseline_cm  = 0.0f;
static bool  alert_active = false;

/* ── BLE advertising data ─────────────────────────────────────────────────── */

/*
 * "WaterMonitor" = 12 characters.
 * Advertising packet layout (all within the 31-byte limit):
 *   [2, FLAGS, 0x06]                — LE General Discoverable, no BR/EDR
 *   [13, COMPLETE_LOCAL_NAME, ...]  — 1 byte type + 12 bytes name
 */
static const uint8_t adv_data[] = {
    0x02, BLUETOOTH_DATA_TYPE_FLAGS, 0x06,
    0x0D, BLUETOOTH_DATA_TYPE_COMPLETE_LOCAL_NAME,
        'W','a','t','e','r','M','o','n','i','t','o','r'
};

/* ── Sensor reading ───────────────────────────────────────────────────────── */

static float read_water_level_cm(void) {
    uint32_t sum = 0;
    uint16_t min_raw = 4095, max_raw = 0;
    for (int i = 0; i < ADC_OVERSAMPLE; i++) {
        uint16_t sample = adc_read();
        sum += sample;
        if (sample < min_raw) min_raw = sample;
        if (sample > max_raw) max_raw = sample;
        sleep_us(200);
    }
    float avg     = sum / (float)ADC_OVERSAMPLE;
    float adc_v   = avg * (ADC_VREF / ADC_COUNTS);
    float sensor_v = adc_v / DIVIDER_RATIO;

    printf("[debug] ADC: avg=%.1f  min=%u  max=%u  |  adc_v=%.3fV  sensor_v=%.3fV\n",
           avg, min_raw, max_raw, adc_v, sensor_v);

    /*
     * WARNING: If sensor_v < 0.5V, the sensor is probably not powered at 5V.
     * A properly powered 80 PSI sensor outputs 0.5V minimum (at 0 PSI).
     * If you see sensor_v around 0.3V, check that the red wire goes to VSYS
     * (5V from USB), not to 3V3.
     */
    if (sensor_v < SENSOR_V_ZERO) {
        printf("[debug] sensor_v=%.3fV is BELOW 0.5V zero-pressure baseline!\n"
               "        Check sensor 5V power (VSYS pin, not 3V3)\n", sensor_v);
    }

    /* Do NOT clamp — allow small negative readings so we can see the signal.
     * For a water bottle (~0.4 PSI on an 80 PSI sensor) the voltage change
     * is tiny: ~0.02V above the 0.5V baseline. Clamping hides this. */
    float psi     = (sensor_v - SENSOR_V_ZERO) / SENSOR_V_SPAN * SENSOR_PSI_MAX;
    float pa      = psi * PSI_TO_PA;
    float depth_cm = pa / (WATER_DENSITY_KGM3 * GRAVITY_MS2) * 100.0f;

    /* Show raw pressure even when it's tiny */
    printf("[debug] psi=%.4f  pa=%.1f  depth=%.2f cm\n", psi, pa, depth_cm);

    /* Clamp output to non-negative for display (but debug shows the truth) */
    if (depth_cm < 0.0f) depth_cm = 0.0f;

    return depth_cm;
}

/* ── BLE send ─────────────────────────────────────────────────────────────── */

/* Called by BTstack when there is buffer space to send a BLE notification */
static void nordic_can_send(void *context) {
    UNUSED(context);
    nordic_spp_service_server_send(con_handle, (uint8_t *)ble_buf, ble_buf_len);
}

/* Queue msg for BLE delivery; no-op if no phone is connected */
static void ble_send(const char *msg, uint16_t len) {
    if (con_handle == HCI_CON_HANDLE_INVALID) return;
    memcpy(ble_buf, msg, len);
    ble_buf_len = len;
    send_request.callback = &nordic_can_send;
    nordic_spp_service_server_request_can_send_now(&send_request, con_handle);
}

/* ── Sensor poll (BTstack timer callback, fires every SAMPLE_INTERVAL_MS) ── */

static btstack_timer_source_t sensor_timer;

static void sensor_poll(btstack_timer_source_t *ts) {
    float current_cm = read_water_level_cm();
    float drop_cm    = baseline_cm - current_cm;

    /* Build the BLE message — start with the live reading */
    char     msg[160];
    uint16_t len = (uint16_t)snprintf(msg, sizeof(msg),
        "depth=%.2f cm  drop=%.2f cm\n", current_cm, drop_cm);

    printf("[sensor] depth = %.2f cm  |  drop from baseline = %.2f cm\n",
           current_cm, drop_cm);

    /* Append alert text to the same BLE message when the level is low */
    if (drop_cm >= ALERT_DROP_CM && !alert_active) {
        printf("[alert] %.1f cm drop detected\n", drop_cm);
        len += (uint16_t)snprintf(msg + len, sizeof(msg) - len,
            "*** WATER LEVEL ALERT: dropped %.1f cm ***\n"
            "Please conserve water until the level recovers.\n",
            drop_cm);
        alert_active = true;
    }

    /* Re-arm when level recovers */
    if (drop_cm < 1.0f && alert_active) {
        printf("[alert] level recovered — resetting baseline to %.2f cm\n",
               current_cm);
        len += (uint16_t)snprintf(msg + len, sizeof(msg) - len,
            "Level recovered. New baseline: %.2f cm\n", current_cm);
        baseline_cm  = current_cm;
        alert_active = false;
    }

    ble_send(msg, len);

    /* Re-schedule */
    btstack_run_loop_set_timer(ts, SAMPLE_INTERVAL_MS);
    btstack_run_loop_add_timer(ts);
}

/* ── NUS service packet handler ───────────────────────────────────────────── */

static void nordic_spp_packet_handler(uint8_t packet_type, uint16_t channel,
                                       uint8_t *packet, uint16_t size) {
    UNUSED(channel);
    UNUSED(size);

    if (packet_type != HCI_EVENT_PACKET) return;
    if (hci_event_packet_get_type(packet) != HCI_EVENT_GATTSERVICE_META) return;

    switch (hci_event_gattservice_meta_get_subevent_code(packet)) {
        case GATTSERVICE_SUBEVENT_SPP_SERVICE_CONNECTED:
            con_handle = gattservice_subevent_spp_service_connected_get_con_handle(packet);
            printf("[BLE] phone connected (handle 0x%04x)\n", con_handle);
            break;
        case GATTSERVICE_SUBEVENT_SPP_SERVICE_DISCONNECTED:
            printf("[BLE] phone disconnected — re-advertising\n");
            con_handle = HCI_CON_HANDLE_INVALID;
            gap_advertisements_enable(1);
            break;
        default:
            break;
    }
}

/* ── HCI packet handler (BLE state changes) ──────────────────────────────── */

static btstack_packet_callback_registration_t hci_event_cb;

static void hci_packet_handler(uint8_t packet_type, uint16_t channel,
                                 uint8_t *packet, uint16_t size) {
    UNUSED(channel);
    UNUSED(size);

    if (packet_type != HCI_EVENT_PACKET) return;
    if (hci_event_packet_get_type(packet) != BTSTACK_EVENT_STATE) return;

    if (btstack_event_state_get_state(packet) == HCI_STATE_WORKING) {
        printf("[BLE] advertising as \"WaterMonitor\"\n");
        gap_advertisements_set_params(0x0030, 0x0030, 0, 0, NULL, 0x07, 0x00);
        gap_advertisements_set_data(sizeof(adv_data), (uint8_t *)adv_data);
        gap_advertisements_enable(1);
    }
}

/* ── main ─────────────────────────────────────────────────────────────────── */

int main(void) {
    stdio_init_all();
    sleep_ms(2000);   /* give USB serial time to enumerate */
    printf("=== Water Level Monitor ===\n");

    /* ADC */
    adc_init();
    adc_gpio_init(26);
    adc_select_input(SENSOR_ADC_CHANNEL);

    /* Baseline reading (taken before BLE starts — sensor is passive hardware) */
    sleep_ms(1000);
    baseline_cm = read_water_level_cm();
    printf("[sensor] baseline depth = %.2f cm\n", baseline_cm);

    /* CYW43 init (required for BLE radio on Pico 2W) */
    if (cyw43_arch_init()) {
        printf("[BLE] CYW43 init failed\n");
        return 1;
    }

    /* BTstack init — wires run loop to the CYW43 async context */
    btstack_cyw43_init(cyw43_arch_async_context());

    /* BLE stack layers */
    l2cap_init();
    sm_init();
    att_server_init(profile_data, NULL, NULL);

    /* Nordic UART Service — handles CCCD writes and send flow control */
    nordic_spp_service_server_init(&nordic_spp_packet_handler);

    /* Register for BLE state events (advertising start) */
    hci_event_cb.callback = &hci_packet_handler;
    hci_add_event_handler(&hci_event_cb);

    /* Schedule first sensor poll */
    sensor_timer.process = &sensor_poll;
    btstack_run_loop_set_timer(&sensor_timer, SAMPLE_INTERVAL_MS);
    btstack_run_loop_add_timer(&sensor_timer);

    /* Power on BLE radio and run forever */
    hci_power_control(HCI_POWER_ON);
    btstack_run_loop_execute();   /* does not return */

    return 0;
}
