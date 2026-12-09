/*
 * (c)2014-2026 Forward Computing and Control Pty. Ltd.
 * NSW Australia, www.forward.com.au
 * This code is not warranted to be fit for any purpose. You may only use it at your own risk.
 * This code may be freely used for both private and commercial use
 * Provided this copyright is maintained.
 */
#ifndef target_WiFi_h
#define target_WiFi_h
/*
 * target_WiFi -- connect to a WiFi network as a station, for the Raspberry Pi Pico W /
 * Pico 2 W with the Pico SDK, NOT Arduino.
 * The Pico SDK equivalent of setupWiFi() in the pfodParser library's generated HTTP sketches
 * (e.g. examples/pfodWeb/LedOnOff_http): station mode, an optional static IP with the
 * gateway at .1 and subnet 255.255.255.0, and up to 30 seconds to connect.
 * Uses cyw43_arch in poll mode with lwIP (pico_cyw43_arch_lwip_poll), as the pico-examples
 * Pico W wifi examples do.
 *
 * Compiled and linked against Pico SDK 2.3.0 (build.sh), not tested on hardware.
 */

#include <stdint.h>

/**
 * Start the CYW43 (cyw43_arch_init()), connect to the WiFi network (WPA2) and wait for
 * an IP address. Call once.
 * @param ssid the network name
 * @param password the network password
 * @param staticIP the IP to use, as {a,b,c,d}, or NULL to have the router assign one (DHCP);
 *                 with a static IP the gateway is a.b.c.1 and the subnet 255.255.255.0
 * @param ipStr set to the board's IP address as text (e.g. "10.1.1.100"), at least 16 chars
 * @return 0 once connected, otherwise the cyw43_arch_init() or
 *         cyw43_arch_wifi_connect_timeout_ms() error (PICO_ERROR_TIMEOUT if not
 *         connected within 30 seconds)
 */
int target_WiFi_connect(const char *ssid, const char *password, const uint8_t *staticIP, char *ipStr);

#endif // target_WiFi_h
