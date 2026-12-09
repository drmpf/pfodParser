/*
 * (c)2014-2026 Forward Computing and Control Pty. Ltd.
 * NSW Australia, www.forward.com.au
 * This code is not warranted to be fit for any purpose. You may only use it at your own risk.
 * This code may be freely used for both private and commercial use
 * Provided this copyright is maintained.
 */
/*
 * target_WiFi.cpp -- see target_WiFi.h.
 */
#include <string.h>
#include "target_WiFi.h"
#include "pico/cyw43_arch.h"
#include "lwip/netif.h"
#include "lwip/dhcp.h"
#include "lwip/ip4_addr.h"

static const uint32_t CONNECT_TIMEOUT_MS = 30000; // as setupWiFi()'s 60 x 500 ms

/**
 * Connect to WiFi. See target_WiFi.h.
 * With a static IP, DHCP is stopped and the address set once the link is up.
 */
int target_WiFi_connect(const char *ssid, const char *password, const uint8_t *staticIP, char *ipStr) {
  int err = cyw43_arch_init();
  if (err) {
    return err;
  }
  cyw43_arch_enable_sta_mode();
  struct netif *netif = &cyw43_state.netif[CYW43_ITF_STA];

  err = cyw43_arch_wifi_connect_timeout_ms(ssid, password, CYW43_AUTH_WPA2_AES_PSK, CONNECT_TIMEOUT_MS);
  if (err) {
    return err;
  }
  if (staticIP) {
    dhcp_stop(netif);
    ip4_addr_t ip, gw, mask;
    IP4_ADDR(&ip, staticIP[0], staticIP[1], staticIP[2], staticIP[3]);
    IP4_ADDR(&gw, staticIP[0], staticIP[1], staticIP[2], 1); // set gateway to ... 1
    IP4_ADDR(&mask, 255, 255, 255, 0);
    netif_set_addr(netif, &ip, &mask, &gw);
  }
  strncpy(ipStr, ip4addr_ntoa(netif_ip4_addr(netif)), 16);
  ipStr[15] = '\0';
  return 0;
}
