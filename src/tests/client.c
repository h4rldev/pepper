/***********************************/

#include <arpa/inet.h>
#include <assert.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

#include <htils/arena.h>
#include <htils/basictypes.h>
#include <htils/darray.h>
#include <htils/string.h>
#include <htils/thread.h>

#include <pepper.h>

/***********************************/

/** @brief Minimal loopback HTTP server fixture for parallel jobs. */
typedef struct test_server {
  i32 listen_fd;          /**< Listening socket. */
  u16 port;               /**< Bound loopback port. */
  atomic_int stop;        /**< Set to stop the accept loop. */
  atomic_int requests;    /**< Accepted request count. */
  atomic_int header_seen; /**< Set when X-Client: pepper arrives. */
  atomic_int both_seen;   /**< Set after both held requests arrive. */
  atomic_int release;     /**< Set to release held responses. */
  atomic_int hang_seen;   /**< Set when the hanging route arrives. */
  i32 hang_fd;            /**< Held socket for the hanging route. */
  i32 held_fd[2];         /**< Accepted held connection sockets. */
  b32 held_one[2];        /**< True when held slot requested /hold/1. */
  u32 held_count;         /**< Number of held requests received. */
  htils_thread_t thread;  /**< Server thread. */
  cstr url_hold1[96];     /**< URL for the first held route. */
  cstr url_hold2[96];     /**< URL for the second held route. */
  cstr url_bad[96];       /**< URL for the malformed header route. */
  cstr url_hang[96];      /**< URL for the hanging route. */
  cstr url_ok[96];        /**< URL for the normal route. */
} test_server_t;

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
 * @brief Send one held response and close its socket.
 *
 * @param fd Connected held socket.
 * @param one True for the /hold/1 response, false for /hold/2.
 */
static void server_send_held(i32 fd, b32 one) {
  const cstr *response;
  if (one)
    response = "HTTP/1.1 200 OK\r\n"
               "Content-Length: 8\r\n"
               "X-Reply: one\r\n"
               "Connection: close\r\n"
               "\r\n"
               "held-one";

  else
    response = "HTTP/1.1 200 OK\r\n"
               "Content-Length: 8\r\n"
               "X-Reply: two\r\n"
               "Connection: close\r\n"
               "\r\n"
               "held-two";

  send_text(fd, response);
}

//
//
//

/**
 * @brief Serve one accepted HTTP connection.
 *
 * @param server Server fixture.
 * @param fd Connected client socket.
 *
 * @return True when the caller must keep @p fd open for a held response.
 */
static b32 server_handle(test_server_t *server, i32 fd) {
  atomic_fetch_add(&server->requests, 1);
  cstr request[8192];
  size_t body_size = 0;
  if (!server_read_request(fd, request, sizeof(request), &body_size))
    return false;

  if (strstr(request, "\r\nX-Client: pepper\r\n") != null)
    atomic_store(&server->header_seen, 1);

  if (strncmp(request, "GET /hang ", 10) == 0) {
    server->hang_fd = fd;
    atomic_store(&server->hang_seen, 1);
    return true;
  }

  if (strncmp(request, "GET /ok ", 8) == 0) {
    const cstr response[] = "HTTP/1.1 200 OK\r\n"
                            "Content-Length: 2\r\n"
                            "Connection: close\r\n"
                            "\r\n"
                            "ok";
    send_text(fd, response);
    return false;
  }

  b32 one = strncmp(request, "GET /hold/1 ", 12) == 0;
  b32 two = strncmp(request, "GET /hold/2 ", 12) == 0;
  if (one || two) {
    assert(server->held_count < 2);
    u32 slot = server->held_count++;
    server->held_fd[slot] = fd;
    server->held_one[slot] = one;
    if (server->held_count < 2)
      return true;

    atomic_store(&server->both_seen, 1);
    while (!atomic_load(&server->release))
      poll(null, 0, 5);

    for (u32 i = 0; i < 2; i++)
      server_send_held(server->held_fd[i], server->held_one[i]);

    close(server->held_fd[0]);
    server->held_fd[0] = -1;
    server->held_fd[1] = -1;
    server->held_count = 0;
    return false;
  }

  if (strncmp(request, "GET /bad-header ", 16) == 0) {
    const cstr response[] = "HTTP/1.1 200 OK\r\n"
                            "BadHeaderNoColon\r\n"
                            "Content-Length: 0\r\n"
                            "Connection: close\r\n"
                            "\r\n";
    send_text(fd, response);
    return false;
  }

  const cstr missing[] = "HTTP/1.1 404 Not Found\r\n"
                         "Content-Length: 0\r\n"
                         "Connection: close\r\n"
                         "\r\n";
  send_text(fd, missing);
  return false;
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

    b32 keep_open = server_handle(server, fd);
    if (!keep_open)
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
  atomic_init(&server->both_seen, 0);
  atomic_init(&server->release, 0);
  atomic_init(&server->hang_seen, 0);
  server->hang_fd = -1;
  server->held_fd[0] = -1;
  server->held_fd[1] = -1;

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

  assert(snprintf(server->url_hold1, sizeof(server->url_hold1),
                  "http://127.0.0.1:%u/hold/1", (u32)server->port) > 0);
  assert(snprintf(server->url_hold2, sizeof(server->url_hold2),
                  "http://127.0.0.1:%u/hold/2", (u32)server->port) > 0);
  assert(snprintf(server->url_bad, sizeof(server->url_bad),
                  "http://127.0.0.1:%u/bad-header", (u32)server->port) > 0);
  assert(snprintf(server->url_hang, sizeof(server->url_hang),
                  "http://127.0.0.1:%u/hang", (u32)server->port) > 0);
  assert(snprintf(server->url_ok, sizeof(server->url_ok),
                  "http://127.0.0.1:%u/ok", (u32)server->port) > 0);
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
  if (server->hang_fd >= 0) {
    close(server->hang_fd);
    server->hang_fd = -1;
  }

  for (u32 i = 0; i < 2; i++)
    if (server->held_fd[i] >= 0) {
      close(server->held_fd[i]);
      server->held_fd[i] = -1;
    }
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
  for (u64 i = 0; i < da_len(response->headers); i++) {
    const pepper_header_t *header = &response->headers[i];
    if (strlen(name) == header->name->len &&
        memcmp(header->name->base, name, header->name->len) == 0) {
      assert(header->value->len == strlen(value));
      assert(memcmp(header->value->base, value, header->value->len) == 0);
      return;
    }
  }

  assert(false);
}

