# LambdaSpeak 4 smoke test.  GPL-3.
#
# Standalone on purpose: no DECtalk, no sp0256, nothing from firmware/. It is
# the first thing to run on a half-built board, so it must build on a machine
# that has only the Pico SDK.
#
#   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build
#
cmake_minimum_required(VERSION 3.13)

if(NOT DEFINED PICO_BOARD)
  set(PICO_BOARD pimoroni_pga2350)   # an RP2350B: 48 GPIO, like the Core2350B
endif()

include(${CMAKE_CURRENT_LIST_DIR}/../../sp0256/pico_sdk_import.cmake)
project(ls4_smoke C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

add_executable(ls4_smoke smoke.c)
target_link_libraries(ls4_smoke pico_stdlib pico_unique_id hardware_pwm
    hardware_flash hardware_psram)

# The Core2350B's PSRAM is on GP47; asked for its ID at boot, for 'I'.
target_compile_definitions(ls4_smoke PRIVATE
    PICO_PSRAM_CS_PIN=47 PICO_AUTO_DETECT_PSRAM_SIZE=1)

# USB only. stdio on the UART would need GP30/GP31, which the MP3 and MIDI
# tests drive themselves -- see the pin list at the top of smoke.c.
pico_enable_stdio_usb(ls4_smoke 1)
pico_enable_stdio_uart(ls4_smoke 0)

pico_add_extra_outputs(ls4_smoke)
