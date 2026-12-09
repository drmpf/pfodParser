/*
 * (c)2014-2026 Forward Computing and Control Pty. Ltd.
 * NSW Australia, www.forward.com.au
 * This code is not warranted to be fit for any purpose. You may only use it at your own risk.
 * This code may be freely used for both private and commercial use
 * Provided this copyright is maintained.
 */
/*
 * target_BLE.c -- the BLE peripheral with the Nordic UART Service, see target_BLE.h.
 *
 * This is the Arduino ESP32 core's BLE/examples/UART/UART.ino (based on Neil Kolban's
 * example for IDF) ported to ESP-IDF's Bluedroid GATT server C API, which the Arduino
 * BLE library itself wraps. UART.ino's design, in the same order:
 *   1. Create a BLE Server          -- esp_ble_gatts_app_register(), gatts_event_handler()
 *   2. Create a BLE Service         -- the NUS service 6E400001-B5A3-F393-E0A9-E50E24DCCA9E,
 *                                      created from nus_gatt_db[] by esp_ble_gatts_create_attr_tab()
 *   3. Create the BLE Characteristics on the Service
 *                                   -- TX 6E400003-... NOTIFY, RX 6E400002-... WRITE
 *   4. Create a BLE Descriptor on the TX characteristic -- the 2902 (CCCD) descriptor
 *   5. Start the service            -- esp_ble_gatts_start_service()
 *   6. Start advertising            -- esp_ble_gap_start_advertising(), and again after a
 *                                      disconnect, as UART.ino's loop() does
 * MyServerCallbacks onConnect / onDisconnect are ESP_GATTS_CONNECT_EVT / ESP_GATTS_DISCONNECT_EVT,
 * and MyCallbacks onWrite is ESP_GATTS_WRITE_EVT on the RX characteristic, which passes the
 * data to the rx handler instead of printing it. UART.ino's periodic notify is replaced by
 * target_BLE_send(). The advertising data is built as pfodParser's examples/pfodWeb/LedOnOff_ble
 * gets from the Arduino ESP32 core's BLEAdvertising::start(): flags and the NUS service UUID,
 * then the device name if it fits (8 characters or less), otherwise the name is put in the
 * scan response instead.
 * The local ATT MTU is set to 247, so a whole pfod message usually fits in one notification.
 */
#include <string.h>
#include "target_BLE.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_gap_ble_api.h"
#include "esp_gatts_api.h"
#include "esp_gatt_common_api.h"

#define NUS_APP_ID      0     // the GATT server app id
#define NUS_LOCAL_MTU   247   // the ATT MTU asked for, 244 bytes per notification

// the attribute table indexes
enum {
  NUS_IDX_SVC,
  NUS_IDX_TX_CHAR,
  NUS_IDX_TX_VAL,
  NUS_IDX_TX_CCCD,
  NUS_IDX_RX_CHAR,
  NUS_IDX_RX_VAL,
  NUS_IDX_NB,
};

// the NUS UUIDs, least significant byte first
static const uint8_t nus_service_uuid[16] = { // 6E400001-B5A3-F393-E0A9-E50E24DCCA9E  UART service UUID
  0x9E, 0xCA, 0xDC, 0x24, 0x0E, 0xE5, 0xA9, 0xE0, 0x93, 0xF3, 0xA3, 0xB5, 0x01, 0x00, 0x40, 0x6E
};
static const uint8_t nus_rx_uuid[16] = { // 6E400002-B5A3-F393-E0A9-E50E24DCCA9E  CHARACTERISTIC_UUID_RX
  0x9E, 0xCA, 0xDC, 0x24, 0x0E, 0xE5, 0xA9, 0xE0, 0x93, 0xF3, 0xA3, 0xB5, 0x02, 0x00, 0x40, 0x6E
};
static const uint8_t nus_tx_uuid[16] = { // 6E400003-B5A3-F393-E0A9-E50E24DCCA9E  CHARACTERISTIC_UUID_TX
  0x9E, 0xCA, 0xDC, 0x24, 0x0E, 0xE5, 0xA9, 0xE0, 0x93, 0xF3, 0xA3, 0xB5, 0x03, 0x00, 0x40, 0x6E
};

