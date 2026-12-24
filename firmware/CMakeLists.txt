# LambdaSpeak 4 firmware: SP0256 + CPC bus + Amdrum + DECtalk.  GPL-3.
#
# DECtalk is NOT vendored here. The core carries proprietary notices from DEC,
# Fonix and Force, so point this at your own DECtalkMini checkout:
#
#   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
#         -DDECTALKMINI_PATH=/path/to/DECtalkMini
#
cmake_minimum_required(VERSION 3.13)

if(NOT DEFINED PICO_BOARD)
  set(PICO_BOARD pimoroni_pga2350)
endif()

set(DECTALKMINI_PATH "" CACHE PATH "Path to a DECtalkMini checkout")
if(NOT DECTALKMINI_PATH OR NOT EXISTS "${DECTALKMINI_PATH}/src")
  message(FATAL_ERROR
    "DECTALKMINI_PATH must point at a DECtalkMini checkout (containing src/ and include/).\n"
    "DECtalk is not vendored in this repository -- see the README.")
endif()

include(${CMAKE_CURRENT_LIST_DIR}/../sp0256/pico_sdk_import.cmake)

project(lambdaspeak4 C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
pico_sdk_init()

set(LS4 ${CMAKE_CURRENT_LIST_DIR}/../sp0256)

file(GLOB DECTALK_SOURCES CONFIGURE_DEPENDS "${DECTALKMINI_PATH}/src/*.c")
list(REMOVE_ITEM DECTALK_SOURCES "${DECTALKMINI_PATH}/src/main.c")

add_executable(lambdaspeak4
    ${DECTALK_SOURCES}
    main.c
    dectalk_speak.c
    greet.c
    flashdisc.c
    ls4_rtc_ds3231.c
    drum_store.c
    drum_kit.c
    rom_hw.c
    hangrec.c
    serial_hw.c
    led_hw.c
    ${LS4}/src/audio_mix.c
    ${LS4}/src/psg.c
    ${LS4}/src/playcity.c
    ${LS4}/src/opl3.c
    ${LS4}/src/opl_dev.c
    ${LS4}/src/opl_demo.c
    ${LS4}/src/upd765.c
    ${LS4}/src/dsk.c
    ${LS4}/src/fdc.c
    ${LS4}/src/sp0256_speak.c
    ${LS4}/src/sp0256_rom.cpp
    ${LS4}/src/ls4_proto.c
    ${LS4}/src/allophone_map.c
    ${LS4}/src/lambdadrum.c
    ${LS4}/src/nrl.c
    ${LS4}/src/ls4_rtc.c
    ${LS4}/src/ls4_serial.c
    ${LS4}/src/rom_emu.c
    ${LS4}/src/ls4_serial_mode.c
    ${LS4}/src/ls4_leds.c
    ${LS4}/src/cpc_bus.c
    ${LS4}/vendor/sp0256.c
    ${LS4}/vendor/sp0256_al2.cpp
)

# The FM code runs from SRAM, and DECtalk needs what SRAM is left for its heap.
# -O3 unrolls eight waveforms' loops in every operator, for twice the size.
set_source_files_properties(${LS4}/src/opl3.c PROPERTIES COMPILE_OPTIONS "-O2")

pico_generate_pio_header(lambdaspeak4 ${LS4}/src/cpc_bus.pio)
pico_generate_pio_header(lambdaspeak4 ${LS4}/src/rom_emu.pio)

# Bench switch for the ROM responder: answers from the CPU instead of the
# DMA chain. Obviously correct, but too slow for a live CPC, which it hangs:
# bench use only. Pass -DROM_HW_CPU_LOOP=ON -- never via
# CMAKE_C_FLAGS, which would replace the SDK's own flags rather than add to
# them, and the first thing to go is -mcpu=cortex-m33.
option(ROM_HW_CPU_LOOP "Answer ROM reads from the CPU, for bring-up" OFF)
if(ROM_HW_CPU_LOOP)
    target_compile_definitions(lambdaspeak4 PRIVATE ROM_HW_CPU_LOOP=1)
endif()

# Leaves the ROM emulation out entirely -- no rom_hw_init, no ld_rom_init,
# no poll. For bisecting: if a CPC behaves differently with this on, the
# fault is in the ROM half and not in cpc_bus or the analog side.
option(NO_ROM_EMU "Leave the ROM emulation out, for bisecting" OFF)
if(NO_ROM_EMU)
    target_compile_definitions(lambdaspeak4 PRIVATE NO_ROM_EMU=1)
endif()

# The build for a CPC 664 or 6128. Both have a uPD765 of their own at
# &FB7E/&FB7F, so the card must never answer those reads: both would drive
# D0-D7 on the same cycle. Not a setting -- the 464 build remembers GO in
# flash and starts with it on -- but compiled in, so nothing can turn it on.
# The flash disc library is off too; its slots are left as they are, for when
# the card goes back into a 464. Build it in its own directory:
#   cmake -S . -B build-6128 -G Ninja -DCMAKE_BUILD_TYPE=Release \
#         -DDECTALKMINI_PATH=... -DCPC_664_6128=ON
option(CPC_664_6128 "Build for a CPC 664/6128: their own disc controller answers" OFF)
if(CPC_664_6128)
    target_compile_definitions(lambdaspeak4 PRIVATE LS4_CPC_664_6128=1)
endif()

target_include_directories(lambdaspeak4 PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
    ${LS4}/src
    ${LS4}/vendor
    ${DECTALKMINI_PATH}/include
)

# PSRAM, for the disc image. The CS pin is NAMED rather than auto-detected
# on purpose: the SDK's CS auto-detection walks GP0, GP8, GP19 and GP47 in
# turn, and on this board GP0 is D0 and GP8 is A0 -- probing them would put
# QSPI traffic on the CPC's data and address buses. GP47 is the only one a
# Core2350B module uses and the only one safe to touch, so say so and let
# psram_detect_size() ask that pin alone.
target_compile_definitions(lambdaspeak4 PRIVATE
    PICO_PSRAM_CS_PIN=47
    PICO_AUTO_DETECT_PSRAM_SIZE=1
)

# Exactly the definitions the proven DECtalkMini Pico targets use.
target_compile_definitions(lambdaspeak4 PRIVATE
    _REENTRANT=1 NOMME=1 LTSSIM=1 TTSSIM=1 ANSI=1 BLD_DECTALK_DLL=1
    ENGLISH=1 ENGLISH_US=1 ACCESS32=1 TYPING_MODE=1 ACNA=1
    DISABLE_AUDIO=1 SINGLE_THREADED=1 NO_FILESYSTEM=1 __unix__=1
    AUDIO_HALF_FREQ=1 HANG_FIXES=1
    SP0256_NO_STDIN_DEBUG=1
)

target_link_libraries(lambdaspeak4 PRIVATE
    pico_stdlib pico_multicore pico_util
    hardware_pio hardware_pwm hardware_dma hardware_clocks
    hardware_flash hardware_sync hardware_psram
    hardware_uart          # serial mode, and so the MP3 module and MIDI
)

pico_enable_stdio_usb(lambdaspeak4 1)
pico_enable_stdio_uart(lambdaspeak4 0)
pico_add_extra_outputs(lambdaspeak4)
