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
 * pfodStream implementation for the Raspberry Pi Pico W / Pico 2 W with the Pico SDK and
 * BTstack, NOT Arduino, over BLE using the Nordic UART Service (NUS), as pfodWeb's BLE
 * connection (via pfodProxy) and pfodApp expect.
 * The BLE code is BTstack's Nordic UART example (nordic_spp_le_counter.c), in target_BLE.c,
 * this class wraps it.
 *
 * Use it for pfodParser::connect(pfodStream*). Since a pfodStream is a pfodPrint, it can
 * also be used wherever a pfodPrint* is wanted, e.g. setDebugPtr(), but debug output is
 * only sent while a central is connected.
 *
 * Everything runs in the main loop: available(), read(), peek(), write() and flush() call
 * target_BLE_poll() (cyw43_arch_poll()), which runs BTstack, so no locking is needed.
 * Receive: the bytes the central writes are put in a pfodRingBuffer (dropped if it is full).
 * On connect a 0xFF is added, which resets the parser, and on disconnect 0xFF then }{!}:
 * the } closes any message the parser is part way through (ignored if none is open),
 * so the {!} is seen and the menu code sees the connection closed.
 * Transmit: write() queues bytes in target_BLE's 1024 byte buffer (waiting, while
 * polling, if it is full), and BTstack sends them in notifications of up to the ATT MTU - 3.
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
 * Compiled and linked against Pico SDK 2.3.0 (build.sh), not tested on hardware.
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
     * Start the CYW43 and BTstack (target_BLE_init()) and start advertising.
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
    using pfodStream::write; // keep inherited write(const char*) visible

    /**
     * Queue one byte to send. See write(buffer, size).
     * @param c the byte to send
     * @return 1 if queued, 0 if not started or no central can be sent to.
     */
    size_t write(uint8_t c) override;

    /**
     * Queue bytes to send, polling BLE while the transmit buffer is full.
     * @param buffer the bytes to send
     * @param size the number of bytes
     * @return the number queued, less than size if the central disconnected while waiting,
     *         0 if not started or no central can be sent to.
     */
    size_t write(const uint8_t *buffer, size_t size) override;

    /**
     * Poll BLE until all queued bytes have been passed to BTstack, or the central disconnects.
     * Does NOT discard received data.
     */
    void flush() override;

    // pfodStream methods

    /**
     * Polls BLE, then returns the number of received bytes waiting.
     * @return the number of bytes available, 0 if none (or not started).
     */
    int available() override;

    /**
     * Polls BLE, then reads and removes the next received byte. Does not block.
     * @return the next byte (0..255) as an int, or -1 if no byte is available.
     */
    int read() override;

    /**
     * Polls BLE, then returns the next received byte WITHOUT removing it. Does not block.
     * @return the next byte (0..255) as an int, or -1 if no byte is available.
     */
    int peek() override;

  private:
    static void onRx(const uint8_t *data, uint16_t len);
    static void onConnection(bool connected);
    bool started;  // set by begin() if BLE started, no i/o until then
    pfodRingBuffer rxRingBuffer;
};

#endif //target_Stream_h
