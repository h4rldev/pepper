/***********************************/

#include <assert.h>
#include <errno.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <htils/arena.h>
#include <htils/basictypes.h>
#include <htils/darray.h>
#include <htils/string.h>
#include <htils/thread.h>

#include <pepper.h>

/***********************************/

/** @brief Minimal loopback HTTP server fixture. */
typedef struct test_server {
  i32 listen_fd;              /**< Listening socket. */
  u16 port;                   /**< Bound loopback port. */
  atomic_int stop;            /**< Set to stop the accept loop. */
  atomic_int requests;        /**< Accepted request count. */
  atomic_int header_seen;     /**< Set when X-Test: client arrives. */
  atomic_int echo_post_seen;  /**< Set when POST /echo arrives. */
  atomic_int echo_put_seen;   /**< Set when PUT /echo arrives. */
  htils_thread_t thread;      /**< Server thread. */
  cstr url_hello[96];         /**< URL for the hello route. */
  cstr url_echo[96];          /**< URL for the echo route. */
  cstr url_empty[96];         /**< URL for the empty route. */
  cstr url_missing[96];       /**< URL for the missing route. */
  cstr url_bad[96];           /**< URL for the malformed header route. */
  cstr url_hang[96];          /**< URL for the hanging route. */
  cstr url_redirect[96];      /**< URL for the redirect route. */
  cstr url_redirect_loop[96]; /**< URL for the redirect loop route. */
  cstr url_redirect_ftp[96];  /**< URL for the FTP redirect route. */
  cstr url_gzip[96];          /**< URL for the gzip route. */
  cstr url_bad_gzip[96];      /**< URL for the malformed gzip route. */
  cstr url_deflate[96];       /**< URL for the deflate route. */
  cstr url_brotli[96];        /**< URL for the brotli route. */
  cstr url_zstd[96];          /**< URL for the zstd route. */
  cstr url_bad_deflate[96];   /**< URL for the malformed deflate route. */
  cstr url_bad_brotli[96];    /**< URL for the malformed brotli route. */
  cstr url_bad_zstd[96];      /**< URL for the malformed zstd route. */
} test_server_t;

/** @brief Fixed gzip-compressed "decoded pepper". */
static const u8 gzip_body[] = {
    0x1f, 0x8b, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0xff, 0x4b, 0x49,
    0x4d, 0xce, 0x4f, 0x49, 0x4d, 0x51, 0x28, 0x48, 0x2d, 0x28, 0x48, 0x2d,
    0x02, 0x00, 0x40, 0x89, 0xad, 0x5d, 0x0e, 0x00, 0x00, 0x00,
};

/** @brief Fixed malformed bytes for all compressed encodings. */
static const u8 bad_encoded_body[] = {0x00, 0x01, 0x02, 0x03};

/** @brief Fixed zlib-compressed "decoded pepper". */
static const u8 deflate_body[] = {
    0x78, 0xda, 0x4b, 0x49, 0x4d, 0xce, 0x4f, 0x49, 0x4d, 0x51, 0x28,
    0x48, 0x2d, 0x28, 0x48, 0x2d, 0x02, 0x00, 0x28, 0x6a, 0x05, 0x75,
};

/** @brief Fixed brotli-compressed "decoded pepper". */
static const u8 brotli_body[] = {
    0x8f, 0x06, 0x80, 0x64, 0x65, 0x63, 0x6f, 0x64, 0x65,
    0x64, 0x20, 0x70, 0x65, 0x70, 0x70, 0x65, 0x72, 0x03,
};

/** @brief Fixed zstd-compressed "decoded pepper". */
static const u8 zstd_body[] = {
    0x28, 0xb5, 0x2f, 0xfd, 0x00, 0x58, 0x71, 0x00, 0x00, 0x64, 0x65, 0x63,
    0x6f, 0x64, 0x65, 0x64, 0x20, 0x70, 0x65, 0x70, 0x70, 0x65, 0x72,
};

//
//
//

/**
 * @brief Send all bytes on a connected socket.
 *
 * @param fd Connected socket.
 * @param data Bytes to send.
 * @param size Number of bytes.
 *
 * @return True when all bytes were sent.
 */
static b32 send_all(i32 fd, const u8 *data, size_t size) {
  size_t sent = 0;
  while (sent < size) {
    ssize_t written = send(fd, data + sent, size - sent, 0);
    if (written < 0) {
      if (errno == EINTR)
        continue;
      return false;
    }

    if (written == 0)
      return false;

    sent += (size_t)written;
  }

  return true;
}

