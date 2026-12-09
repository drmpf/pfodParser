/*
 * (c)2014-2026 Forward Computing and Control Pty. Ltd.
 * NSW Australia, www.forward.com.au
 * This code is not warranted to be fit for any purpose. You may only use it at your own risk.
 * This code may be freely used for both private and commercial use
 * Provided this copyright is maintained.
 */
#ifndef pfodWebHandler_h
#define pfodWebHandler_h
/*
 * pfodWebHandler -- the pfodWeb HTTP request handling of the pfodParser Arduino library's
 * src/ESP_PicoW_pfodWebServer.cpp, without its Arduino WebServer, for non-Arduino builds.
 *
 * In the Arduino library one ESP_PicoW_pfodWebServer.cpp serves both the ESP32 and the
 * Pi Pico W / 2 W, because both Arduino cores have the same WebServer class. Here this file
 * is the request handling part of it, the SAME in every OnOff_HTTP example, and
 * target_pfodWebServer.cpp (also the same in every OnOff_HTTP example) is the HTTP server,
 * on lwIP's raw TCP API, which both ESP-IDF and the Pico SDK use.
 *
 * pfodWeb.html (opened from the pfodParser library's pfodWeb sub-directory, select the
 * HTTP connection and enter this board's IP) sends each pfod command as
 *   GET http://<boardIP>/pfodWeb?cmd={...}
 *
 * Not thread safe: call pfodWebHandler_handle() from one task only, the one running loop()
 * (see handle_pfodWebServer() in target_pfodWebServer.h).
 */

#include <stddef.h>
#include "pfodParser.h"
#include "pfodMainMenu.h" // handle_mainMenuFnPtr

// The reply to one request. The pointers stay valid until the next pfodWebHandler_handle().
struct pfodWebResponse {
  const char *status;  // the HTTP status line text, e.g. "200 OK"
  bool corsPreflight;  // true for the OPTIONS reply, add "Access-Control-Max-Age: 86400"
  const char *body;    // the text/plain body
  size_t bodyLen;      // its length
};

// The CORS headers ESP_PicoW_pfodWebServer.cpp adds to every /pfodWeb reply, as {name, value} pairs.
extern const char *const pfodWebCORSHeaders[3][2];

/**
 * Set the menu version and the main menu handler, and connect the handler's pfodParser
 * to its capture stream, as start_pfodWebServer() does in ESP_PicoW_pfodWebServer.cpp.
 * Call once, before pfodWebHandler_handle().
 * @param version the menu version, non blank so pfodWeb can cache the menu, must stay valid
 * @param fnPtr the main menu handler, from init_pfodMainMenu(), not NULL
 */
void pfodWebHandler_init(const char *version, handle_mainMenuFnPtr fnPtr);

/**
 * Handle one request, as ESP_PicoW_pfodWebServer.cpp's handlers do:
 *  - OPTIONS /pfodWeb or /pfodWeb.html: handleCORS(), 200 with corsPreflight set
 *  - GET /pfodWeb or /pfodWeb.html with a cmd arg: handle_pfodWeb(), the cmd is URL
 *    decoded and trimmed, run through the main menu handler, and its reply returned
 *    (a single space if empty)
 *  - GET /pfodWeb or /pfodWeb.html with no cmd: 500 "LittleFS not serving pfodWeb files",
 *    the guide's serverFromLittleFS == false reply
 *  - anything else: handleNotFound(), 404
 * @param method the HTTP method, e.g. "GET"
 * @param uri the path, without the query string, e.g. "/pfodWeb"
 * @param query the query string after the ?, URL encoded, or NULL; changed in place
 * @return the reply, its pointers valid until the next call
 */
pfodWebResponse pfodWebHandler_handle(const char *method, const char *uri, char *query);

#endif // pfodWebHandler_h
