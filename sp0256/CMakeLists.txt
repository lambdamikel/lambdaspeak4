cmake_minimum_required(VERSION 3.13)

# PGA2350 is the intended module (RP2350B, 48 GPIO). A plain Pico 2 or Pico
# also builds -- stage 1 needs one PWM pin and USB, nothing more.
if(NOT DEFINED PICO_BOARD)
  set(PICO_BOARD pimoroni_pga2350)
endif()

include(pico_sdk_import.cmake)
project(sp0256_pico C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 11)
pico_sdk_init()

add_executable(sp0256_pico
    src/main.c
    src/ls4_proto.c
    src/cpc_bus.c
    src/audio_mix.c
    src/sp0256_speak.c
    src/sp0256_rom.cpp
    vendor/sp0256.c
    vendor/sp0256_al2.cpp
)

pico_generate_pio_header(sp0256_pico ${CMAKE_CURRENT_LIST_DIR}/src/cpc_bus.pio)

target_include_directories(sp0256_pico PRIVATE src vendor)
target_link_libraries(sp0256_pico pico_stdlib hardware_pwm hardware_dma hardware_clocks hardware_pio)

# Console on USB CDC; UART pins stay free for the CPC side later.
pico_enable_stdio_usb(sp0256_pico 1)
pico_enable_stdio_uart(sp0256_pico 0)

target_compile_definitions(sp0256_pico PRIVATE SP0256_NO_STDIN_DEBUG=1)
target_compile_options(sp0256_pico PRIVATE -fstack-usage)

pico_add_extra_outputs(sp0256_pico)
