# The whole bot: one Pico 2 W. Core 0 runs Wi-Fi, the alarm, the OLED, eyes and buzzer (comms/);
# core 1 runs motion control (control/).
cmake_minimum_required(VERSION 3.13)
set(PICO_BOARD pico2_w)
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)
project(alarmbot C CXX ASM)
pico_sdk_init()

set(CLOUD http CACHE STRING "cloud backend: http or serial")
set(CLOUD_SRC cloud_${CLOUD}.c)

add_executable(alarmbot
    main.c app.c cmd.c sched.c tz.c store.c view.c eyes.c logq.c ui.c motion.c ${CLOUD_SRC}
    ../control/ctl.c ../control/fsm.c ../control/lift.c ../control/hw.c
    ../common/protocol.c ../common/link.c ../common/bus.c)
target_include_directories(alarmbot PRIVATE ${CMAKE_CURRENT_LIST_DIR} ../control ../common)
option(LOG_IMU "print accelerometer values over USB" OFF)
if(LOG_IMU)
    target_compile_definitions(alarmbot PRIVATE LOG_IMU)
endif()
option(WOKWI "build for the Wokwi simulator (config_wokwi.h)" OFF)
if(WOKWI)
    # full brightness so the simulator's LED panels are visible
    target_compile_definitions(alarmbot PRIVATE WOKWI EYES_LEVEL=255)
endif()
target_link_libraries(alarmbot pico_stdlib pico_multicore pico_flash
    hardware_gpio hardware_pio hardware_i2c hardware_pwm hardware_clocks hardware_adc hardware_flash hardware_watchdog
    pico_lwip_sntp pico_cyw43_arch_lwip_threadsafe_background m)
pico_generate_pio_header(alarmbot ${CMAKE_CURRENT_LIST_DIR}/ws2812.pio)
if(WOKWI)
    # Wokwi's USB serial stalled the simulation once input arrived; its UART console does not.
    pico_enable_stdio_usb(alarmbot 0)
    pico_enable_stdio_uart(alarmbot 1)
else()
    pico_enable_stdio_usb(alarmbot 1)
    pico_enable_stdio_uart(alarmbot 0)
endif()
pico_add_extra_outputs(alarmbot)
