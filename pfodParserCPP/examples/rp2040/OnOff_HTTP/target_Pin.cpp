/*
 * (c)2014-2026 Forward Computing and Control Pty. Ltd.
 * NSW Australia, www.forward.com.au
 * This code is not warranted to be fit for any purpose. You may only use it at your own risk.
 * This code may be freely used for both private and commercial use
 * Provided this copyright is maintained.
 */
/*
 * target_Pin.cpp -- the output the OnOff_Serial menu turns on and off,
 * for the Raspberry Pi Pico W / Pico 2 W with the Pico SDK.
 *
 * The default is the board's LED, which on the Pico W / Pico 2 W is on the CYW43 wifi /
 * Bluetooth chip (CYW43_WL_GPIO_LED_PIN, lit when high), set with cyw43_arch_gpio_put().
 * cyw43_arch_init() must have been called first, which main.cpp does (via
 * target_WiFi_connect()) before init_pfodMainMenu().
 * To use a GPIO instead, set PFOD_PIN and PFOD_PIN_ON_LEVEL, e.g. add
 *   target_compile_definitions(<target> PRIVATE PFOD_PIN=15 PFOD_PIN_ON_LEVEL=0)
 * to CMakeLists.txt , OR edit the defines below,
 * for an LED on GP15 that is lit when the pin is low.
 *
 * Compiled and linked against Pico SDK 2.3.0 (build.sh), not tested on hardware -- check against your SDK version.
 */
#include "target_Pin.h"
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "pico/cyw43_arch.h" // cyw43_arch_gpio_put(), CYW43_WL_GPIO_LED_PIN

#ifndef PFOD_PIN_ON_LEVEL
#define PFOD_PIN_ON_LEVEL 1 // the pin level for on, 1 = high, 0 = low
#endif

/**
 * PFOD_PIN set: initialise it as a GPIO, set its output level to off, then make it an output.
 * The level is set first so the pin does not glitch on.
 * PFOD_PIN not set: turn the CYW43 LED off.
 * The gpio_ / cyw43_arch_gpio_put() calls return nothing, there is no failure to report.
 */
void target_PinInit() {
#ifdef PFOD_PIN
  gpio_init(PFOD_PIN);
  target_PinWrite(false);
  gpio_set_dir(PFOD_PIN, GPIO_OUT);
#else
  target_PinWrite(false);
#endif
}

/**
 * Set the output to PFOD_PIN_ON_LEVEL for on, or the other level for off.
 * @param on true to turn the output on, false to turn it off
 */
void target_PinWrite(bool on) {
  bool level = on ? (PFOD_PIN_ON_LEVEL != 0) : (PFOD_PIN_ON_LEVEL == 0);
#ifdef PFOD_PIN
  gpio_put(PFOD_PIN, level);
#else
  cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, level);
#endif
}