static const uint16_t primary_service_uuid = ESP_GATT_UUID_PRI_SERVICE;
static const uint16_t character_declaration_uuid = ESP_GATT_UUID_CHAR_DECLARE;
static const uint16_t character_client_config_uuid = ESP_GATT_UUID_CHAR_CLIENT_CONFIG; // 2902
static const uint8_t char_prop_notify = ESP_GATT_CHAR_PROP_BIT_NOTIFY;
static const uint8_t char_prop_write = ESP_GATT_CHAR_PROP_BIT_WRITE | ESP_GATT_CHAR_PROP_BIT_WRITE_NR;
static uint8_t tx_cccd_value[2] = {0x00, 0x00};
static uint8_t tx_value[1] = {0};
static uint8_t rx_value[1] = {0};

// the NUS service attribute table, the stack sends the write / read responses (ESP_GATT_AUTO_RSP)
static const esp_gatts_attr_db_t nus_gatt_db[NUS_IDX_NB] = {
  // the service declaration
  [NUS_IDX_SVC] = {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&primary_service_uuid, ESP_GATT_PERM_READ,
                    sizeof(nus_service_uuid), sizeof(nus_service_uuid), (uint8_t *)nus_service_uuid}},
  // TX: declaration, value (NOTIFY), 2902 descriptor
  [NUS_IDX_TX_CHAR] = {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&character_declaration_uuid, ESP_GATT_PERM_READ,
                        sizeof(uint8_t), sizeof(uint8_t), (uint8_t *)&char_prop_notify}},
  [NUS_IDX_TX_VAL] = {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_128, (uint8_t *)nus_tx_uuid, ESP_GATT_PERM_READ,
                       NUS_LOCAL_MTU - 3, sizeof(tx_value), tx_value}},
  [NUS_IDX_TX_CCCD] = {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&character_client_config_uuid,
                        ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE, sizeof(tx_cccd_value), sizeof(tx_cccd_value), tx_cccd_value}},
  // RX: declaration, value (WRITE)
  [NUS_IDX_RX_CHAR] = {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&character_declaration_uuid, ESP_GATT_PERM_READ,
                        sizeof(uint8_t), sizeof(uint8_t), (uint8_t *)&char_prop_write}},
  [NUS_IDX_RX_VAL] = {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_128, (uint8_t *)nus_rx_uuid, ESP_GATT_PERM_WRITE,
                       NUS_LOCAL_MTU - 3, sizeof(rx_value), rx_value}},
};

static uint16_t nus_handle_table[NUS_IDX_NB];  // the attribute handles, from ESP_GATTS_CREAT_ATTR_TAB_EVT

// advertising: flags and the NUS UUID, then the name if it fits, else the name in the scan response
static uint8_t adv_raw[31];
static uint8_t adv_raw_len = 0;
static uint8_t scan_rsp_raw[31];
static uint8_t scan_rsp_raw_len = 0; // 0 if the name is in adv_raw
static esp_ble_adv_params_t adv_params = {
  .adv_int_min = 0x40, // 40 ms
  .adv_int_max = 0x40,
  .adv_type = ADV_TYPE_IND,
  .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
  .channel_map = ADV_CHNL_ALL,
  .adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
};

#define ADV_CONFIG_FLAG      (1 << 0)
#define SCAN_RSP_CONFIG_FLAG (1 << 1)
static uint8_t adv_config_done = 0; // advertising starts when both are set

static const char *device_name = NULL;

/**
 * Build adv_raw and scan_rsp_raw as the Arduino ESP32 core's BLEAdvertising::start() does
 * for pfodParser's LedOnOff_ble: flags (general discoverable, BR/EDR not supported) and the
 * complete list of 128 bit service UUIDs (the NUS UUID), then the complete name if it fits
 * in the space left (8 characters or less), otherwise the name goes in the scan response,
 * shortened to 29 characters if longer than that.
 * @param name the device name
 */
