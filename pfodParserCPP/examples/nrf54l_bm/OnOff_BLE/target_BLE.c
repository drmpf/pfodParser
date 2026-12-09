/*
 * (c)2014-2026 Forward Computing and Control Pty. Ltd.
 * NSW Australia, www.forward.com.au
 * This code is not warranted to be fit for any purpose. You may only use it at your own risk.
 * This code may be freely used for both private and commercial use
 * Provided this copyright is maintained.
 *
 * Based on sdk-nrf-bm v2.0.1 samples/bluetooth/ble_nus/src/main.c,
 * Copyright (c) 2025 Nordic Semiconductor ASA, SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */
/*
 * target_BLE.c -- the BLE peripheral with the Nordic UART Service, see target_BLE.h.
 *
 * This is the BLE code of Nordic's sdk-nrf-bm samples/bluetooth/ble_nus sample, with
 * these changes:
 *  - the UARTE is replaced by target_Stream: ble_nus_evt_handler() passes the received
 *    data to the rx handler instead of writing it to the UARTE, and target_BLE_send()
 *    is the sample's ble_nus_data_send() loop from uarte_rx_handler()
 *  - on_ble_evt() also calls the connection handler, and ble_nus_evt_handler() tracks
 *    whether notifications are enabled
 *  - the set up in the sample's main() is target_BLE_init(), which returns the error
 *    instead of logging it and idling
 *  - the LEDs and logging are removed
 *  - the NUS UUID is in the advertising data, with the name if it fits (8 characters or
 *    less), otherwise the name is in the scan response, as pfodParser's LedOnOff_ble
 *    example (the sample has the name in the advertising data and the UUID in the scan response)
 * Events are dispatched from the SoftDevice event interrupt, as in the sample (its
 * default CONFIG_NRF_SDH_DISPATCH_MODEL_IRQ).
 */
#include <string.h>
#include "target_BLE.h"
#include <nrf_error.h>
#include <nrf_soc.h>
#include <ble_gap.h>
#include <ble_hci.h>
#include <bm/softdevice_handler/nrf_sdh.h>
#include <bm/softdevice_handler/nrf_sdh_ble.h>
#include <bm/bluetooth/ble_adv.h>
#include <bm/bluetooth/ble_conn_params.h>
#include <bm/bluetooth/ble_qwr.h>
#include <bm/bluetooth/services/ble_nus.h>
#include <zephyr/sys/util.h>

#if !defined(CONFIG_NRF_SDH_DISPATCH_MODEL_IRQ)
#error target_BLE expects CONFIG_NRF_SDH_DISPATCH_MODEL_IRQ, as the ble_nus sample uses
#endif

#define ADV_NAME_MAX 8       // longest name that fits in the advertising data with the flags and the NUS UUID
#define SCAN_RSP_NAME_MAX 29 // longest name that fits in the scan response

BLE_ADV_DEF(ble_adv); // the advertising instance
BLE_NUS_DEF(ble_nus); // the NUS service instance
BLE_QWR_DEF(ble_qwr); // the Queued Write instance

static volatile uint16_t conn_handle = BLE_CONN_HANDLE_INVALID; // the current connection
static volatile bool notifyEnabled = false;                      // central has enabled NUS TX notifications
static volatile uint16_t ble_nus_max_data_len = BLE_NUS_MAX_DATA_LEN_CALC(BLE_GATT_ATT_MTU_DEFAULT); // max bytes per notification
static target_BLE_rxHandler_t rxHandler = NULL;
static target_BLE_connHandler_t connHandler = NULL;

/**
 * SoftDevice BLE event handler, called from the SoftDevice event interrupt.
 * Tracks the connection and calls the connection handler, and handles the events
 * the SDK sample handles: system attributes and no pairing.
 * @param evt the BLE event
 * @param ctx unused
 */
