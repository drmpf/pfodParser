/*
 * (c)2014-2026 Forward Computing and Control Pty. Ltd.
 * NSW Australia, www.forward.com.au
 * This code is not warranted to be fit for any purpose. You may only use it at your own risk.
 * This code may be freely used for both private and commercial use
 * Provided this copyright is maintained.
 */
#include "target_Stream.h"
#include "target_BLE.h"
#include <zephyr/kernel.h> // irq_lock() / irq_unlock()

// the one target_Stream, set by begin(), for the BLE callbacks, which take no instance
static target_Stream *target_StreamInstance = NULL;

static const uint8_t pfodEOF = 0xFF; // resets the parser, 0xFF is never a valid utf-8 byte
// on disconnect: } closes any message the parser is part way through (ignored if none is open),
// then {!}, the close connection command
static const char pfodCloseConnection[] = "}{!}";

/**
 * Constructor, only initialises member variables.
 * Does NOT access the hardware, call begin() from setup() for that.
 */
target_Stream::target_Stream() {
  started = false;
  txLen = 0;
  connectionChanged = false;
}

/**
 * Start BLE. See target_Stream.h.
 * @return true if target_BLE_init() succeeded
 */
bool target_Stream::begin(const char *deviceName, uint8_t *rxBuf, size_t rxBufSize) {
  rxRingBuffer.init(rxBuf, rxBufSize);
  txLen = 0;
  target_StreamInstance = this;
  started = (target_BLE_init(deviceName, onRx, onConnection) == 0); // 0 == NRF_SUCCESS
  return started;
}

/**
 * Called from the SoftDevice event interrupt with the bytes the central wrote.
 * Adds them to the rx ring buffer, any that do not fit are dropped.
 * The main loop only reads the ring buffer with interrupts locked (irq_lock()).
 * @param data the received bytes
 * @param len the number of bytes
 */
void target_Stream::onRx(const uint8_t *data, uint16_t len) {
  target_StreamInstance->rxRingBuffer.write(data, len);
}

/**
 * Called from the SoftDevice event interrupt on connect / disconnect.
 * Adds 0xFF to the rx ring buffer to reset the parser, plus }{!} on disconnect: the }
 * closes any message the parser is part way through (the parser ignores it if none is
 * open), so the {!} is seen and the menu code closes the connection, and flags the change so write() discards any part
 * collected notification.
 * @param connected true for connected, false for disconnected
 */
void target_Stream::onConnection(bool connected) {
  target_Stream *s = target_StreamInstance;
  s->connectionChanged = true;
  s->rxRingBuffer.write(pfodEOF);
  if (!connected) {
    s->rxRingBuffer.write((const uint8_t *)pfodCloseConnection, sizeof(pfodCloseConnection) - 1);
  }
}

/**
 * Discard the collected bytes if the connection has changed since they were collected.
 */
void target_Stream::checkConnectionChanged() {
  if (connectionChanged) {
    connectionChanged = false;
    txLen = 0;
  }
}

/**
 * Send the bytes collected in txBuf as one notification, if there are any.
 * The bytes are discarded if the send fails (the central has disconnected).
 */
void target_Stream::sendTx() {
  checkConnectionChanged();
  if (txLen == 0) {
    return;
  }
  target_BLE_send(txBuf, txLen); // waits if the SoftDevice queue is full
  txLen = 0;
}

/**
 * Add one byte to txBuf, sending it when full (at the negotiated notification
 * size), or on '}' or '\n'.
 * @param c the byte to send
 * @return 1 if taken, 0 if not started or not able to send.
 */
size_t target_Stream::write(uint8_t c) {
  if (!started) {
    return 0;
  }
  checkConnectionChanged();
  if (!target_BLE_canSend()) {
    txLen = 0;
    return 0;
  }
  txBuf[txLen++] = c;
  uint16_t maxLen = target_BLE_maxDataLen();
  if (maxLen > TX_BUF_SIZE) {
    maxLen = TX_BUF_SIZE;
  }
  if ((txLen >= maxLen) || (c == '}') || (c == '\n')) {
    sendTx();
  }
  return 1;
}

/**
 * Send any collected bytes.
 * Does NOT discard received data.
 */
void target_Stream::flush() {
  if (!started) {
    return;
  }
  sendTx();
}

/**
 * Send any collected bytes, then return the number of received bytes waiting.
 * @return the number of received bytes waiting in the rx ring buffer.
 */
int target_Stream::available() {
  if (!started) {
    return 0;
  }
  sendTx();
  unsigned int key = irq_lock(); // block the SoftDevice event interrupt, which writes the ring buffer
  int n = rxRingBuffer.available();
  irq_unlock(key);
  return n;
}

/**
 * Read and remove the next received byte.
 * @return the next byte (0..255) as an int, or -1 if no byte is available.
 */
int target_Stream::read() {
  if (!started) {
    return -1;
  }
  unsigned int key = irq_lock();
  int c = rxRingBuffer.read();
  irq_unlock(key);
  return c;
}

/**
 * Return the next received byte WITHOUT removing it.
 * @return the next byte (0..255) as an int, or -1 if no byte is available.
 */
int target_Stream::peek() {
  if (!started) {
    return -1;
  }
  unsigned int key = irq_lock();
  int c = rxRingBuffer.peek();
  irq_unlock(key);
  return c;
}

/**
 * Whether received bytes are waiting. See target_Stream.h.
 * The caller has interrupts locked.
 * @return true if received bytes are waiting in the rx ring buffer
 */
bool target_Stream::hasWork() {
  return rxRingBuffer.available() > 0;
}