//
//
//

/**
 * @brief Send a literal text response.
 *
 * @param fd Connected socket.
 * @param text Null-terminated text.
 *
 * @return True when all bytes were sent.
 */
static b32 send_text(i32 fd, const cstr *text) {
  return send_all(fd, (const u8 *)text, strlen(text));
}

//
//
//

/**
 * @brief Send a 200 response with a fixed encoded body.
 *
 * @param fd Connected socket.
 * @param encoding Content-Encoding header value.
 * @param body Encoded response bytes.
 * @param size Number of encoded bytes.
 *
 * @return True when all bytes were sent.
 */
static b32 send_encoded(i32 fd, const cstr *encoding, const u8 *body,
                        size_t size) {
  cstr response[256];
  i32 length = snprintf(response, sizeof(response),
                        "HTTP/1.1 200 OK\r\n"
                        "Content-Encoding: %s\r\n"
                        "Content-Length: %zu\r\n"
                        "Connection: close\r\n"
                        "\r\n",
                        encoding, size);
  if (length <= 0 || (size_t)length >= sizeof(response))
    return false;

  if (!send_text(fd, response))
    return false;

  return send_all(fd, body, size);
}

//
//
//

/**
 * @brief Extract Content-Length from a request header block.
 *
 * @param headers Start of the request bytes.
 * @param header_len Bytes before the blank line.
 *
 * @return Parsed Content-Length, or zero when absent.
 */
static size_t request_content_length(const cstr *headers, size_t header_len) {
  const cstr *line = headers;
  const cstr *end = headers + header_len;
  while (line < end) {
    const cstr *line_end = strstr(line, "\r\n");
    if (!line_end || line_end > end)
      break;

    size_t len = (size_t)(line_end - line);
    if (len >= 15 && strncasecmp(line, "Content-Length:", 15) == 0)
      return (size_t)strtoul(line + 15, null, 10);

    line = line_end + 2;
  }

  return 0;
}

//
//
//

/**
 * @brief Read one HTTP request from a connected socket.
 *
 * @param fd Connected client socket.
 * @param buf Request buffer.
 * @param cap Buffer capacity.
 * @param body_size Receives the parsed body size.
 *
 * @return True when the headers and full body arrived.
 */
static b32 server_read_request(i32 fd, cstr *buf, size_t cap,
                               size_t *body_size) {
  size_t used = 0;
  const cstr *header_end = null;
  while (used + 1u < cap) {
    ssize_t got = recv(fd, buf + used, cap - 1u - used, 0);
    if (got <= 0)
      return false;

    used += (size_t)got;
    buf[used] = '\0';
    header_end = strstr(buf, "\r\n\r\n");
    if (header_end)
      break;
  }

  if (!header_end)
    return false;

  size_t header_bytes = (size_t)(header_end - buf);
  size_t header_total = header_bytes + 4u;
  size_t content_len = request_content_length(buf, header_bytes);
  if (header_total + content_len + 1u > cap)
    return false;

  while (used < header_total + content_len) {
    ssize_t got = recv(fd, buf + used, cap - 1u - used, 0);
    if (got <= 0)
      return false;
    used += (size_t)got;
    buf[used] = '\0';
  }

  *body_size = content_len;
  return true;
}

//
//
//

/**
 * @brief Serve one accepted HTTP connection.
 *
 * @param server Server fixture.
 * @param fd Connected client socket.
 */
