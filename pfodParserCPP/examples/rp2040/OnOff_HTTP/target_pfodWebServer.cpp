/*
 * (c)2014-2026 Forward Computing and Control Pty. Ltd.
 * NSW Australia, www.forward.com.au
 * This code is not warranted to be fit for any purpose. You may only use it at your own risk.
 * This code may be freely used for both private and commercial use
 * Provided this copyright is maintained.
 */
/*
 * target_pfodWebServer.cpp -- see target_pfodWebServer.h. The SAME file in esp32/OnOff_HTTP
 * and rp2040/OnOff_HTTP.
 *
 * A small HTTP/1.1 server on lwIP's raw TCP API (as the pico-examples picow_tcp_server),
 * one request per connection ("Connection: close"), up to MAX_CONNECTIONS at once.
 * The lwIP callbacks (onAccept(), onRecv(), onSent(), onPoll(), onErr()) only collect each
 * request and send its reply. handle_pfodWebServer(), from loop(), runs each complete
 * request through pfodWebHandler_handle(), so the menu handler runs in loop(), as with the
 * Arduino WebServer's handleClient().
 *
 * The only platform difference is how lwIP is run and locked:
 *  - ESP-IDF (ESP32): lwIP runs in its own task, so handle_pfodWebServer() and
 *    start_pfodWebServer() hold the lwIP core lock (LOCK_TCPIP_CORE(),
 *    CONFIG_LWIP_TCPIP_CORE_LOCKING) while they use lwIP and the connection table, which
 *    the callbacks use from that task.
 *  - Pico SDK (Pico W / 2 W, pico_cyw43_arch_lwip_poll): lwIP runs when
 *    handle_pfodWebServer() calls cyw43_arch_poll(), which calls the callbacks, so
 *    everything is in loop(); cyw43_arch_lwip_begin() / end() are the lock.
 */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "target_pfodWebServer.h"
#include "pfodWebHandler.h"
#include "lwip/tcp.h"

#if defined(ESP_PLATFORM) // ESP-IDF
#include "lwip/tcpip.h"
#define PFOD_LWIP_BEGIN() LOCK_TCPIP_CORE()
#define PFOD_LWIP_END() UNLOCK_TCPIP_CORE()
#define PFOD_LWIP_POLL() // lwIP runs in its own task
#else // Pico SDK, pico_cyw43_arch_lwip_poll
#include "pico/cyw43_arch.h"
#define PFOD_LWIP_BEGIN() cyw43_arch_lwip_begin()
#define PFOD_LWIP_END() cyw43_arch_lwip_end()
#define PFOD_LWIP_POLL() cyw43_arch_poll()
#endif

static const uint16_t HTTP_PORT = 80;
static const size_t MAX_REQUEST_LEN = 1024; // request line + headers, a pfod cmd is < 255 bytes
static const uint8_t MAX_CONNECTIONS = 4;   // also the listen backlog
static const uint8_t POLL_INTERVAL = 4;     // lwIP tcp_poll() units of 0.5 sec, so 2 sec
static const uint8_t MAX_IDLE_POLLS = 5;    // close a connection idle for 10 sec

static struct tcp_pcb *serverPcb = NULL;

// one connection's state, a slot in connections[], used while pcb != NULL
struct HttpConnection {
  struct tcp_pcb *pcb;
  char request[MAX_REQUEST_LEN + 1]; // the request as received, null terminated
  size_t requestLen;
  bool requestComplete; // the request line and headers have all arrived, for handle_pfodWebServer()
  char *response;       // the whole reply, headers and body, malloc'ed, NULL until there is one
  size_t responseLen;
  size_t responseSent;  // bytes passed to tcp_write()
  size_t responseAcked; // bytes the client has acknowledged
  uint8_t idlePolls;
};
static HttpConnection connections[MAX_CONNECTIONS];

/**
 * Free a connection's slot and reply.
 * @param conn the connection
 */
static void freeConnection(HttpConnection *conn) {
  free(conn->response);
  memset(conn, 0, sizeof(*conn)); // pcb = NULL marks the slot free
}

/**
 * Close the connection and free its slot.
 * @param conn the connection
 * @return ERR_OK, or ERR_ABRT if tcp_close() failed and the connection was aborted
 */
