#ifndef BTSTACK_CONFIG_H
#define BTSTACK_CONFIG_H

// Note: ENABLE_BLE is already injected by the pico_btstack_ble CMake library.
// Only add defines that the SDK does not provide.

#define ENABLE_LE_PERIPHERAL

// Logging
#define ENABLE_LOG_ERROR
#define ENABLE_PRINTF_HEXDUMP

// Memory: use a fixed-size ATT database buffer (no malloc needed)
#define MAX_ATT_DB_SIZE             512

// Buffer and connection limits (single peripheral connection)
#define HCI_OUTGOING_PRE_BUFFER_SIZE 4
#define HCI_ACL_PAYLOAD_SIZE        (255 + 4)
#define HCI_ACL_CHUNK_SIZE_ALIGNMENT 4
#define MAX_NR_HCI_CONNECTIONS      1
#define MAX_NR_L2CAP_CHANNELS       1
#define MAX_NR_L2CAP_SERVICES       1
#define MAX_NR_SM_LOOKUP_ENTRIES    3
#define MAX_NR_WHITELIST_ENTRIES    1
#define MAX_NR_LE_DEVICE_DB_ENTRIES 4
#define NVM_NUM_DEVICE_DB_ENTRIES   4
#define MAX_NR_GATT_CLIENTS         1

#endif