static void on_ble_evt(const ble_evt_t *evt, void *ctx) {
  (void)ctx;
  switch (evt->header.evt_id) {
    case BLE_GAP_EVT_CONNECTED:
      ble_nus_max_data_len = BLE_NUS_MAX_DATA_LEN_CALC(BLE_GATT_ATT_MTU_DEFAULT);
      conn_handle = evt->evt.gap_evt.conn_handle;
      notifyEnabled = false;
      (void)sd_ble_gatts_sys_attr_set(conn_handle, NULL, 0, 0); // no stored system attributes, as the sample
      (void)ble_qwr_conn_handle_assign(&ble_qwr, conn_handle);
      connHandler(true);
      break;

    case BLE_GAP_EVT_DISCONNECTED:
      if (conn_handle == evt->evt.gap_evt.conn_handle) {
        conn_handle = BLE_CONN_HANDLE_INVALID;
        notifyEnabled = false;
        connHandler(false);
      }
      break;

    case BLE_GAP_EVT_SEC_PARAMS_REQUEST:
      // pairing not supported
      (void)sd_ble_gap_sec_params_reply(evt->evt.gap_evt.conn_handle,
                                        BLE_GAP_SEC_STATUS_PAIRING_NOT_SUPP, NULL, NULL);
      break;

    case BLE_GATTS_EVT_SYS_ATTR_MISSING:
      // no system attributes have been stored
      (void)sd_ble_gatts_sys_attr_set(conn_handle, NULL, 0, 0);
      break;

    default:
      break;
  }
}

NRF_SDH_BLE_OBSERVER(sdh_ble, on_ble_evt, NULL, USER_LOW);

/**
 * Connection parameters event handler: disconnects if the central rejects the
 * connection parameters, and sets the max data length per notification once the
 * ATT MTU has been negotiated.
 * @param evt the connection parameters event
 */
static void on_conn_params_evt(const struct ble_conn_params_evt *evt) {
  switch (evt->evt_type) {
    case BLE_CONN_PARAMS_EVT_REJECTED:
      (void)sd_ble_gap_disconnect(evt->conn_handle, BLE_HCI_CONN_INTERVAL_UNACCEPTABLE);
      break;
    case BLE_CONN_PARAMS_EVT_ATT_MTU_UPDATED:
      if (evt->conn_handle == conn_handle) {
        ble_nus_max_data_len = BLE_NUS_MAX_DATA_LEN_CALC(evt->att_mtu);
      }
      break;
    default:
      break;
  }
}

/**
 * Advertising event handler, nothing to do: advertising has no timeout and is
 * restarted by the library after a disconnect.
 * @param adv the advertising instance
 * @param adv_evt the advertising event
 */
static void ble_adv_evt_handler(struct ble_adv *adv, const struct ble_adv_evt *adv_evt) {
  (void)adv;
  (void)adv_evt;
}

/**
 * Queued Write event handler, accepts all writes, as the sample does.
 * @param qwr the QWR instance
 * @param qwr_evt the QWR event
 * @return BLE_GATT_STATUS_SUCCESS
 */
static uint16_t ble_qwr_evt_handler(struct ble_qwr *qwr, const struct ble_qwr_evt *qwr_evt) {
  (void)qwr;
  (void)qwr_evt;
  return BLE_GATT_STATUS_SUCCESS;
}

/**
 * NUS event handler, called from the SoftDevice event interrupt: passes received data
 * to the rx handler (the sample writes it to the UARTE) and tracks whether
 * the central has enabled notifications on the TX characteristic.
 * @param nus the NUS instance
 * @param evt the NUS event
 */
static void ble_nus_evt_handler(struct ble_nus *nus, const struct ble_nus_evt *evt) {
  (void)nus;
  switch (evt->evt_type) {
    case BLE_NUS_EVT_RX_DATA:
      rxHandler(evt->rx_data.data, evt->rx_data.length);
      break;
    case BLE_NUS_EVT_COMM_STARTED:
      notifyEnabled = true;
      break;
    case BLE_NUS_EVT_COMM_STOPPED:
      notifyEnabled = false;
      break;
    default:
      break;
  }
}

/**
 * Start the SoftDevice and BLE and start advertising. See target_BLE.h.
 * Each step returns its error on failure, nothing is retried.
 * The int returning SDK calls return a negative errno, returned here as is (cast).
 */