static void server_handle(test_server_t *server, i32 fd) {
  atomic_fetch_add(&server->requests, 1);
  cstr request[8192];
  size_t body_size = 0;
  if (!server_read_request(fd, request, sizeof(request), &body_size))
    return;

  if (strstr(request, "\r\nX-Test: client\r\n") != null)
    atomic_store(&server->header_seen, 1);

  const cstr *body = strstr(request, "\r\n\r\n");
  if (!body)
    return;

  body += 4;
  if (strncmp(request, "GET /hello ", 11) == 0) {
    const cstr response[] = "HTTP/1.1 200 OK\r\n"
                            "Content-Length: 12\r\n"
                            "X-Test: yes\r\n"
                            "X-Multi: one\r\n"
                            "X-Dup: a\r\n"
                            "X-Dup: b\r\n"
                            "X-Empty:\r\n"
                            "Connection: close\r\n"
                            "\r\n";
    if (send_text(fd, response))
      send_all(fd, (const u8 *)"hello pepper", 12);
    return;
  }

  if (strncmp(request, "GET /empty ", 11) == 0) {
    const cstr response[] = "HTTP/1.1 204 No Content\r\n"
                            "Content-Length: 0\r\n"
                            "Connection: close\r\n"
                            "\r\n";
    send_text(fd, response);
    return;
  }

  if (strncmp(request, "GET /missing ", 13) == 0) {
    const cstr response[] = "HTTP/1.1 404 Not Found\r\n"
                            "Content-Length: 7\r\n"
                            "Connection: close\r\n"
                            "\r\n"
                            "missing";
    send_text(fd, response);
    return;
  }

  if (strncmp(request, "GET /redirect ", 14) == 0) {
    const cstr response[] = "HTTP/1.1 302 Found\r\n"
                            "Location: /hello\r\n"
                            "Content-Length: 13\r\n"
                            "X-Redirect: yes\r\n"
                            "Connection: close\r\n"
                            "\r\n"
                            "redirect-body";
    send_text(fd, response);
    return;
  }

  if (strncmp(request, "GET /redirect-loop ", 19) == 0) {
    const cstr response[] = "HTTP/1.1 302 Found\r\n"
                            "Location: /redirect-loop\r\n"
                            "Content-Length: 0\r\n"
                            "Connection: close\r\n"
                            "\r\n";
    send_text(fd, response);
    return;
  }

  if (strncmp(request, "GET /redirect-ftp ", 18) == 0) {
    const cstr response[] = "HTTP/1.1 302 Found\r\n"
                            "Location: ftp://127.0.0.1/file\r\n"
                            "Content-Length: 0\r\n"
                            "Connection: close\r\n"
                            "\r\n";
    send_text(fd, response);
    return;
  }

  if (strncmp(request, "GET /gzip ", 10) == 0) {
    send_encoded(fd, "gzip", gzip_body, sizeof(gzip_body));
    return;
  }

  if (strncmp(request, "GET /malformed-gzip ", 20) == 0) {
    send_encoded(fd, "gzip", bad_encoded_body, sizeof(bad_encoded_body));
    return;
  }

  if (strncmp(request, "GET /malformed-deflate ", 23) == 0) {
    send_encoded(fd, "deflate", bad_encoded_body, sizeof(bad_encoded_body));
    return;
  }

  if (strncmp(request, "GET /malformed-brotli ", 22) == 0) {
    send_encoded(fd, "br", bad_encoded_body, sizeof(bad_encoded_body));
    return;
  }

  if (strncmp(request, "GET /malformed-zstd ", 20) == 0) {
    send_encoded(fd, "zstd", bad_encoded_body, sizeof(bad_encoded_body));
    return;
  }

  if (strncmp(request, "GET /deflate ", 13) == 0) {
    send_encoded(fd, "deflate", deflate_body, sizeof(deflate_body));
    return;
  }

  if (strncmp(request, "GET /brotli ", 12) == 0) {
    send_encoded(fd, "br", brotli_body, sizeof(brotli_body));
    return;
  }

  if (strncmp(request, "GET /zstd ", 10) == 0) {
    send_encoded(fd, "zstd", zstd_body, sizeof(zstd_body));
    return;
  }

  if (strncmp(request, "GET /bad-header ", 16) == 0) {
    const cstr response[] = "HTTP/1.1 200 OK\r\n"
                            "BadHeaderNoColon\r\n"
                            "Content-Length: 0\r\n"
                            "Connection: close\r\n"
                            "\r\n";
    send_text(fd, response);
    return;
  }

  if (strncmp(request, "GET /hang ", 10) == 0) {
    while (!atomic_load(&server->stop))
      poll(null, 0, 20);

    return;
  }

  if (strncmp(request, "POST /echo ", 11) == 0 ||
      strncmp(request, "PUT /echo ", 10) == 0) {
    if (strncmp(request, "POST ", 5) == 0)
      atomic_store(&server->echo_post_seen, 1);
    else
      atomic_store(&server->echo_put_seen, 1);

    cstr response[256];
    i32 length = snprintf(response, sizeof(response),
                          "HTTP/1.1 201 Created\r\n"
                          "Content-Length: %zu\r\n"
                          "X-Echo: yes\r\n"
                          "Connection: close\r\n"
                          "\r\n",
                          body_size);

    if (length > 0 && (size_t)length < sizeof(response) &&
        send_text(fd, response))
      send_all(fd, (const u8 *)body, body_size);

    return;
  }

  const cstr missing[] = "HTTP/1.1 404 Not Found\r\n"
                         "Content-Length: 0\r\n"
                         "Connection: close\r\n"
                         "\r\n";
  send_text(fd, missing);
}