static void build_adv_data(const char *name) {
  adv_raw_len = 0;
  adv_raw[adv_raw_len++] = 2;
  adv_raw[adv_raw_len++] = ESP_BLE_AD_TYPE_FLAG;
  adv_raw[adv_raw_len++] = ESP_BLE_ADV_FLAG_GEN_DISC | ESP_BLE_ADV_FLAG_BREDR_NOT_SPT;
  adv_raw[adv_raw_len++] = 17;
  adv_raw[adv_raw_len++] = ESP_BLE_AD_TYPE_128SRV_CMPL;
  memcpy(&adv_raw[adv_raw_len], nus_service_uuid, sizeof(nus_service_uuid));
  adv_raw_len += sizeof(nus_service_uuid);

  size_t nameLen = strlen(name);
  scan_rsp_raw_len = 0;
  if (nameLen + 2 <= sizeof(adv_raw) - adv_raw_len) { // fits in the advertising data
    adv_raw[adv_raw_len++] = (uint8_t)(nameLen + 1);
    adv_raw[adv_raw_len++] = ESP_BLE_AD_TYPE_NAME_CMPL;
    memcpy(&adv_raw[adv_raw_len], name, nameLen);
    adv_raw_len += (uint8_t)nameLen;
  } else { // in the scan response
    uint8_t type = ESP_BLE_AD_TYPE_NAME_CMPL;
    if (nameLen > sizeof(scan_rsp_raw) - 2) {
      nameLen = sizeof(scan_rsp_raw) - 2;
      type = ESP_BLE_AD_TYPE_NAME_SHORT;
    }
    scan_rsp_raw[scan_rsp_raw_len++] = (uint8_t)(nameLen + 1);
    scan_rsp_raw[scan_rsp_raw_len++] = type;
    memcpy(&scan_rsp_raw[scan_rsp_raw_len], name, nameLen);
    scan_rsp_raw_len += (uint8_t)nameLen;
  }
}
static target_BLE_rxHandler_t rx_handler = NULL;
static target_BLE_connHandler_t conn_handler = NULL;
static esp_gatt_if_t nus_gatts_if = ESP_GATT_IF_NONE;
static volatile bool connected = false;
static volatile bool notify_enabled = false;
static volatile bool congested = false;
static volatile uint16_t conn_id = 0;
static volatile uint16_t max_data_len = 20; // default ATT MTU 23 - 3

/**
 * GAP event handler (Bluedroid task): starts advertising once the advertising data, and
 * the scan response data if there is one, have been set.
 * @param event the GAP event
 * @param param the event parameters
 */
static void gap_event_handler(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param) {
  (void)param;
  switch (event) {
    case ESP_GAP_BLE_ADV_DATA_RAW_SET_COMPLETE_EVT:
      adv_config_done &= (uint8_t)~ADV_CONFIG_FLAG;
      if (adv_config_done == 0) {
        esp_ble_gap_start_advertising(&adv_params);
      }
      break;
    case ESP_GAP_BLE_SCAN_RSP_DATA_RAW_SET_COMPLETE_EVT:
      adv_config_done &= (uint8_t)~SCAN_RSP_CONFIG_FLAG;
      if (adv_config_done == 0) {
        esp_ble_gap_start_advertising(&adv_params);
      }
      break;
    default:
      break;
  }
}

/**
 * GATT server event handler (Bluedroid task), UART.ino's BLE server and its callbacks.
 * @param event the GATTS event
 * @param gatts_if the GATT server interface
 * @param param the event parameters
 */
