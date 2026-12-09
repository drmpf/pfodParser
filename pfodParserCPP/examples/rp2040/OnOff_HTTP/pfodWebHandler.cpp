/*
 * (c)2014-2026 Forward Computing and Control Pty. Ltd.
 * NSW Australia, www.forward.com.au
 * This code is not warranted to be fit for any purpose. You may only use it at your own risk.
 * This code may be freely used for both private and commercial use
 * Provided this copyright is maintained.
 */
/*
 * pfodWebHandler.cpp -- see pfodWebHandler.h. The same file in every OnOff_HTTP example.
 *
 * Ported from the pfodParser Arduino library's src/ESP_PicoW_pfodWebServer.cpp:
 * handle_pfodWeb(), handleCORS() and handleNotFound(), with the URL decoding and trim()
 * that the Arduino WebServer / String did.
 * Not ported: serving the pfodWeb files from LittleFS (serverFromLittleFS, cacheSec,
 * the / and /index.html redirect), and the raw data relay (getRawDataWriter(),
 * per client cursors), as this example sends no raw data.
 */
#include <string.h>
#include <ctype.h>
#include "pfodWebHandler.h"
#include "pfodStreamString.h"

const char *const pfodWebCORSHeaders[3][2] = {
  {"Access-Control-Allow-Origin", "*"},
  {"Access-Control-Allow-Methods", "GET, POST, OPTIONS"},
  {"Access-Control-Allow-Headers", "x-requested-with, Content-Type"},
};

static const char FS_NOT_USED_ERROR[] = " LittleFS not serving pfodWeb files.\n\n Use pfodWeb\r\n";
static const char FILE_NOT_FOUND[] = "File Not Found.";

static pfodParser webParser;
static pfodStreamString httpCapture; // the parser reads the cmd from, and writes its reply to, this
static handle_mainMenuFnPtr handle_mainMenuPtr = NULL;

/**
 * The value of one hex digit.
 * @param c the hex digit character
 * @return 0..15, or -1 if c is not a hex digit
 */
static int hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

/**
 * URL decode str in place: %XX becomes that byte and + becomes a space, as the Arduino
 * WebServer does to its args. A % not followed by two hex digits is left as is.
 * @param str the null terminated string to decode, the result is never longer
 */
static void urlDecode(char *str) {
  char *in = str;
  char *out = str;
  while (*in) {
    if ((*in == '%') && (hexValue(in[1]) >= 0) && (hexValue(in[2]) >= 0)) {
      *out++ = (char)((hexValue(in[1]) << 4) | hexValue(in[2]));
      in += 3;
    } else if (*in == '+') {
      *out++ = ' ';
      in++;
    } else {
      *out++ = *in++;
    }
  }
  *out = '\0';
}

/**
 * Trim leading and trailing white space in place, as the guide's cmdStr.trim().
 * @param str the null terminated string
 * @return a pointer to the first non white space character in str
 */
static char *trim(char *str) {
  while (isspace((unsigned char)*str)) {
    str++;
  }
  size_t len = strlen(str);
  while ((len > 0) && isspace((unsigned char)str[len - 1])) {
    str[--len] = '\0';
  }
  return str;
}

/**
 * Find the cmd= arg in a query string, as the guide's server.hasArg("cmd") / server.arg("cmd"),
 * and cut it off at the next &.
 * @param query the query string (after the ?), changed in place
 * @return the (still URL encoded) value of cmd, or NULL if there is no cmd arg
 */
static char *findCmdArg(char *query) {
  char *p = query;
  while (p && *p) {
    if (strncmp(p, "cmd=", 4) == 0) {
      char *value = p + 4;
      char *amp = strchr(value, '&');
      if (amp) {
        *amp = '\0';
      }
      return value;
    }
    p = strchr(p, '&');
    if (p) {
      p++;
    }
  }
  return NULL;
}

/**
 * Set up the handler. See pfodWebHandler.h.
 */
void pfodWebHandler_init(const char *version, handle_mainMenuFnPtr fnPtr) {
  webParser.setVersion(version);
  handle_mainMenuPtr = fnPtr;
  webParser.connect(&httpCapture); // connect parser to capture output
}

/**
 * Handle one request. See pfodWebHandler.h.
 */
pfodWebResponse pfodWebHandler_handle(const char *method, const char *uri, char *query) {
  pfodWebResponse response = {"200 OK", false, "", 0};
  bool isPfodWeb = (strcmp(uri, "/pfodWeb") == 0) || (strcmp(uri, "/pfodWeb.html") == 0);

  if (isPfodWeb && (strcmp(method, "OPTIONS") == 0)) { // handleCORS()
    response.corsPreflight = true;
    return response;
  }
  if (!isPfodWeb || (strcmp(method, "GET") != 0)) { // handleNotFound()
    response.status = "404 Not Found";
    response.body = FILE_NOT_FOUND;
    response.bodyLen = sizeof(FILE_NOT_FOUND) - 1;
    return response;
  }
  char *cmd = query ? findCmdArg(query) : NULL;
  if (!cmd) { // the guide's serverFromLittleFS == false reply, returnFail(FS_NOT_USED_ERROR)
    response.status = "500 Internal Server Error";
    response.body = FS_NOT_USED_ERROR;
    response.bodyLen = sizeof(FS_NOT_USED_ERROR) - 1;
    return response;
  }
  // handle_pfodWeb()
  urlDecode(cmd);
  char *cmdStr = trim(cmd);
  httpCapture.clear();
  httpCapture.print(cmdStr);
  handle_mainMenuPtr(webParser); // capture parser output as json/text
  if (httpCapture.length() == 0) {
    httpCapture.print(" ");
  }
  response.body = httpCapture.c_str(); // valid until the next call clears httpCapture
  response.bodyLen = httpCapture.length();
  return response;
}