//
//
//

/**
 * @brief Accept and serve requests until stopped.
 *
 * @param arg The @ref test_server_t to run.
 */
static void server_thread(void *arg) {
  test_server_t *server = arg;
  while (!atomic_load(&server->stop)) {
    struct pollfd pfd = {.fd = server->listen_fd, .events = POLLIN};
    i32 ready = poll(&pfd, 1, 20);
    if (ready <= 0)
      continue;

    i32 fd = accept(server->listen_fd, null, null);
    if (fd < 0)
      continue;

    if (atomic_load(&server->stop)) {
      close(fd);
      break;
    }

    server_handle(server, fd);
    close(fd);
  }
}

//
//
//

/**
 * @brief Start a loopback test server.
 *
 * @param server Zeroed server state to initialize.
 */
static void server_start(test_server_t *server) {
  memset(server, 0, sizeof(*server));
  atomic_init(&server->stop, 0);
  atomic_init(&server->requests, 0);
  atomic_init(&server->header_seen, 0);
  atomic_init(&server->echo_post_seen, 0);
  atomic_init(&server->echo_put_seen, 0);

  i32 fd = socket(AF_INET, SOCK_STREAM, 0);
  assert(fd >= 0);
  i32 enable = 1;
  assert(setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(enable)) ==
         0);
  struct sockaddr_in address = {
      .sin_family = AF_INET,
      .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
      .sin_port = 0,
  };

  assert(bind(fd, (const struct sockaddr *)&address, sizeof(address)) == 0);
  assert(listen(fd, 8) == 0);
  socklen_t address_size = sizeof(address);
  assert(getsockname(fd, (struct sockaddr *)&address, &address_size) == 0);
  server->listen_fd = fd;
  server->port = ntohs(address.sin_port);

  assert(snprintf(server->url_hello, sizeof(server->url_hello),
                  "http://127.0.0.1:%u/hello", (u32)server->port) > 0);
  assert(snprintf(server->url_echo, sizeof(server->url_echo),
                  "http://127.0.0.1:%u/echo", (u32)server->port) > 0);
  assert(snprintf(server->url_empty, sizeof(server->url_empty),
                  "http://127.0.0.1:%u/empty", (u32)server->port) > 0);
  assert(snprintf(server->url_missing, sizeof(server->url_missing),
                  "http://127.0.0.1:%u/missing", (u32)server->port) > 0);
  assert(snprintf(server->url_bad, sizeof(server->url_bad),
                  "http://127.0.0.1:%u/bad-header", (u32)server->port) > 0);
  assert(snprintf(server->url_hang, sizeof(server->url_hang),
                  "http://127.0.0.1:%u/hang", (u32)server->port) > 0);
  assert(snprintf(server->url_redirect, sizeof(server->url_redirect),
                  "http://127.0.0.1:%u/redirect", (u32)server->port) > 0);
  assert(snprintf(server->url_redirect_loop, sizeof(server->url_redirect_loop),
                  "http://127.0.0.1:%u/redirect-loop", (u32)server->port) > 0);
  assert(snprintf(server->url_redirect_ftp, sizeof(server->url_redirect_ftp),
                  "http://127.0.0.1:%u/redirect-ftp", (u32)server->port) > 0);
  assert(snprintf(server->url_gzip, sizeof(server->url_gzip),
                  "http://127.0.0.1:%u/gzip", (u32)server->port) > 0);
  assert(snprintf(server->url_bad_gzip, sizeof(server->url_bad_gzip),
                  "http://127.0.0.1:%u/malformed-gzip", (u32)server->port) > 0);
  assert(snprintf(server->url_deflate, sizeof(server->url_deflate),
                  "http://127.0.0.1:%u/deflate", (u32)server->port) > 0);
  assert(snprintf(server->url_brotli, sizeof(server->url_brotli),
                  "http://127.0.0.1:%u/brotli", (u32)server->port) > 0);
  assert(snprintf(server->url_zstd, sizeof(server->url_zstd),
                  "http://127.0.0.1:%u/zstd", (u32)server->port) > 0);
  assert(snprintf(server->url_bad_deflate, sizeof(server->url_bad_deflate),
                  "http://127.0.0.1:%u/malformed-deflate",
                  (u32)server->port) > 0);
  assert(snprintf(server->url_bad_brotli, sizeof(server->url_bad_brotli),
                  "http://127.0.0.1:%u/malformed-brotli",
                  (u32)server->port) > 0);
  assert(snprintf(server->url_bad_zstd, sizeof(server->url_bad_zstd),
                  "http://127.0.0.1:%u/malformed-zstd", (u32)server->port) > 0);
  assert(htils_thread_start(&server->thread, server_thread, server));
}