static err_t closeConnection(HttpConnection *conn) {
  struct tcp_pcb *pcb = conn->pcb;
  tcp_arg(pcb, NULL);
  tcp_recv(pcb, NULL);
  tcp_sent(pcb, NULL);
  tcp_poll(pcb, NULL, 0);
  tcp_err(pcb, NULL);
  freeConnection(conn);
  if (tcp_close(pcb) != ERR_OK) {
    tcp_abort(pcb);
    return ERR_ABRT;
  }
  return ERR_OK;
}

/**
 * Pass as much of the reply to lwIP as its send buffer takes. The rest is sent from
 * onSent() / onPoll() as the client acknowledges.
 * @param conn the connection
 */
static void sendMore(HttpConnection *conn) {
  size_t remaining = conn->responseLen - conn->responseSent;
  size_t space = tcp_sndbuf(conn->pcb);
  size_t len = (remaining < space) ? remaining : space;
  if (len == 0) {
    return;
  }
  if (tcp_write(conn->pcb, conn->response + conn->responseSent, (u16_t)len, TCP_WRITE_FLAG_COPY) == ERR_OK) {
    conn->responseSent += len;
    tcp_output(conn->pcb);
  }
}

/**
 * Build the reply from pfodWebHandler's response, with the CORS headers, and start
 * sending it.
 * @param conn the connection
 * @param r the response
 */
static void sendResponse(HttpConnection *conn, const pfodWebResponse &r) {
  char header[384];
  int headerLen = snprintf(header, sizeof(header),
                           "HTTP/1.1 %s\r\n"
                           "Content-Type: text/plain\r\n"
                           "%s: %s\r\n"
                           "%s: %s\r\n"
                           "%s: %s\r\n"
                           "%s"
                           "Content-Length: %u\r\n"
                           "Connection: close\r\n"
                           "\r\n",
                           r.status,
                           pfodWebCORSHeaders[0][0], pfodWebCORSHeaders[0][1],
                           pfodWebCORSHeaders[1][0], pfodWebCORSHeaders[1][1],
                           pfodWebCORSHeaders[2][0], pfodWebCORSHeaders[2][1],
                           r.corsPreflight ? "Access-Control-Max-Age: 86400\r\n" : "",
                           (unsigned)r.bodyLen);
  conn->response = (char *)malloc((size_t)headerLen + r.bodyLen);
  if (conn->response == NULL) {
    closeConnection(conn); // out of memory, nothing can be sent
    return;
  }
  memcpy(conn->response, header, (size_t)headerLen);
  memcpy(conn->response + headerLen, r.body, r.bodyLen);
  conn->responseLen = (size_t)headerLen + r.bodyLen;
  conn->responseSent = 0;
  conn->responseAcked = 0;
  sendMore(conn);
}

/**
 * Handle one complete request: split the request line into method, path and query,
 * run it through pfodWebHandler_handle() (which calls the menu handler) and send the reply.
 * Called from handle_pfodWebServer(), i.e. loop().
 * @param conn the connection, conn->request holds the request
 */
static void handleRequest(HttpConnection *conn) {
  // the request line: METHOD URI HTTP/1.x
  char *method = conn->request;
  char *uri = strchr(method, ' ');
  if (!uri) {
    pfodWebResponse badRequest = {"400 Bad Request", false, "", 0};
    sendResponse(conn, badRequest);
    return;
  }
  *uri++ = '\0';
  char *uriEnd = strpbrk(uri, " \r\n");
  if (uriEnd) {
    *uriEnd = '\0';
  }
  char *query = strchr(uri, '?');
  if (query) {
    *query++ = '\0';
  }
  sendResponse(conn, pfodWebHandler_handle(method, uri, query));
}

/**
 * lwIP: data received, or the client closed (p == NULL). Collects the request until the
 * blank line that ends the headers, then marks it complete for handle_pfodWebServer().
 * Request bodies are ignored.
 */
static err_t onRecv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err) {
  HttpConnection *conn = (HttpConnection *)arg;
  if (p == NULL) { // client closed
    return closeConnection(conn);
  }
  if (err != ERR_OK) {
    pbuf_free(p);
    return err;
  }
  conn->idlePolls = 0;
  tcp_recved(pcb, p->tot_len);
  if (!conn->requestComplete) { // still collecting the request
    size_t space = MAX_REQUEST_LEN - conn->requestLen;
    size_t len = (p->tot_len < space) ? p->tot_len : space;
    pbuf_copy_partial(p, conn->request + conn->requestLen, (u16_t)len, 0);
    conn->requestLen += len;
    conn->request[conn->requestLen] = '\0';
    if (strstr(conn->request, "\r\n\r\n")) {
      conn->requestComplete = true; // handle_pfodWebServer() handles it
    } else if (conn->requestLen >= MAX_REQUEST_LEN) {
      conn->requestComplete = true;
      pfodWebResponse tooLarge = {"431 Request Header Fields Too Large", false, "", 0};
      sendResponse(conn, tooLarge);
    }
  }
  pbuf_free(p); // data after the request is ignored
  return ERR_OK;
}