//
//
//

int main(void) {
  signal(SIGPIPE, SIG_IGN);
  alarm(15);

  test_server_t server;
  server_start(&server);

  arena_t *client_arena = arena_new(MiB(1), KiB(64));
  arena_t *response_arena = arena_new(MiB(8), MiB(1));
  arena_t *failed_arena = arena_new(MiB(1), KiB(64));
  arena_t *request_arena = arena_new(MiB(1), KiB(64));
  string err = {0};
  pepper_client_t *client = null;
  assert(pepper_client_new(client_arena, &client, &err));
  assert(client != null);
  assert(err.len == 0);

  string *url1 = string_from_cstr(request_arena, server.url_hold1);
  string *url2 = string_from_cstr(request_arena, server.url_hold2);
  u8 *header_name = arena_alloc(request_arena, u8, 8);
  memcpy(header_name, "X-Client", 8);
  u8 *header_value = arena_alloc(request_arena, u8, 6);
  memcpy(header_value, "pepper", 6);
  pepper_request_header_t *headers = null;
  da_new(request_arena, headers, 1);
  pepper_request_header_t header = {
      .name = string_slice_from_cstr(header_name, 8),
      .value = string_slice_from_cstr(header_value, 6),
  };

  da_append(request_arena, headers, header);
  pepper_request_t req1 = {
      .url = url1,
      .headers = headers,
      .timeout_ms = 2000,
  };

  pepper_request_t req2 = {
      .url = url2,
      .headers = headers,
      .timeout_ms = 2000,
  };

  int user1 = 1;
  int user2 = 2;
  u32 id1 = 0;
  u32 id2 = 0;
  assert(
      pepper_client_submit(client, response_arena, &req1, &user1, &id1, &err));
  assert(id1 != 0u && err.len == 0);
  assert(
      pepper_client_submit(client, response_arena, &req2, &user2, &id2, &err));
  assert(id2 != 0u && id1 != id2 && err.len == 0);
  arena_free(request_arena);

  pepper_completion_t completion;
  while (!atomic_load(&server.both_seen)) {
    pepper_poll_result_t result =
        pepper_client_poll(client, 10u, &completion, &err);
    assert(result == PEPPER_POLL_TIMEOUT);
    assert(err.len == 0);
    assert(completion.id == 0u && !completion.ok);
    assert(completion.response.status_code == 0u);
  }

  assert(pepper_client_poll(client, 0u, &completion, &err) ==
         PEPPER_POLL_TIMEOUT);
  assert(completion.id == 0u && !completion.ok);
  assert(atomic_load(&server.header_seen));

  atomic_store(&server.release, 1);
  u32 seen1 = 0;
  u32 seen2 = 0;
  while (seen1 + seen2 < 2u) {
    pepper_poll_result_t result =
        pepper_client_poll(client, 1000u, &completion, &err);
    assert(result == PEPPER_POLL_COMPLETE);
    assert(err.len == 0);
    assert(completion.ok);
    assert(completion.error.len == 0);
    assert(completion.response.status_code == 200u);
    if (completion.id == id1) {
      assert(seen1 == 0u);
      assert(completion.userdata == &user1);
      check_header(&completion.response, "X-Reply", "one");
      assert(completion.response.body != null);
      assert(completion.response.body->len == 8u);
      assert(memcmp(completion.response.body->base, "held-one", 8u) == 0);
      seen1++;
    } else {
      assert(completion.id == id2);
      assert(seen2 == 0u);
      assert(completion.userdata == &user2);
      check_header(&completion.response, "X-Reply", "two");
      assert(completion.response.body != null);
      assert(completion.response.body->len == 8u);
      assert(memcmp(completion.response.body->base, "held-two", 8u) == 0);
      seen2++;
    }
  }

  assert(pepper_client_poll(client, 0u, &completion, &err) ==
         PEPPER_POLL_TIMEOUT);
  assert(completion.id == 0u && !completion.ok);

  arena_stats_t response_before = arena_get_stats(response_arena);
  pepper_request_t invalid_req = {.url = null};
  u32 invalid_id = 999u;
  assert(!pepper_client_submit(client, response_arena, &invalid_req, null,
                               &invalid_id, &err));
  assert(err.len > 0u && invalid_id == 0u);
  assert(arena_get_stats(response_arena).used == response_before.used);

  arena_stats_t failed_before = arena_get_stats(failed_arena);
  string bad_url = {
      .base = (u8 *)server.url_bad,
      .len = strlen(server.url_bad),
  };

  int fail_user = 3;
  u32 bad_id = 0;
  pepper_request_t bad_req = {.url = &bad_url, .timeout_ms = 2000};
  assert(pepper_client_submit(client, failed_arena, &bad_req, &fail_user,
                              &bad_id, &err));
  assert(bad_id != 0u && err.len == 0);

  b32 failed_done = false;
  while (!failed_done) {
    pepper_poll_result_t result =
        pepper_client_poll(client, 1000u, &completion, &err);
    assert(result != PEPPER_POLL_ERROR);
    if (result != PEPPER_POLL_COMPLETE)
      continue;

    failed_done = true;
    assert(completion.id == bad_id);
    assert(completion.userdata == &fail_user);
    assert(!completion.ok);
    assert(completion.error.len > 0u);
    assert(completion.response.status_code == 0u);
    assert(completion.response.headers == null);
    assert(completion.response.body == null);
    assert(err.len == 0);
  }

  assert(arena_get_stats(failed_arena).used == failed_before.used);

  arena_t *cancel_arena = arena_new(MiB(1), KiB(64));
  arena_stats_t cancel_before = arena_get_stats(cancel_arena);
  string hang_url = {
      .base = (u8 *)server.url_hang,
      .len = strlen(server.url_hang),
  };
  int hang_user = 4;
  u32 hang_id = 0;
  pepper_request_t hang_req = {.url = &hang_url, .timeout_ms = 5000};
  assert(pepper_client_submit(client, cancel_arena, &hang_req, &hang_user,
                              &hang_id, &err));
  assert(hang_id != 0u && err.len == 0);

  while (!atomic_load(&server.hang_seen)) {
    pepper_poll_result_t result =
        pepper_client_poll(client, 10u, &completion, &err);
    assert(result == PEPPER_POLL_TIMEOUT);
    assert(err.len == 0);
    assert(completion.id == 0u);
  }

  string ok_url = {
      .base = (u8 *)server.url_ok,
      .len = strlen(server.url_ok),
  };
  int ok_user = 5;
  u32 ok_id = 0;
  pepper_request_t ok_req = {.url = &ok_url, .timeout_ms = 2000};
  assert(pepper_client_submit(client, response_arena, &ok_req, &ok_user, &ok_id,
                              &err));
  assert(ok_id != 0u && ok_id != hang_id && err.len == 0);

  assert(pepper_client_cancel(client, hang_id, &err));
  assert(err.len == 0);
  assert(arena_get_stats(cancel_arena).used == cancel_before.used);

  b32 ok_done = false;
  while (!ok_done) {
    pepper_poll_result_t result =
        pepper_client_poll(client, 1000u, &completion, &err);
    assert(result != PEPPER_POLL_ERROR);
    if (result != PEPPER_POLL_COMPLETE)
      continue;

    ok_done = true;
    assert(completion.id == ok_id);
    assert(completion.userdata == &ok_user);
    assert(completion.ok);
    assert(completion.response.status_code == 200u);
    assert(completion.response.body != null);
    assert(completion.response.body->len == 2u);
    assert(memcmp(completion.response.body->base, "ok", 2u) == 0);
    assert(err.len == 0);
  }

  assert(pepper_client_poll(client, 0u, &completion, &err) ==
         PEPPER_POLL_TIMEOUT);
  assert(completion.id == 0u && !completion.ok);
  assert(arena_get_stats(cancel_arena).used == cancel_before.used);

  assert(!pepper_client_cancel(client, hang_id, &err));
  assert(err.len > 0u);
  assert(!pepper_client_cancel(client, ok_id, &err));
  assert(err.len > 0u);
  assert(!pepper_client_cancel(client, 999999u, &err));
  assert(err.len > 0u);
  assert(!pepper_client_cancel(client, 0u, &err));
  assert(err.len > 0u);
  assert(!pepper_client_cancel(null, 1u, &err));
  assert(err.len > 0u);

  pepper_client_free(client);
  server_stop(&server);
  arena_free(cancel_arena);
  arena_free(failed_arena);
  arena_free(response_arena);
  arena_free(client_arena);
  return 0;
}