//
//
//

/**
 * @brief Stop and join a loopback test server.
 *
 * @param server Running server.
 */
static void server_stop(test_server_t *server) {
  atomic_store(&server->stop, 1);
  htils_thread_join(&server->thread);
  close(server->listen_fd);
  server->listen_fd = -1;
}

//
//
//

/**
 * @brief Find the first response header with a given name.
 *
 * @param response Parsed response.
 * @param name Case-sensitive header name.
 *
 * @return Matching header, or null.
 */
static const pepper_header_t *find_header(const pepper_response_t *response,
                                          const cstr *name) {
  for (u64 i = 0; i < da_len(response->headers); i++) {
    const pepper_header_t *header = &response->headers[i];
    if (strlen(name) == header->name->len &&
        memcmp(header->name->base, name, header->name->len) == 0)
      return header;
  }

  return null;
}

//
//
//

/**
 * @brief Count response headers with a given name.
 *
 * @param response Parsed response.
 * @param name Case-sensitive header name.
 *
 * @return Number of matches.
 */
static u32 count_header(const pepper_response_t *response, const cstr *name) {
  u32 count = 0;
  for (u64 i = 0; i < da_len(response->headers); i++) {
    const pepper_header_t *header = &response->headers[i];
    if (strlen(name) == header->name->len &&
        memcmp(header->name->base, name, header->name->len) == 0)
      count++;
  }

  return count;
}

//
//
//

/**
 * @brief Assert one response header has an exact value.
 *
 * @param response Parsed response.
 * @param name Header name.
 * @param value Expected header value.
 */
static void check_header(const pepper_response_t *response, const cstr *name,
                         const cstr *value) {
  const pepper_header_t *header = find_header(response, name);
  assert(header != null);
  assert(header->value->len == strlen(value));
  assert(memcmp(header->value->base, value, header->value->len) == 0);
}

//
//
//

/**
 * @brief Assert one encoded response decodes to the expected body.
 *
 * @param arena Response arena.
 * @param url Request URL.
 * @param encoding Expected Content-Encoding value.
 * @param err Error output.
 */
static void check_decoded(arena_t *arena, string *url, const cstr *encoding,
                          string *err) {
  pepper_response_t response;
  pepper_request_t request = {.url = url, .timeout_ms = 2000};
  assert(pepper_request_sync(arena, &request, &response, err));
  assert(response.status_code == 200u);
  check_header(&response, "Content-Encoding", encoding);
  assert(find_header(&response, "Content-Length") != null);
  assert(response.body != null);
  assert(response.body->len == 14u);
  assert(memcmp(response.body->base, "decoded pepper", 14u) == 0);
  assert(response.effective_url != null);
  assert(response.effective_url->len == url->len);
  assert(memcmp(response.effective_url->base, url->base, url->len) == 0);
}

//
//
//

/**
 * @brief Assert one malformed encoded response fails cleanly.
 *
 * @param arena Response arena.
 * @param url Request URL.
 * @param err Error output.
 */
static void check_bad_encoded(arena_t *arena, string *url, string *err) {
  arena_stats_t before = arena_get_stats(arena);
  pepper_response_t response = {.status_code = 999u};
  pepper_request_t request = {.url = url, .timeout_ms = 2000};
  assert(!pepper_request_sync(arena, &request, &response, err));
  assert(err->len > 0u && response.status_code == 0u);
  assert(response.effective_url == null && response.headers == null &&
         response.body == null);
  assert(arena_get_stats(arena).used == before.used);
}

//
//
//

