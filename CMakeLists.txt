cmake_minimum_required(VERSION 3.13)

include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(water_monitor C CXX ASM)
set(CMAKE_C_STANDARD   11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

add_executable(water_monitor main.c)

# Project root: picks up btstack_config.h and config.h
target_include_directories(water_monitor PRIVATE ${CMAKE_CURRENT_LIST_DIR})

# Generate water_monitor.h from water_monitor.gatt.
# The generated header is placed in the build directory and its location is
# added to the include path automatically by this function.
pico_btstack_make_gatt_header(water_monitor PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/water_monitor.gatt"
)

target_link_libraries(water_monitor
    pico_stdlib                 # stdio, sleep, etc.
    hardware_adc                # ADC for pressure sensor
    pico_btstack_ble            # BLE stack (ATT, SM, GATT server, NUS service)
    pico_btstack_cyw43          # Pico W HCI transport + TLV flash storage
    pico_cyw43_arch_none        # CYW43 driver (BLE only, no Wi-Fi / lwIP)
)

# Send printf() output to USB serial (visible in minicom / PuTTY)
pico_enable_stdio_usb(water_monitor  1)
pico_enable_stdio_uart(water_monitor 0)

# Generate .uf2 (drag-and-drop flash), .hex, .bin, .map
pico_add_extra_outputs(water_monitor)
