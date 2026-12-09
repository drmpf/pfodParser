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
#include <stdio.h>
#include "target_WiFi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "nvs_flash.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_wifi.h"

static const TickType_t CONNECT_TIMEOUT = pdMS_TO_TICKS(30000); // as setupWiFi()'s 60 x 500 ms
static const EventBits_t GOT_IP_BIT = BIT0;
static EventGroupHandle_t wifiEvents = NULL;

/**
 * WiFi / IP event handler (default event loop task): connects once the station has
 * started, reconnects after a disconnect, and signals when an IP address is assigned.
 * @param arg unused
 * @param eventBase WIFI_EVENT or IP_EVENT
 * @param eventId the event
 * @param eventData the event data, unused
 */
static void wifiEventHandler(void *arg, esp_event_base_t eventBase, int32_t eventId, void *eventData) {
  (void)arg;
  (void)eventData;
  if ((eventBase == WIFI_EVENT) && (eventId == WIFI_EVENT_STA_START)) {
    esp_wifi_connect();
  } else if ((eventBase == WIFI_EVENT) && (eventId == WIFI_EVENT_STA_DISCONNECTED)) {
    xEventGroupClearBits(wifiEvents, GOT_IP_BIT);
    esp_wifi_connect(); // keep trying, as the Arduino WiFi library does
  } else if ((eventBase == IP_EVENT) && (eventId == IP_EVENT_STA_GOT_IP)) {
    xEventGroupSetBits(wifiEvents, GOT_IP_BIT);
  }
}

/**
 * Connect to WiFi. See target_WiFi.h.
 */
int target_WiFi_connect(const char *ssid, const char *password, const uint8_t *staticIP, char *ipStr) {
  esp_err_t err = nvs_flash_init();
  if ((err == ESP_ERR_NVS_NO_FREE_PAGES) || (err == ESP_ERR_NVS_NEW_VERSION_FOUND)) {
    err = nvs_flash_erase(); // the NVS partition needs to be erased, as in the ESP-IDF examples
    if (err != ESP_OK) return err;
    err = nvs_flash_init();
  }
  if (err != ESP_OK) return err;

  wifiEvents = xEventGroupCreate();
  if (wifiEvents == NULL) return ESP_ERR_NO_MEM;
  err = esp_netif_init();
  if (err != ESP_OK) return err;
  err = esp_event_loop_create_default();
  if (err != ESP_OK) return err;
  esp_netif_t *netif = esp_netif_create_default_wifi_sta();
  if (netif == NULL) return ESP_FAIL;

  if (staticIP) {
    err = esp_netif_dhcpc_stop(netif);
    if (err != ESP_OK) return err;
    esp_netif_ip_info_t ipInfo;
    memset(&ipInfo, 0, sizeof(ipInfo));
    esp_netif_set_ip4_addr(&ipInfo.ip, staticIP[0], staticIP[1], staticIP[2], staticIP[3]);
    esp_netif_set_ip4_addr(&ipInfo.gw, staticIP[0], staticIP[1], staticIP[2], 1); // set gateway to ... 1
    esp_netif_set_ip4_addr(&ipInfo.netmask, 255, 255, 255, 0);
    err = esp_netif_set_ip_info(netif, &ipInfo); // also posts IP_EVENT_STA_GOT_IP once connected
    if (err != ESP_OK) return err;
  }

  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  err = esp_wifi_init(&cfg);
  if (err != ESP_OK) return err;
  err = esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifiEventHandler, NULL);
  if (err != ESP_OK) return err;
  err = esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifiEventHandler, NULL);
  if (err != ESP_OK) return err;

  wifi_config_t wifiConfig;
  memset(&wifiConfig, 0, sizeof(wifiConfig));
  strncpy((char *)wifiConfig.sta.ssid, ssid, sizeof(wifiConfig.sta.ssid));
  strncpy((char *)wifiConfig.sta.password, password, sizeof(wifiConfig.sta.password));
  err = esp_wifi_set_mode(WIFI_MODE_STA);
  if (err != ESP_OK) return err;
  err = esp_wifi_set_config(WIFI_IF_STA, &wifiConfig);
  if (err != ESP_OK) return err;
  err = esp_wifi_start(); // WIFI_EVENT_STA_START then connects
  if (err != ESP_OK) return err;

  EventBits_t bits = xEventGroupWaitBits(wifiEvents, GOT_IP_BIT, pdFALSE, pdTRUE, CONNECT_TIMEOUT);
  if ((bits & GOT_IP_BIT) == 0) {
    return ESP_ERR_TIMEOUT;
  }
  esp_netif_ip_info_t ipInfo;
  err = esp_netif_get_ip_info(netif, &ipInfo);
  if (err != ESP_OK) return err;
  snprintf(ipStr, 16, IPSTR, IP2STR(&ipInfo.ip));
  return ESP_OK;
}
