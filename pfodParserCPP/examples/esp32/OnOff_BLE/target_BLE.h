/*
 * (c)2014-2026 Forward Computing and Control Pty. Ltd.
 * NSW Australia, www.forward.com.au
 * This code is not warranted to be fit for any purpose. You may only use it at your own risk.
 * This code may be freely used for both private and commercial use
 * Provided this copyright is maintained.
 */
#ifndef target_BLE_h
#define target_BLE_h
/*
 * target_BLE -- the BLE peripheral with the Nordic UART Service (NUS) for target_Stream,
 * for ESP32 with ESP-IDF's Bluedroid BLE stack.
 *
 * This is the Arduino ESP32 core's BLE/examples/UART/UART.ino (the Nordic UART example)
 * ported to ESP-IDF's Bluedroid GATT server C API, without the Arduino BLE library,
 * see the top of target_BLE.c. Use target_Stream (target_Stream.h), which calls these
 * functions.
 *
 * The rx and connection handlers are called from the Bluedroid (BTC) task, not the
 * task that calls target_BLE_send().
 *
 * Compiled and linked against ESP-IDF v5.5.5 (build.sh), not tested on hardware.
 */

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Called from the Bluedroid task with the bytes the central wrote to the NUS RX characteristic.
 * @param data the received bytes
 * @param len the number of bytes
 */
typedef void (*target_BLE_rxHandler_t)(const uint8_t *data, uint16_t len);

/**
 * Called from the Bluedroid task when a central connects or disconnects.
 * @param connected true for connected, false for disconnected
 */
typedef void (*target_BLE_connHandler_t)(bool connected);

/**
 * Start BLE, as UART.ino's setup() does: initialises NVS (which Bluedroid needs), the BT
 * controller (BLE only) and Bluedroid, then registers the GATT server app. The NUS service
 * is created and started, and advertising started, from the Bluedroid event callbacks.
 * Call once.
 * @param deviceName the device name, the GATT device name, advertised with the NUS UUID
 *                   if 8 characters or less, otherwise put in the scan response
 *                   (shortened if longer than 29), must stay valid
 * @param rxHandler called with received bytes, not NULL
 * @param connHandler called on connect / disconnect, not NULL
 * @return ESP_OK, or the error of the ESP-IDF call that failed
 */
esp_err_t target_BLE_init(const char *deviceName, target_BLE_rxHandler_t rxHandler, target_BLE_connHandler_t connHandler);

/**
 * @return true if a central is connected AND has enabled notifications on the
 *         NUS TX characteristic (written its 2902 descriptor), i.e. data can be sent
 */
bool target_BLE_canSend(void);

/**
 * @return the most bytes one target_BLE_send() can send, 20 until the ATT MTU has
 *         been exchanged, up to 244 after (local MTU 247)
 */
uint16_t target_BLE_maxDataLen(void);

/**
 * Send bytes to the central as one NUS TX notification.
 * While the connection is congested (ESP_GATTS_CONGEST_EVT), waits in 1 tick steps,
 * until it is not, or the central disconnects.
 * @param data the bytes to send
 * @param len the number of bytes, at most target_BLE_maxDataLen()
 * @return ESP_OK if queued for sending, ESP_ERR_INVALID_STATE if not connected or
 *         notifications are not enabled, otherwise the esp_ble_gatts_send_indicate() error
 */
esp_err_t target_BLE_send(const uint8_t *data, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif // target_BLE_h