int main(void) {
  signal(SIGPIPE, SIG_IGN);
  alarm(15);

  arena_t *arena = arena_new(MiB(16), MiB(1));
  test_server_t server;
  server_start(&server);

  string err = {0};
  pepper_response_t response;
  string url_hello = {
      .base = (u8 *)server.url_hello,
      .len = strlen(server.url_hello),
  };

  string url_echo = {
      .base = (u8 *)server.url_echo,
      .len = strlen(server.url_echo),
  };

  string url_empty = {
      .base = (u8 *)server.url_empty,
      .len = strlen(server.url_empty),
  };

  string url_missing = {
      .base = (u8 *)server.url_missing,
      .len = strlen(server.url_missing),
  };

  string url_bad = {
      .base = (u8 *)server.url_bad,
      .len = strlen(server.url_bad),
  };

  string url_hang = {
      .base = (u8 *)server.url_hang,
      .len = strlen(server.url_hang),
  };

  string url_redirect = {
      .base = (u8 *)server.url_redirect,
      .len = strlen(server.url_redirect),
  };

  string url_redirect_loop = {
      .base = (u8 *)server.url_redirect_loop,
      .len = strlen(server.url_redirect_loop),
  };

  string url_redirect_ftp = {
      .base = (u8 *)server.url_redirect_ftp,
      .len = strlen(server.url_redirect_ftp),
  };
  string url_gzip = {
      .base = (u8 *)server.url_gzip,
      .len = strlen(server.url_gzip),
  };

  string url_bad_gzip = {
      .base = (u8 *)server.url_bad_gzip,
      .len = strlen(server.url_bad_gzip),
  };

  string url_deflate = {
      .base = (u8 *)server.url_deflate,
      .len = strlen(server.url_deflate),
  };

  string url_brotli = {
      .base = (u8 *)server.url_brotli,
      .len = strlen(server.url_brotli),
  };

  string url_zstd = {
      .base = (u8 *)server.url_zstd,
      .len = strlen(server.url_zstd),
  };

  string url_bad_deflate = {
      .base = (u8 *)server.url_bad_deflate,
      .len = strlen(server.url_bad_deflate),
  };

  string url_bad_brotli = {
      .base = (u8 *)server.url_bad_brotli,
      .len = strlen(server.url_bad_brotli),
  };

  string url_bad_zstd = {
      .base = (u8 *)server.url_bad_zstd,
      .len = strlen(server.url_bad_zstd),
  };

  u8 x_test_name[] = "X-Test";
  u8 client_value[] = "client";
  pepper_request_header_t client_header = {
      .name = string_slice_from_cstr(x_test_name, sizeof(x_test_name) - 1u),
      .value = string_slice_from_cstr(client_value, sizeof(client_value) - 1u),
  };

  pepper_request_header_t *headers = null;
  da_new(arena, headers, 4);
  da_append(arena, headers, client_header);
  pepper_request_t hello = {
      .url = &url_hello,
      .headers = headers,
      .timeout_ms = 2000,
  };

  assert(pepper_request_sync(arena, &hello, &response, &err));
  assert(err.len == 0);
  assert(response.status_code == 200u);
  assert(atomic_load(&server.header_seen));
  check_header(&response, "X-Test", "yes");
  check_header(&response, "X-Multi", "one");
  check_header(&response, "X-Empty", "");
  assert(count_header(&response, "X-Dup") == 2u);
  assert(response.body != null);
  assert(response.body->len == 12u);
  assert(memcmp(response.body->base, "hello pepper", 12u) == 0);
  assert(response.effective_url != null);
  assert(response.effective_url->len == url_hello.len);
  assert(memcmp(response.effective_url->base, url_hello.base, url_hello.len) ==
         0);
  assert(response.effective_url->base[response.effective_url->len] == '\0');

  check_decoded(arena, &url_gzip, "gzip", &err);
  check_decoded(arena, &url_deflate, "deflate", &err);
  check_decoded(arena, &url_brotli, "br", &err);
  check_decoded(arena, &url_zstd, "zstd", &err);

  arena_stats_t before_gzip_fail = arena_get_stats(arena);
  pepper_response_t gzip_failed = {.status_code = 999u};
  pepper_request_t bad_gzip_req = {.url = &url_bad_gzip, .timeout_ms = 2000};
  assert(!pepper_request_sync(arena, &bad_gzip_req, &gzip_failed, &err));
  assert(err.len > 0u && gzip_failed.status_code == 0u);
  assert(gzip_failed.effective_url == null && gzip_failed.headers == null &&
         gzip_failed.body == null);
  assert(arena_get_stats(arena).used == before_gzip_fail.used);

  check_bad_encoded(arena, &url_bad_gzip, &err);
  check_bad_encoded(arena, &url_bad_deflate, &err);
  check_bad_encoded(arena, &url_bad_brotli, &err);
  check_bad_encoded(arena, &url_bad_zstd, &err);

  pepper_response_t empty;
  pepper_request_t empty_req = {.url = &url_empty, .timeout_ms = 2000};
  assert(pepper_request_sync(arena, &empty_req, &empty, &err));
  assert(empty.status_code == 204u);
  assert(empty.body == null);

  pepper_response_t missing;
  pepper_request_t missing_req = {.url = &url_missing, .timeout_ms = 2000};
  assert(pepper_request_sync(arena, &missing_req, &missing, &err));
  assert(missing.status_code == 404u);
  assert(missing.body != null);
  assert(missing.body->len == 7u);
  assert(memcmp(missing.body->base, "missing", 7u) == 0);

  pepper_response_t redirect_off;
  pepper_request_t redirect_default = {.url = &url_redirect,
                                       .timeout_ms = 2000};
  assert(pepper_request_sync(arena, &redirect_default, &redirect_off, &err));
  assert(redirect_off.status_code == 302u);
  check_header(&redirect_off, "Location", "/hello");
  check_header(&redirect_off, "X-Redirect", "yes");
  assert(redirect_off.body != null && redirect_off.body->len == 13u);
  assert(memcmp(redirect_off.body->base, "redirect-body", 13u) == 0);
  assert(redirect_off.effective_url != null);
  assert(redirect_off.effective_url->len == url_redirect.len);
  assert(memcmp(redirect_off.effective_url->base, url_redirect.base,
                url_redirect.len) == 0);

  pepper_response_t redirect_on;
  pepper_request_t redirect_follow = {
      .url = &url_redirect, .follow_redirects = true, .timeout_ms = 2000};
  assert(pepper_request_sync(arena, &redirect_follow, &redirect_on, &err));
  assert(redirect_on.status_code == 200u);
  check_header(&redirect_on, "X-Test", "yes");
  assert(find_header(&redirect_on, "Location") == null);
  assert(find_header(&redirect_on, "X-Redirect") == null);
  assert(redirect_on.body != null && redirect_on.body->len == 12u);
  assert(memcmp(redirect_on.body->base, "hello pepper", 12u) == 0);
  assert(redirect_on.effective_url != null);
  assert(redirect_on.effective_url->len == url_hello.len);
  assert(memcmp(redirect_on.effective_url->base, url_hello.base,
                url_hello.len) == 0);

  arena_stats_t before_redirect_fail = arena_get_stats(arena);
  pepper_response_t redirect_failed = {.status_code = 999u};
  pepper_request_t loop_req = {
      .url = &url_redirect_loop, .follow_redirects = true, .timeout_ms = 2000};
  assert(!pepper_request_sync(arena, &loop_req, &redirect_failed, &err));
  assert(err.len > 0u && redirect_failed.status_code == 0u);
  assert(redirect_failed.effective_url == null &&
         redirect_failed.headers == null && redirect_failed.body == null);
  assert(arena_get_stats(arena).used == before_redirect_fail.used);

  redirect_failed = (pepper_response_t){.status_code = 999u};
  pepper_request_t ftp_req = {
      .url = &url_redirect_ftp, .follow_redirects = true, .timeout_ms = 2000};
  assert(!pepper_request_sync(arena, &ftp_req, &redirect_failed, &err));
  assert(err.len > 0u && redirect_failed.status_code == 0u);
  assert(redirect_failed.effective_url == null &&
         redirect_failed.headers == null && redirect_failed.body == null);
  assert(arena_get_stats(arena).used == before_redirect_fail.used);

  u8 payload_bytes[] = "payload-123";
  string payload = {.base = payload_bytes, .len = sizeof(payload_bytes) - 1u};
  pepper_response_t echoed;
  pepper_request_t post = {
      .method = PEPPER_METHOD_POST,
      .url = &url_echo,
      .headers = headers,
      .body = &payload,
      .timeout_ms = 2000,
  };

  assert(pepper_request_sync(arena, &post, &echoed, &err));
  assert(echoed.status_code == 201u);
  check_header(&echoed, "X-Echo", "yes");
  assert(echoed.body != null);
  assert(echoed.body->len == 11u);
  assert(memcmp(echoed.body->base, payload_bytes, 11u) == 0);
  assert(atomic_load(&server.echo_post_seen));

  pepper_response_t put_res;
  pepper_request_t put = {
      .method = PEPPER_METHOD_PUT,
      .url = &url_echo,
      .body = &payload,
      .timeout_ms = 2000,
  };

  assert(pepper_request_sync(arena, &put, &put_res, &err));
  assert(put_res.status_code == 201u);
  assert(put_res.body != null);
  assert(put_res.body->len == 11u);
  assert(memcmp(put_res.body->base, payload_bytes, 11u) == 0);
  assert(atomic_load(&server.echo_put_seen));

  pepper_response_t custom_res;
  pepper_request_t custom = {
      .method = PEPPER_METHOD_CUSTOM,
      .custom_method = "POST",
      .url = &url_echo,
      .body = &payload,
      .timeout_ms = 2000,
  };
  assert(pepper_request_sync(arena, &custom, &custom_res, &err));
  assert(custom_res.status_code == 201u);
  check_header(&custom_res, "X-Echo", "yes");
  assert(custom_res.body != null);
  assert(custom_res.body->len == 11u);
  assert(memcmp(custom_res.body->base, payload_bytes, 11u) == 0);

  u8 bad_url_bytes[] = "ftp://example.com/file";
  u8 spaced_url_bytes[] = "http://example.com/ path";
  string bad_url = {
      .base = bad_url_bytes,
      .len = sizeof(bad_url_bytes) - 1u,
  };

  string spaced_url = {
      .base = spaced_url_bytes,
      .len = sizeof(spaced_url_bytes) - 1u,
  };

  u8 bad_name[] = "Bad Name";
  u8 bad_value[] = "x";
  u8 inject_name[] = "X-Test";
  u8 inject_value[] = "x\r\nInjected: y";
  pepper_request_header_t *bad_headers = null;
  da_new(arena, bad_headers, 1);
  pepper_request_header_t bad_header = {
      .name = string_slice_from_cstr(bad_name, sizeof(bad_name) - 1u),
      .value = string_slice_from_cstr(bad_value, sizeof(bad_value) - 1u),
  };

  da_append(arena, bad_headers, bad_header);
  string missing_body = {.base = null, .len = 4};

  arena_stats_t before = arena_get_stats(arena);
  pepper_response_t failed = {.status_code = 999u};
  assert(!pepper_request_sync(arena, null, &failed, &err));
  assert(err.len > 0u && failed.status_code == 0u);
  assert(failed.effective_url == null);
  assert(!pepper_request_sync(arena, &hello, null, &err));
  assert(err.len > 0u);

  pepper_request_t bad = {.url = &bad_url};
  assert(!pepper_request_sync(arena, &bad, &failed, &err));
  assert(err.len > 0u && failed.status_code == 0u);
  bad.url = &spaced_url;
  assert(!pepper_request_sync(arena, &bad, &failed, &err));
  bad.url = &url_hello;
  bad.method = PEPPER_METHOD_CUSTOM;
  bad.custom_method = "GET POST";
  assert(!pepper_request_sync(arena, &bad, &failed, &err));
  bad.custom_method = "";
  assert(!pepper_request_sync(arena, &bad, &failed, &err));
  bad.custom_method = null;
  assert(!pepper_request_sync(arena, &bad, &failed, &err));
  bad.method = PEPPER_METHOD_GET;
  bad.custom_method = "GET";
  assert(!pepper_request_sync(arena, &bad, &failed, &err));
  bad.custom_method = null;
  bad.method = (pepper_method_t)99;
  assert(!pepper_request_sync(arena, &bad, &failed, &err));
  bad.method = PEPPER_METHOD_GET;
  bad.headers = bad_headers;
  assert(!pepper_request_sync(arena, &bad, &failed, &err));
  pepper_request_header_t injected_header = {
      .name = string_slice_from_cstr(inject_name, sizeof(inject_name) - 1u),
      .value = string_slice_from_cstr(inject_value, sizeof(inject_value) - 1u),
  };

  da_remove_at(bad_headers, 0);
  da_insert(arena, bad_headers, 0, injected_header);
  assert(!pepper_request_sync(arena, &bad, &failed, &err));
  bad.headers = null;
  bad.body = &missing_body;
  assert(!pepper_request_sync(arena, &bad, &failed, &err));
  assert(arena_get_stats(arena).used == before.used);

  before = arena_get_stats(arena);
  pepper_request_t bad_response = {.url = &url_bad, .timeout_ms = 2000};
  failed = (pepper_response_t){.status_code = 999u};
  assert(!pepper_request_sync(arena, &bad_response, &failed, &err));
  assert(err.len > 0u && failed.status_code == 0u);
  assert(failed.effective_url == null && failed.headers == null &&
         failed.body == null);
  assert(arena_get_stats(arena).used == before.used);

  pepper_request_t hang = {.url = &url_hang, .timeout_ms = 60};
  failed = (pepper_response_t){.status_code = 999u};
  assert(!pepper_request_sync(arena, &hang, &failed, &err));
  assert(err.len > 0u && failed.status_code == 0u);
  assert(failed.effective_url == null && failed.headers == null &&
         failed.body == null);
  assert(arena_get_stats(arena).used == before.used);

  server_stop(&server);
  arena_free(arena);
  return 0;
}
