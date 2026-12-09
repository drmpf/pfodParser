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
 * target_WiFi -- connect to a WiFi network as a station, for ESP32 with ESP-IDF, NOT Arduino.
 * The ESP-IDF equivalent of setupWiFi() in the pfodParser library's generated HTTP sketches
 * (e.g. examples/pfodWeb/LedOnOff_http): station mode, an optional static IP with the
 * gateway at .1 and subnet 255.255.255.0, and up to 30 seconds to connect.
 * Uses esp_netif, esp_event and esp_wifi, as the ESP-IDF wifi station example does.
 *
 * Compiled and linked against ESP-IDF v5.5.5 (build.sh), not tested on hardware.
 */

#include <stdint.h>

/**
 * Connect to the WiFi network and wait for an IP address.
 * Initialises NVS (which WiFi needs), the TCP/IP stack and the default event loop.
 * Call once.
 * @param ssid the network name
 * @param password the network password
 * @param staticIP the IP to use, as {a,b,c,d}, or NULL to have the router assign one;
 *                 with a static IP the gateway is a.b.c.1 and the subnet 255.255.255.0
 * @param ipStr set to the board's IP address as text (e.g. "10.1.1.100"), at least 16 chars
 * @return 0 (ESP_OK) once connected, otherwise the esp_err_t of the ESP-IDF call that failed
 *         (ESP_ERR_TIMEOUT if not connected within 30 seconds), see esp_err_to_name()
 */
int target_WiFi_connect(const char *ssid, const char *password, const uint8_t *staticIP, char *ipStr);

#endif // target_WiFi_h
