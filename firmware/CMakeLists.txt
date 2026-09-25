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
include(${DECTALKMINI_PATH}/platforms/pico/pico_extras_import.cmake)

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
    ${LS4}/src/audio_pwm.c
    ${LS4}/src/sp0256_speak.c
    ${LS4}/src/sp0256_rom.cpp
    ${LS4}/src/ls4_proto.c
    ${LS4}/src/cpc_bus.c
    ${LS4}/vendor/sp0256.c
    ${LS4}/vendor/sp0256_al2.cpp
)

pico_generate_pio_header(lambdaspeak4 ${LS4}/src/cpc_bus.pio)

target_include_directories(lambdaspeak4 PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
    ${LS4}/src
    ${LS4}/vendor
    ${DECTALKMINI_PATH}/include
)

# DECtalk keeps its own PWM output for now, on its own pin. Merging the three
# sources into one digital mixer is the next step; until then they sum the way
# LambdaSpeak 3 does, in the analogue domain.
set(DECTALK_PWM_GPIO 28 CACHE STRING "GPIO for DECtalk PWM audio")

# Exactly the definitions the proven DECtalkMini Pico targets use.
target_compile_definitions(lambdaspeak4 PRIVATE
    _REENTRANT=1 NOMME=1 LTSSIM=1 TTSSIM=1 ANSI=1 BLD_DECTALK_DLL=1
    ENGLISH=1 ENGLISH_US=1 ACCESS32=1 TYPING_MODE=1 ACNA=1
    DISABLE_AUDIO=1 SINGLE_THREADED=1 NO_FILESYSTEM=1 __unix__=1
    AUDIO_HALF_FREQ=1 HANG_FIXES=1
    SP0256_NO_STDIN_DEBUG=1
    DECTALK_PWM_GPIO=${DECTALK_PWM_GPIO}
    # cpc_bus fills pio0 with four state machines, so the audio PIO program has
    # to live on pio1 or setup panics for want of a free one.
    PICO_AUDIO_PWM_PIO=1
)

target_link_libraries(lambdaspeak4 PRIVATE
    pico_stdlib pico_multicore pico_util
    hardware_pio hardware_pwm hardware_dma hardware_clocks
    pico_audio_pwm
)

pico_enable_stdio_usb(lambdaspeak4 1)
pico_enable_stdio_uart(lambdaspeak4 0)
pico_add_extra_outputs(lambdaspeak4)
