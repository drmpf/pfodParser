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
 * pfodStream implementation for the Raspberry Pi RP2040 / RP2350 with the Pico SDK,
 * NOT Arduino, using the chip's own USB port as a USB CDC (virtual COM port) device.
 *
 * Uses the Pico SDK's pico_stdio_usb driver (TinyUSB underneath), called directly
 * through its stdio_driver_t stdio_usb, so there is no CR/LF translation.
 * pico_stdio_usb supplies the USB descriptors and runs the TinyUSB device task in
 * the background (from a low priority interrupt), so nothing needs to be polled.
 *
 * Receive: TinyUSB holds the received bytes in its own rx FIFO and the USB host
 * waits (NAKs) when that is full, so no bytes are lost and no ring buffer is needed.
 * available() and peek() use a one byte look ahead.
 * Transmit: write() queues the bytes in TinyUSB's tx FIFO and starts sending them.
 * It returns 0 (nothing sent) if the USB host has not connected.
 *
 * Use it for pfodParser::connect(pfodStream*), and for debug output via
 * setDebugPtr(pfodStream*). Since a pfodStream is a pfodPrint, it can also be
 * used wherever a pfodPrint* is wanted.
 * begin() also makes USB the Pico SDK stdio output, so printf() output goes out
 * on the same USB port, mixed in with the pfod messages.
 *
 * Usage (in main.cpp):
 *   target_Stream serialStream;     // global, the constructor does not touch the hardware
 *   ...
 *   // in setup()
 *   if (!serialStream.begin()) { panic("USB init failed"); }
 *   parser.connect(&serialStream);
 *   setDebugPtr(&serialStream);     // optional, debug output on the same port
 *
 * Debug output can go out on the same port as the pfod messages. pfodWeb ignores
 * characters outside the {..} messages and logs them to the Raw Message Viewer.
 *
 * Needs pico_enable_stdio_usb(<target> 1) in CMakeLists.txt, and the Pico SDK's
 * lib/tinyusb submodule.
 *
 * Compiled and linked against Pico SDK 2.3.0 (build.sh), not tested on hardware -- check against your SDK version.
 */

#include "pfodStream.h"

class target_Stream : public pfodStream {
  public:
    /**
     * Constructor, only initialises member variables.
     * Does NOT access the hardware.
     * Call begin() from setup() to start the port.
     */
    target_Stream();

    /**
     * Start the USB CDC device with stdio_usb_init().
     * Call once from setup() before using it, e.g. before parser.connect().
     * The USB host (PC) sees a new COM port once it has enumerated the device,
     * which happens in the background after this returns.
     * @return true if the USB device started, false if stdio_usb_init() failed,
     *         in which case write() returns 0 and read() returns -1.
     */
    bool begin();

    // pfodPrint methods
    using pfodStream::write; // keep inherited write(const char*) visible

    /**
     * Write one byte to the USB CDC tx FIFO and start sending it.
     * Waits while the FIFO is full, for up to PICO_STDIO_USB_STDOUT_TIMEOUT_US
     * (default 0.5 sec) if the host has stopped reading.
     * @param c the byte to send
     * @return 1 if the byte was queued, 0 if begin() has not succeeded or
     *         the USB host is not connected.
     */
    size_t write(uint8_t c) override;

    /**
     * Write a block of bytes, as one call to the USB driver, so it is sent in as few
     * USB packets as possible.
     * @param buffer the bytes to send
     * @param size the number of bytes
     * @return size if the bytes were queued, 0 if begin() has not succeeded or
     *         the USB host is not connected.
     */
    size_t write(const uint8_t *buffer, size_t size) override;

    /**
     * Wait until all bytes previously written have been passed to the USB hardware.
     * Does NOT discard received data.
     */
    void flush() override;

    // pfodStream methods

    /**
     * Checks for a received byte, holding it in the one byte look ahead.
     * @return 1 if a byte is available, 0 if none (or not started).
     */
    int available() override;

    /**
     * Read and remove the next received byte. Does not block.
     * @return the next byte (0..255) as an int, or -1 if no byte is available.
     */
    int read() override;

    /**
     * Return the next received byte WITHOUT removing it. Does not block.
     * @return the next byte (0..255) as an int, or -1 if no byte is available.
     */
    int peek() override;

  private:
    bool started;  // set by begin() when stdio_usb_init() succeeds, no i/o until then
    int lookAhead; // the byte read by available(), -1 if empty
};

#endif //target_Stream_h
