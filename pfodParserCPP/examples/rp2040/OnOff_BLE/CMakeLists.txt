# (c)2014-2026 Forward Computing and Control Pty. Ltd.
# NSW Australia, www.forward.com.au
# This code is not warranted to be fit for any purpose. You may only use it at your own risk.
# This code may be freely used for both private and commercial use
# Provided this copyright is maintained.
#
# Pico SDK project for the OnOff_BLE example, Pico W / Pico 2 W (BLE).
# Builds the files in this directory plus pfodParserCPP's src/ and src/dwgs/.
# The Pico SDK location comes from PICO_SDK_PATH (cmake -D or environment variable).
# e.g. for the Pico
#   cmake -S . -B build -G Ninja -DPICO_SDK_PATH=/path/to/pico-sdk -DPICO_BOARD=pico_w
#   cmake --build build
# Use -DPICO_BOARD=pico2_w for the Pico 2 W (RP2350).
# Set PFOD_PARSER_CPP_DIR if pfodParserCPP is not three directories up from here.

cmake_minimum_required(VERSION 3.13)

if(NOT DEFINED PICO_SDK_PATH)
  if(DEFINED ENV{PICO_SDK_PATH})
    set(PICO_SDK_PATH $ENV{PICO_SDK_PATH})
  else()
    message(FATAL_ERROR "Set PICO_SDK_PATH to your pico-sdk directory")
  endif()
endif()
include(${PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(OnOff_BLE C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 11)

pico_sdk_init()

if(NOT DEFINED PFOD_PARSER_CPP_DIR)
  set(PFOD_PARSER_CPP_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../..)
endif()
set(PFOD_SRC ${PFOD_PARSER_CPP_DIR}/src)

file(GLOB app_sources ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.c)
file(GLOB pfod_sources ${PFOD_SRC}/*.cpp ${PFOD_SRC}/*.c ${PFOD_SRC}/dwgs/*.cpp)

add_executable(OnOff_BLE ${app_sources} ${pfod_sources})
# this directory first, so the generated files' #include <pfodParser.h> finds the adapter here
target_include_directories(OnOff_BLE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${PFOD_SRC})
# warnings for this example and pfodParserCPP only, not for the Pico SDK sources
set_source_files_properties(${app_sources} ${pfod_sources} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra")
# BTstack BLE on the CYW43, polled from the main loop (cyw43_arch_poll()), as BTstack's
# nordic_spp_le_counter example with the pico_cyw43_arch_poll architecture
target_link_libraries(OnOff_BLE pico_stdlib hardware_gpio hardware_timer
  pico_cyw43_arch_poll pico_btstack_ble pico_btstack_cyw43)
# pico_cyw43_arch_poll leaves CYW43_LWIP to the application, BLE only so no lwIP
target_compile_definitions(OnOff_BLE PRIVATE CYW43_LWIP=0)
# btstack_config.h is in this directory
# the GATT database, OnOff_BLE.gatt (the example's .gatt), compiled to OnOff_BLE.h
pico_btstack_make_gatt_header(OnOff_BLE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/OnOff_BLE.gatt)

# no Pico SDK stdio, the pfod connection is BLE
pico_enable_stdio_uart(OnOff_BLE 0)
pico_enable_stdio_usb(OnOff_BLE 0)

# .elf plus .bin, .hex, .map, .dis and (if picotool is available) .uf2
pico_add_extra_outputs(OnOff_BLE)
