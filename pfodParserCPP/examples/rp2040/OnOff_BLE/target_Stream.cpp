/*
 * (c)2014-2026 Forward Computing and Control Pty. Ltd.
 * NSW Australia, www.forward.com.au
 * This code is not warranted to be fit for any purpose. You may only use it at your own risk.
 * This code may be freely used for both private and commercial use
 * Provided this copyright is maintained.
 */
#include "target_Stream.h"
#include "target_BLE.h"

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
}

/**
 * Start BLE. See target_Stream.h.
 * @return true if target_BLE_init() succeeded
 */
bool target_Stream::begin(const char *deviceName, uint8_t *rxBuf, size_t rxBufSize) {
  rxRingBuffer.init(rxBuf, rxBufSize);
  target_StreamInstance = this;
  started = (target_BLE_init(deviceName, onRx, onConnection) == 0);
  return started;
}

/**
 * Called from target_BLE_poll() with the bytes the central wrote.
 * Adds them to the rx ring buffer, any that do not fit are dropped.
 * @param data the received bytes
 * @param len the number of bytes
 */
void target_Stream::onRx(const uint8_t *data, uint16_t len) {
  target_StreamInstance->rxRingBuffer.write(data, len);
}

/**
 * Called from target_BLE_poll() on connect / disconnect.
 * Adds 0xFF to the rx ring buffer to reset the parser, plus }{!} on disconnect: the }
 * closes any message the parser is part way through (the parser ignores it if none is
 * open), so the {!} is seen and the menu code closes the connection.
 * target_BLE discards any queued output itself.
 * @param connected true for connected, false for disconnected
 */
void target_Stream::onConnection(bool connected) {
  target_Stream *s = target_StreamInstance;
  s->rxRingBuffer.write(pfodEOF);
  if (!connected) {
    s->rxRingBuffer.write((const uint8_t *)pfodCloseConnection, sizeof(pfodCloseConnection) - 1);
  }
}

/**
 * Queue one byte to send.
 * @param c the byte to send
 * @return 1 if queued, 0 if not.
 */
size_t target_Stream::write(uint8_t c) {
  return write(&c, 1);
}

/**
 * Queue bytes to send, polling BLE while target_BLE's transmit buffer is full.
 * @param buffer the bytes to send
 * @param size the number of bytes
 * @return the number queued
 */
size_t target_Stream::write(const uint8_t *buffer, size_t size) {
  if (!started) {
    return 0;
  }
  size_t n = 0;
  while ((n < size) && target_BLE_canSend()) {
    uint16_t len = (size - n > 0xFFFF) ? 0xFFFF : (uint16_t)(size - n);
    n += target_BLE_write(buffer + n, len);
    if (n < size) {
      target_BLE_poll(); // buffer full, let BTstack send some
    }
  }
  return n;
}

/**
 * Poll BLE until all queued bytes have been passed to BTstack, or the central disconnects.
 * Does NOT discard received data.
 */
void target_Stream::flush() {
  if (!started) {
    return;
  }
  while ((target_BLE_txPending() > 0) && target_BLE_canSend()) {
    target_BLE_poll();
  }
}

/**
 * Poll BLE, then return the number of received bytes waiting.
 * @return the number of received bytes waiting in the rx ring buffer.
 */
int target_Stream::available() {
  if (!started) {
    return 0;
  }
  target_BLE_poll();
  return rxRingBuffer.available();
}

/**
 * Poll BLE, then read and remove the next received byte.
 * @return the next byte (0..255) as an int, or -1 if no byte is available.
 */
int target_Stream::read() {
  if (!started) {
    return -1;
  }
  target_BLE_poll();
  return rxRingBuffer.read();
}

/**
 * Poll BLE, then return the next received byte WITHOUT removing it.
 * @return the next byte (0..255) as an int, or -1 if no byte is available.
 */
int target_Stream::peek() {
  if (!started) {
    return -1;
  }
  target_BLE_poll();
  return rxRingBuffer.peek();
}
