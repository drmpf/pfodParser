/*
 * (c)2014-2026 Forward Computing and Control Pty. Ltd.
 * NSW Australia, www.forward.com.au
 * This code is not warranted to be fit for any purpose. You may only use it at your own risk.
 * This code may be freely used for both private and commercial use
 * Provided this copyright is maintained.
 */
#ifndef target_Stream_h
#define target_Stream_h
/*
 * pfodStream implementation for the Nordic nRF54L Series with the nRF Connect SDK Bare Metal
 * option (sdk-nrf-bm, no RTOS) and a SoftDevice, NOT Arduino, over BLE using the Nordic UART Service (NUS), as pfodWeb's BLE connection
 * (via pfodProxy) and pfodApp expect.
 * The BLE code is Nordic's sdk-nrf-bm ble_nus sample, in target_BLE.c, this class wraps it.
 *
 * Use it for pfodParser::connect(pfodStream*). Since a pfodStream is a pfodPrint, it can
 * also be used wherever a pfodPrint* is wanted, e.g. setDebugPtr(), but debug output is
 * only sent while a central is connected.
 *
 * Receive: the bytes the central writes are put in a pfodRingBuffer (dropped if it is full),
 * from the SoftDevice event interrupt, as in the example. available(), read() and peek()
 * read it with interrupts locked (irq_lock() / irq_unlock()).
 * On connect a 0xFF is added, which resets the parser, and on disconnect 0xFF then }{!}:
 * the } closes any message the parser is part way through (ignored if none is open),
 * so the {!} is seen and the menu code sees the connection closed.
 * Transmit: bytes are collected and sent as one NUS notification when the notification
 * is full, or a '}' (end of a pfod message) or newline is written, or on flush() or available().
 * If the SoftDevice's queue is full, write() / flush() wait. Do not write from an interrupt.
 *
 * Only one target_Stream can be used, as there is only one BLE stack.
 *
 * Usage (in main.cpp):
 *   static uint8_t rxBuf[256];
 *   target_Stream bleStream;      // global, the constructor does not touch the hardware
 *   ...
 *   // in setup()
 *   if (!bleStream.begin("pfod_BLE", rxBuf, sizeof(rxBuf))) { ...BLE failed to start... }
 *   parser.connect(&bleStream);
 *
 * Low power: main.cpp sleeps the CPU when hasWork() is false. The SoftDevice event
 * interrupt wakes it.
 *
 * Compiled and linked against sdk-nrf-bm v2.0.1 / S115 (build.sh), not tested on hardware.
 */

#include "pfodStream.h"
#include "pfodRingBuffer.h"

class target_Stream : public pfodStream {
  public:
    /**
     * Constructor, only initialises member variables.
     * Does NOT access the hardware, since global objects are constructed
     * before main() runs.
     * Call begin() from setup() to start BLE.
     */
    target_Stream();

    /**
     * Start the SoftDevice and BLE (target_BLE_init()) and start advertising.
     * Call once from setup() before using it, e.g. before parser.connect().
     * @param deviceName the device name, advertised with the NUS UUID if 8 characters or
     *                   less, otherwise put in the scan response (shortened if longer
     *                   than 29), must stay valid
     * @param rxBuf caller supplied storage for the rx ring buffer,
     *              must stay valid for the life of this stream
     * @param rxBufSize the size of rxBuf
     * @return true if BLE started, false if not, in which case write() returns 0
     *         and read() returns -1.
     */
    bool begin(const char *deviceName, uint8_t *rxBuf, size_t rxBufSize);

    // pfodPrint methods
    // write(buf, size) is inherited from pfodPrint and calls write(uint8_t) for each byte.
    using pfodStream::write; // keep inherited write(buf, size) and write(const char*) visible

    /**
     * Add one byte to the notification being collected, and send it if it is full,
     * or c is '}' or newline.
     * @param c the byte to send
     * @return 1 if the byte was taken, 0 if not started, no central is connected,
     *         or it has not enabled notifications.
     */
    size_t write(uint8_t c) override;

    /**
     * Send any bytes collected by write().
     * Returns once they are queued in the SoftDevice, not when the central has them.
     * Does NOT discard received data.
     */
    void flush() override;

    // pfodStream methods

    /**
     * Sends any bytes collected by write(), then returns the number of received bytes waiting.
     * @return the number of bytes available, 0 if none (or not started).
     */
    int available() override;

    /**
     * Reads and removes the next received byte. Does not block.
     * @return the next byte (0..255) as an int, or -1 if no byte is available.
     */
    int read() override;

    /**
     * Returns the next received byte WITHOUT removing it. Does not block.
     * @return the next byte (0..255) as an int, or -1 if no byte is available.
     */
    int peek() override;

    /**
     * Whether there is received data for the parser, for deciding whether to sleep.
     * Call with interrupts locked, so a byte cannot arrive between this check and sleeping.
     * @return true if received bytes are waiting
     */
    bool hasWork();

  private:
    static const uint16_t TX_BUF_SIZE = 244; // BLE_NUS_MAX_DATA_LEN for a 247 byte CONFIG_NRF_SDH_BLE_GATT_MAX_MTU_SIZE
    static void onRx(const uint8_t *data, uint16_t len);
    static void onConnection(bool connected);
    void sendTx();
    void checkConnectionChanged();
    bool started;  // set by begin() if BLE started, no i/o until then
    pfodRingBuffer rxRingBuffer;
    uint8_t txBuf[TX_BUF_SIZE];
    uint16_t txLen; // bytes collected in txBuf
    volatile bool connectionChanged; // set by onConnection() (interrupt), txBuf is then discarded
};

#endif //target_Stream_h
