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
 * for Nordic nRF52 with the nRF5 SDK and a SoftDevice (S132 on the nRF52832).
 *
 * Plain C, because it is the BLE code of Nordic's nRF5 SDK
 * examples/ble_peripheral/ble_app_uart main.c, with the UART replaced by target_Stream,
 * see the top of target_BLE.c for the changes.
 * Use target_Stream (target_Stream.h), which calls these functions.
 *
 * As in the example, SoftDevice events are dispatched from the SoftDevice event
 * interrupt (NRF_SDH_DISPATCH_MODEL_INTERRUPT), so the rx and connection handlers
 * below are called from that interrupt.
 *
 * Errors are handled as in the example, with APP_ERROR_CHECK(), i.e. the SDK's
 * app_error_fault_handler(), which resets the chip (or halts in a DEBUG build).
 *
 * Compiled and linked against nRF5 SDK 17.1.0 / S132 7.2.0 (build.sh), not tested on hardware.
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Called from the SoftDevice event interrupt with the bytes the central wrote to the
 * NUS RX characteristic.
 * @param data the received bytes
 * @param len the number of bytes
 */
typedef void (*target_BLE_rxHandler_t)(const uint8_t *data, uint16_t len);

/**
 * Called from the SoftDevice event interrupt when a central connects or disconnects.
 * @param connected true for connected, false for disconnected
 */
typedef void (*target_BLE_connHandler_t)(bool connected);

/**
 * Start BLE as the example's main() does: app_timer, the SoftDevice (with the
 * sdk_config.h NRF_SDH_BLE_* settings), GAP device name and preferred connection
 * parameters, GATT (ATT MTU up to NRF_SDH_BLE_GATT_MAX_MTU_SIZE), the NUS service,
 * advertising, connection parameter negotiation, then starts advertising.
 * Call once. Any error is fatal (APP_ERROR_CHECK).
 * @param deviceName the device name, the GATT device name, advertised with the NUS UUID
 *                   if 8 characters or less, otherwise put in the scan response
 *                   (shortened if longer than 29), must stay valid
 * @param rxHandler called with received bytes, not NULL
 * @param connHandler called on connect / disconnect, not NULL
 */
void target_BLE_init(const char *deviceName, target_BLE_rxHandler_t rxHandler, target_BLE_connHandler_t connHandler);

/**
 * @return true if a central is connected AND has enabled notifications on the
 *         NUS TX characteristic, i.e. data can be sent
 */
bool target_BLE_canSend(void);

/**
 * @return the most bytes one target_BLE_send() can send, 20 until the ATT MTU has
 *         been negotiated, up to BLE_NUS_MAX_DATA_LEN (244) after
 */
uint16_t target_BLE_maxDataLen(void);

/**
 * Send bytes to the central as one NUS TX notification.
 * While the SoftDevice's notification queue is full (NRF_ERROR_RESOURCES), retries,
 * i.e. waits until there is space or the central disconnects.
 * @param data the bytes to send
 * @param len the number of bytes, at most target_BLE_maxDataLen()
 * @return NRF_SUCCESS if queued for sending, NRF_ERROR_INVALID_STATE / NRF_ERROR_NOT_FOUND
 *         if not connected or notifications are not enabled
 */
uint32_t target_BLE_send(const uint8_t *data, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif // target_BLE_h