uint32_t target_BLE_init(const char *deviceName, target_BLE_rxHandler_t _rxHandler, target_BLE_connHandler_t _connHandler) {
  int err;
  uint32_t nrf_err;
  rxHandler = _rxHandler;
  connHandler = _connHandler;

  err = nrf_sdh_enable_request();
  if (err) return (uint32_t)err;
  err = nrf_sdh_ble_enable(CONFIG_NRF_SDH_BLE_CONN_TAG);
  if (err) return (uint32_t)err;

  ble_gap_conn_sec_mode_t device_name_write_sec;
  BLE_GAP_CONN_SEC_MODE_SET_NO_ACCESS(&device_name_write_sec); // the central cannot change the name
  nrf_err = sd_ble_gap_device_name_set(&device_name_write_sec, (const uint8_t *)deviceName, strlen(deviceName));
  if (nrf_err) return nrf_err;

  struct ble_qwr_config qwr_config;
  memset(&qwr_config, 0, sizeof(qwr_config));
  qwr_config.evt_handler = ble_qwr_evt_handler;
  nrf_err = ble_qwr_init(&ble_qwr, &qwr_config);
  if (nrf_err) return nrf_err;

  struct ble_nus_config nus_cfg = {
    .evt_handler = ble_nus_evt_handler,
    .sec_mode = BLE_NUS_CONFIG_SEC_MODE_DEFAULT,
  };
  nrf_err = ble_nus_init(&ble_nus, &nus_cfg);
  if (nrf_err) return nrf_err;

  nrf_err = ble_conn_params_evt_handler_set(on_conn_params_evt);
  if (nrf_err) return nrf_err;

  // the NUS UUID in the advertising data, with the name if it fits, else the name in the scan response
  static ble_uuid_t adv_uuid_list[1]; // must stay valid while advertising
  adv_uuid_list[0].uuid = BLE_UUID_NUS_SERVICE;
  adv_uuid_list[0].type = ble_nus.uuid_type; // the vendor UUID type added by ble_nus_init()
  struct ble_adv_config ble_adv_cfg;
  memset(&ble_adv_cfg, 0, sizeof(ble_adv_cfg));
  ble_adv_cfg.conn_cfg_tag = CONFIG_NRF_SDH_BLE_CONN_TAG;
  ble_adv_cfg.evt_handler = ble_adv_evt_handler;
  ble_adv_cfg.adv_data.flags = BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE;
  ble_adv_cfg.adv_data.uuid_lists.complete.uuid = &adv_uuid_list[0];
  ble_adv_cfg.adv_data.uuid_lists.complete.len = ARRAY_SIZE(adv_uuid_list);
  size_t nameLen = strlen(deviceName);
  if (nameLen <= ADV_NAME_MAX) {
    ble_adv_cfg.adv_data.name_type = BLE_ADV_DATA_FULL_NAME;
    ble_adv_cfg.sr_data.name_type = BLE_ADV_DATA_NO_NAME;
  } else {
    ble_adv_cfg.adv_data.name_type = BLE_ADV_DATA_NO_NAME;
    if (nameLen <= SCAN_RSP_NAME_MAX) {
      ble_adv_cfg.sr_data.name_type = BLE_ADV_DATA_FULL_NAME;
    } else {
      ble_adv_cfg.sr_data.name_type = BLE_ADV_DATA_SHORT_NAME;
      ble_adv_cfg.sr_data.short_name_len = SCAN_RSP_NAME_MAX;
    }
  }
  nrf_err = ble_adv_init(&ble_adv, &ble_adv_cfg);
  if (nrf_err) return nrf_err;

  return ble_adv_start(&ble_adv, BLE_ADV_MODE_FAST);
}

/**
 * @return true if connected with NUS TX notifications enabled
 */
bool target_BLE_canSend(void) {
  return (conn_handle != BLE_CONN_HANDLE_INVALID) && notifyEnabled;
}

/**
 * @return the max bytes per notification for the current connection
 */
uint16_t target_BLE_maxDataLen(void) {
  return ble_nus_max_data_len;
}

/**
 * Send NUS TX notifications, the sample's ble_nus_data_send() loop from
 * uarte_rx_handler(): retries while the SoftDevice queue is full (NRF_ERROR_RESOURCES),
 * stops on any other error. As in the sample, if fewer bytes were sent than given
 * (length is set to the number sent), the rest are sent next.
 * ble_nus_data_send() takes a non-const pointer, but does not change the data.
 * Not for use from an interrupt handler of SoftDevice event priority or higher,
 * as it waits for the SoftDevice to send queued notifications.
 */
uint32_t target_BLE_send(const uint8_t *data, uint16_t len) {
  uint32_t nrf_err = NRF_SUCCESS;
  while (len > 0) {
    uint16_t length;
    /* Retry when the SoftDevice notification queue is full. */
    do {
      length = len;
      nrf_err = ble_nus_data_send(&ble_nus, (uint8_t *)data, &length, conn_handle);
    } while (nrf_err == NRF_ERROR_RESOURCES);
    if (nrf_err != NRF_SUCCESS) {
      break; // not connected / notifications not enabled
    }
    data += length;
    len -= length;
  }
  return nrf_err;
}
