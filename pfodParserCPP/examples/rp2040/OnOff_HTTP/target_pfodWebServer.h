/*
 * (c)2014-2026 Forward Computing and Control Pty. Ltd.
 * NSW Australia, www.forward.com.au
 * This code is not warranted to be fit for any purpose. You may only use it at your own risk.
 * This code may be freely used for both private and commercial use
 * Provided this copyright is maintained.
 */
#ifndef target_pfodWebServer_h
#define target_pfodWebServer_h
/*
 * target_pfodWebServer -- the pfodWeb HTTP server (port 80), as start_pfodWebServer() /
 * handle_pfodWebServer() in the pfodParser Arduino library's ESP_PicoW_pfodWebServer.cpp.
 *
 * In the Arduino library one ESP_PicoW_pfodWebServer.cpp serves both the ESP32 and the
 * Pi Pico W / 2 W, on the two Arduino cores' identical WebServer class. Here, likewise,
 * target_pfodWebServer.cpp / .h and pfodWebHandler.cpp / .h are the SAME files in
 * esp32/OnOff_HTTP and rp2040/OnOff_HTTP: a small HTTP server on lwIP's raw TCP API, which
 * both ESP-IDF and the Pico SDK use, with only the lwIP locking / polling different
 * (see the top of target_pfodWebServer.cpp).
 *
 * As with the Arduino WebServer's handleClient(), the menu handler runs in the task that
 * calls handle_pfodWebServer(), i.e. loop(), so loop() must keep calling it, and only
 * loop() should call the parser and the menu / drawing objects.
 *
 * Usage (in main.cpp), after WiFi has connected:
 *   handle_mainMenuFnPtr mainMenuPtr = init_pfodMainMenu();
 *   if (!start_pfodWebServer(version, mainMenuPtr)) { ...the server failed to start... }
 *   ...
 *   // in loop()
 *   handle_pfodWebServer();
 *
 * Compiled and linked against ESP-IDF v5.5.5 and Pico SDK 2.3.0 (build.sh), not tested on hardware.
 */

#include "pfodParser.h"
#include "pfodMainMenu.h" // handle_mainMenuFnPtr

/**
 * Start the HTTP server on port 80.
 * Call once, after WiFi has connected.
 * @param version the menu version, non blank so pfodWeb can cache the menu, must stay valid
 * @param fnPtr the main menu handler, from init_pfodMainMenu(), not NULL
 * @return true if the server started, false if lwIP could not create, bind or listen on the socket
 */
bool start_pfodWebServer(const char *version, handle_mainMenuFnPtr fnPtr);

/**
 * Handle any complete HTTP requests, calling the menu handler for each, and send the
 * replies. On the Pico W this also runs the WiFi driver and lwIP (cyw43_arch_poll()).
 * Call each loop(). Does not block.
 */
void handle_pfodWebServer();

#endif // target_pfodWebServer_h