/**
 * lwIP: the client has acknowledged len more bytes. Sends more of the reply, and closes
 * the connection once all of it has been acknowledged.
 */
static err_t onSent(void *arg, struct tcp_pcb *pcb, u16_t len) {
  (void)pcb;
  HttpConnection *conn = (HttpConnection *)arg;
  conn->idlePolls = 0;
  conn->responseAcked += len;
  if (conn->response && (conn->responseAcked >= conn->responseLen)) {
    return closeConnection(conn);
  }
  if (conn->response) {
    sendMore(conn);
  }
  return ERR_OK;
}

/**
 * lwIP: called every POLL_INTERVAL. Retries sending, and closes a connection idle for
 * MAX_IDLE_POLLS intervals.
 */
static err_t onPoll(void *arg, struct tcp_pcb *pcb) {
  (void)pcb;
  HttpConnection *conn = (HttpConnection *)arg;
  if (++conn->idlePolls >= MAX_IDLE_POLLS) {
    return closeConnection(conn);
  }
  if (conn->response) {
    sendMore(conn);
  }
  return ERR_OK;
}

/**
 * lwIP: the connection has been aborted (the pcb is already freed), free the slot.
 */
static void onErr(void *arg, err_t err) {
  (void)err;
  HttpConnection *conn = (HttpConnection *)arg;
  if (conn) {
    freeConnection(conn);
  }
}

/**
 * lwIP: a client has connected. Takes a free connection slot and sets the callbacks,
 * or refuses the connection if all MAX_CONNECTIONS are in use.
 */
static err_t onAccept(void *arg, struct tcp_pcb *pcb, err_t err) {
  (void)arg;
  if ((err != ERR_OK) || (pcb == NULL)) {
    return ERR_VAL;
  }
  HttpConnection *conn = NULL;
  for (uint8_t i = 0; i < MAX_CONNECTIONS; i++) {
    if (connections[i].pcb == NULL) {
      conn = &connections[i];
      break;
    }
  }
  if (conn == NULL) {
    tcp_abort(pcb);
    return ERR_ABRT;
  }
  memset(conn, 0, sizeof(*conn));
  conn->pcb = pcb;
  tcp_arg(pcb, conn);
  tcp_recv(pcb, onRecv);
  tcp_sent(pcb, onSent);
  tcp_poll(pcb, onPoll, POLL_INTERVAL);
  tcp_err(pcb, onErr);
  return ERR_OK;
}

/**
 * Start the server. See target_pfodWebServer.h.
 */
bool start_pfodWebServer(const char *version, handle_mainMenuFnPtr fnPtr) {
  if (serverPcb) {
    return true; // already started
  }
  pfodWebHandler_init(version, fnPtr);

  bool ok = false;
  PFOD_LWIP_BEGIN();
  struct tcp_pcb *pcb = tcp_new_ip_type(IPADDR_TYPE_ANY);
  if (pcb) {
    if (tcp_bind(pcb, IP_ANY_TYPE, HTTP_PORT) != ERR_OK) {
      tcp_close(pcb);
    } else {
      serverPcb = tcp_listen_with_backlog(pcb, MAX_CONNECTIONS); // frees pcb, returns the listening pcb
      if (serverPcb == NULL) {
        tcp_close(pcb);
      } else {
        tcp_accept(serverPcb, onAccept);
        ok = true;
      }
    }
  }
  PFOD_LWIP_END();
  return ok;
}

/**
 * Run lwIP (Pico W), then handle each complete request that has no reply yet.
 * See target_pfodWebServer.h.
 */
void handle_pfodWebServer() {
  PFOD_LWIP_POLL();
  if (serverPcb == NULL) {
    return;
  }
  PFOD_LWIP_BEGIN();
  for (uint8_t i = 0; i < MAX_CONNECTIONS; i++) {
    HttpConnection *conn = &connections[i];
    if (conn->pcb && conn->requestComplete && (conn->response == NULL)) {
      handleRequest(conn); // calls the menu handler, then starts sending the reply
    }
  }
  PFOD_LWIP_END();
}