static void gatts_event_handler(esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param) {
  switch (event) {
    case ESP_GATTS_REG_EVT:
      // the server is registered: set the name and advertising data, create the service
      nus_gatts_if = gatts_if;
      esp_ble_gap_set_device_name(device_name); // the GATT device name
      build_adv_data(device_name);
      adv_config_done = ADV_CONFIG_FLAG | ((scan_rsp_raw_len > 0) ? SCAN_RSP_CONFIG_FLAG : 0);
      esp_ble_gap_config_adv_data_raw(adv_raw, adv_raw_len);
      if (scan_rsp_raw_len > 0) {
        esp_ble_gap_config_scan_rsp_data_raw(scan_rsp_raw, scan_rsp_raw_len);
      }
      esp_ble_gatts_create_attr_tab(nus_gatt_db, gatts_if, NUS_IDX_NB, 0);
      break;

    case ESP_GATTS_CREAT_ATTR_TAB_EVT:
      // the service is created: start it
      if ((param->add_attr_tab.status == ESP_GATT_OK) && (param->add_attr_tab.num_handle == NUS_IDX_NB)) {
        memcpy(nus_handle_table, param->add_attr_tab.handles, sizeof(nus_handle_table));
        esp_ble_gatts_start_service(nus_handle_table[NUS_IDX_SVC]);
      }
      break;

    case ESP_GATTS_CONNECT_EVT: // MyServerCallbacks::onConnect()
      conn_id = param->connect.conn_id;
      notify_enabled = false;
      congested = false;
      max_data_len = 20;
      connected = true;
      conn_handler(true);
      break;

    case ESP_GATTS_DISCONNECT_EVT: // MyServerCallbacks::onDisconnect()
      connected = false;
      notify_enabled = false;
      congested = false;
      conn_handler(false);
      esp_ble_gap_start_advertising(&adv_params); // restart advertising, as UART.ino's loop() does
      break;

    case ESP_GATTS_MTU_EVT:
      max_data_len = param->mtu.mtu - 3;
      break;

    case ESP_GATTS_WRITE_EVT: // MyCallbacks::onWrite() for RX, or the TX 2902 descriptor
      if (!param->write.is_prep) {
        if (param->write.handle == nus_handle_table[NUS_IDX_RX_VAL]) {
          rx_handler(param->write.value, param->write.len);
        } else if ((param->write.handle == nus_handle_table[NUS_IDX_TX_CCCD]) && (param->write.len == 2)) {
          notify_enabled = (param->write.value[0] & 0x01) != 0; // bit 0 = notifications enabled
        }
      }
      break;

    case ESP_GATTS_CONGEST_EVT:
      congested = param->congest.congested;
      break;

    default:
      break;
  }
}

/**
 * Start BLE. See target_BLE.h.
 * The NVS and controller steps are those of the ESP-IDF Bluedroid examples.
 */
esp_err_t target_BLE_init(const char *deviceName, target_BLE_rxHandler_t rxHandler, target_BLE_connHandler_t connHandler) {
  esp_err_t err;
  device_name = deviceName;
  rx_handler = rxHandler;
  conn_handler = connHandler;

  err = nvs_flash_init();
  if ((err == ESP_ERR_NVS_NO_FREE_PAGES) || (err == ESP_ERR_NVS_NEW_VERSION_FOUND)) {
    err = nvs_flash_erase(); // the NVS partition needs to be erased, as in the ESP-IDF examples
    if (err != ESP_OK) return err;
    err = nvs_flash_init();
  }
  if (err != ESP_OK) return err;

  err = esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT); // BLE only
  if (err != ESP_OK) return err;
  esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
  err = esp_bt_controller_init(&bt_cfg);
  if (err != ESP_OK) return err;
  err = esp_bt_controller_enable(ESP_BT_MODE_BLE);
  if (err != ESP_OK) return err;
  err = esp_bluedroid_init();
  if (err != ESP_OK) return err;
  err = esp_bluedroid_enable();
  if (err != ESP_OK) return err;

  err = esp_ble_gatts_register_callback(gatts_event_handler);
  if (err != ESP_OK) return err;
  err = esp_ble_gap_register_callback(gap_event_handler);
  if (err != ESP_OK) return err;
  err = esp_ble_gatts_app_register(NUS_APP_ID);
  if (err != ESP_OK) return err;
  return esp_ble_gatt_set_local_mtu(NUS_LOCAL_MTU);
}

/**
 * @return true if connected with NUS TX notifications enabled
 */
bool target_BLE_canSend(void) {
  return connected && notify_enabled;
}

/**
 * @return the max bytes per notification for the current connection
 */
uint16_t target_BLE_maxDataLen(void) {
  return max_data_len;
}

/**
 * Send one NUS TX notification, see target_BLE.h.
 * UART.ino's pTxCharacteristic->setValue() + notify(). esp_ble_gatts_send_indicate()
 * takes a non-const pointer, but does not change the data.
 */
esp_err_t target_BLE_send(const uint8_t *data, uint16_t len) {
  while (congested && connected) {
    vTaskDelay(1); // wait for the stack to send queued notifications
  }
  if (!(connected && notify_enabled)) {
    return ESP_ERR_INVALID_STATE;
  }
  return esp_ble_gatts_send_indicate(nus_gatts_if, conn_id, nus_handle_table[NUS_IDX_TX_VAL],
                                     len, (uint8_t *)data, false); // false = notification
}
