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
 * for the Raspberry Pi Pico W / Pico 2 W with the Pico SDK and BTstack.
 *
 * This is BTstack's own Nordic UART example, example/nordic_spp_le_counter.c, using
 * BTstack's nordic_spp_service_server, with its periodic counter replaced by
 * target_Stream's data, see the top of target_BLE.c.
 *
 * Everything runs from the main loop: the CYW43 is used in poll mode
 * (pico_cyw43_arch_poll), and target_BLE_poll() (cyw43_arch_poll()) runs BTstack,
 * which calls the rx and connection handlers. So no locking is needed.
 *
 * Compiled and linked against Pico SDK 2.3.0 (build.sh), not tested on hardware.
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Called from target_BLE_poll() with the bytes the central wrote to the NUS RX characteristic.
 * @param data the received bytes
 * @param len the number of bytes
 */
typedef void (*target_BLE_rxHandler_t)(const uint8_t *data, uint16_t len);

/**
 * Called from target_BLE_poll() when a central enables (connected) or disables / drops
 * (disconnected) notifications on the NUS TX characteristic.
 * @param connected true for connected, false for disconnected
 */
typedef void (*target_BLE_connHandler_t)(bool connected);

/**
 * Start the CYW43 (cyw43_arch_init()) and BTstack as the example's btstack_main() does:
 * L2CAP, SM, the ATT server with the OnOff_BLE.gatt database, the Nordic SPP service,
 * advertising, then turns Bluetooth on.
 * Call once.
 * @param deviceName the device name, the GATT device name, advertised with the NUS UUID
 *                   if 8 characters or less, otherwise put in the scan response
 *                   (shortened if longer than 29), must stay valid
 * @param rxHandler called with received bytes, not NULL
 * @param connHandler called on connect / disconnect, not NULL
 * @return 0 on success, otherwise the cyw43_arch_init() or hci_power_control() error
 */
int target_BLE_init(const char *deviceName, target_BLE_rxHandler_t rxHandler, target_BLE_connHandler_t connHandler);

/**
 * Run the CYW43 driver and BTstack (cyw43_arch_poll()), which calls the rx and connection
 * handlers and sends queued data. Call often, e.g. every time the parser checks for input.
 */
void target_BLE_poll(void);

/**
 * @return true if a central is connected AND has enabled notifications on the
 *         NUS TX characteristic, i.e. data can be sent
 */
bool target_BLE_canSend(void);

/**
 * Queue bytes to send to the central. They are sent as NUS notifications, of up to the
 * ATT MTU - 3 bytes, when BTstack can send (from target_BLE_poll()).
 * @param data the bytes to send
 * @param len the number of bytes
 * @return the number of bytes queued, less than len if the transmit buffer is full,
 *         0 if no central can be sent to
 */
uint16_t target_BLE_write(const uint8_t *data, uint16_t len);

/**
 * @return the number of queued bytes not yet passed to BTstack
 */
uint16_t target_BLE_txPending(void);

#ifdef __cplusplus
}
#endif

#endif // target_BLE_h
