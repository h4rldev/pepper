/***********************************/

#include <arpa/inet.h>
#include <assert.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include <htils/arena.h>
#include <htils/basictypes.h>
#include <htils/json.h>
#include <htils/string.h>
#include <htils/thread.h>
#include <htils/xml.h>

#include <pepper.h>

/***********************************/

/** @brief JSON response body served by the test server. */
static const cstr *json_body =
    "{\"name\":\"pepper\",\"tags\":[\"http\",\"raw\"],\"count\":2}";

/** @brief XML response body served by the test server. */
static const cstr *xml_body =
    "<response><status>ok</status><item id=\"7\">pepper</item></response>";

/** @brief Minimal loopback HTTP server fixture for parser tests. */
typedef struct test_server {
  i32 listen_fd;         /**< Listening socket. */
  u16 port;              /**< Bound loopback port. */
  atomic_int stop;       /**< Set to stop the accept loop. */
  htils_thread_t thread; /**< Server thread. */
  cstr url_json[96];     /**< URL for the JSON route. */
  cstr url_xml[96];      /**< URL for the XML route. */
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
 * @brief Send a literal text string on a connected socket.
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
 * @brief Send a 200 response carrying a null-terminated body.
 *
 * @param fd Connected socket.
 * @param body Response body text.
 *
 * @return True when all bytes were sent.
 */
static b32 send_response(i32 fd, const cstr *body) {
  size_t size = strlen(body);
  cstr header[160];
  i32 length = snprintf(header, sizeof(header),
                        "HTTP/1.1 200 OK\r\n"
                        "Content-Length: %zu\r\n"
                        "Connection: close\r\n"
                        "\r\n",
                        size);
  if (length <= 0 || (size_t)length >= sizeof(header))
    return false;

  return send_text(fd, header) && send_all(fd, (const u8 *)body, size);
}

//
//
//

/**
 * @brief Read request headers from a connected socket.
 *
 * @param fd Connected client socket.
 * @param buf Request buffer.
 * @param cap Buffer capacity.
 *
 * @return True when the header terminator arrived.
 */
static b32 server_read_headers(i32 fd, cstr *buf, size_t cap) {
  size_t used = 0;
  while (used + 1u < cap) {
    ssize_t got = recv(fd, buf + used, cap - 1u - used, 0);
    if (got <= 0)
      return false;

    used += (size_t)got;
    buf[used] = '\0';
    if (strstr(buf, "\r\n\r\n"))
      return true;
  }

  return false;
}

//
//
//

/**
 * @brief Serve one accepted HTTP connection.
 *
 * @param fd Connected client socket.
 */
static void server_handle(i32 fd) {
  cstr request[1024];
  if (!server_read_headers(fd, request, sizeof(request)))
    return;

  if (strncmp(request, "GET /json ", 10) == 0)
    send_response(fd, json_body);
  else if (strncmp(request, "GET /xml ", 9) == 0)
    send_response(fd, xml_body);
  else {
    const cstr missing[] = "HTTP/1.1 404 Not Found\r\n"
                           "Content-Length: 0\r\n"
                           "Connection: close\r\n"
                           "\r\n";
    send_text(fd, missing);
  }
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

    server_handle(fd);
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

  assert(snprintf(server->url_json, sizeof(server->url_json),
                  "http://127.0.0.1:%u/json", (u32)server->port) > 0);
  assert(snprintf(server->url_xml, sizeof(server->url_xml),
                  "http://127.0.0.1:%u/xml", (u32)server->port) > 0);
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

/** @brief Initialize a stack string view over a literal. */
#define TEST_STRING(var, text)                                                 \
  u8 var##_bytes[] = text;                                                     \
  string var = {                                                               \
      .base = var##_bytes,                                                     \
      .len = sizeof(var##_bytes) - 1u,                                         \
  }

//
//
//

/**
 * @brief Compare a parsed string against an expected literal view.
 *
 * @param actual Parsed string, or null.
 * @param expected Expected string view.
 *
 * @return True when both have the same bytes.
 */
static b32 string_equals(const string *actual, const string *expected) {
  return actual != null && actual->len == expected->len &&
         memcmp(actual->base, expected->base, actual->len) == 0;
}

//
//
//

int main(void) {
  alarm(15);

  arena_t *arena = arena_new(MiB(1), KiB(64));
  test_server_t server;
  server_start(&server);
  string err = {0};

  string json_url = {.base = (u8 *)server.url_json,
                     .len = strlen(server.url_json)};
  pepper_request_t json_request = {.url = &json_url};
  pepper_response_t json_response = {0};
  assert(pepper_request_sync(arena, &json_request, &json_response, &err));
  assert(json_response.status_code == 200);
  assert(json_response.body != null);

  TEST_STRING(name_key, "name");
  TEST_STRING(tags_key, "tags");
  TEST_STRING(count_key, "count");
  TEST_STRING(name_value, "pepper");
  TEST_STRING(first_tag_value, "http");

  json_error_t json_err = {0};
  json_value_t *json_root = json_parse(arena, json_response.body, &json_err);
  assert(json_root != null);
  assert(json_err.message == null);
  assert(json_root->type == JSON_OBJECT);

  const json_value_t *name = json_object_get(json_root, &name_key);
  assert(name != null && name->type == JSON_STRING);
  assert(string_equals(&name->as.string, &name_value));

  const json_value_t *tags = json_object_get(json_root, &tags_key);
  assert(tags != null && tags->type == JSON_ARRAY);
  assert(tags->as.array.len == 2);
  const json_value_t *first_tag = json_array_get(tags, 0);
  assert(first_tag != null && first_tag->type == JSON_STRING);
  assert(string_equals(&first_tag->as.string, &first_tag_value));

  const json_value_t *count = json_object_get(json_root, &count_key);
  assert(count != null && count->type == JSON_INT);
  assert(count->as.integer == 2);

  string xml_url = {.base = (u8 *)server.url_xml,
                    .len = strlen(server.url_xml)};
  pepper_request_t xml_request = {.url = &xml_url};
  pepper_response_t xml_response = {0};
  assert(pepper_request_sync(arena, &xml_request, &xml_response, &err));
  assert(xml_response.status_code == 200);
  assert(xml_response.body != null);

  TEST_STRING(root_name, "response");
  TEST_STRING(status_name, "status");
  TEST_STRING(item_name, "item");
  TEST_STRING(id_name, "id");
  TEST_STRING(ok_value, "ok");
  TEST_STRING(id_value, "7");
  TEST_STRING(item_value, "pepper");

  xml_error_t xml_err = {0};
  xml_node_t *xml_root = xml_parse(arena, xml_response.body, &xml_err);
  assert(xml_root != null);
  assert(xml_err.message == null);
  assert(xml_root->type == XML_NODE_ELEMENT);
  assert(string_equals(&xml_root->as.element.name, &root_name));

  const xml_node_t *status = xml_child(xml_root, &status_name);
  assert(status != null && status->type == XML_NODE_ELEMENT);
  assert(status->as.element.child_len == 1);
  assert(string_equals(xml_text(status->as.element.children[0]), &ok_value));

  const xml_node_t *item = xml_child(xml_root, &item_name);
  assert(item != null && item->type == XML_NODE_ELEMENT);
  assert(string_equals(xml_attr(item, &id_name), &id_value));
  assert(item->as.element.child_len == 1);
  assert(string_equals(xml_text(item->as.element.children[0]), &item_value));

  server_stop(&server);
  arena_free(arena);
  return 0;
}
