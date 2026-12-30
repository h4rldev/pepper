# pepper

Pepper is an HTTP(S) client library for C built on libcurl and htils. It
provides a synchronous call and a polled background client. Responses carry
the HTTP status, final effective URL, headers parsed by pepper, and raw body
bytes allocated from caller-owned arenas.

## Quickstart

```c
/********************************/

#include <stdio.h>

#include <htils/arena.h>
#include <htils/basictypes.h>
#include <htils/darray.h>

#include <pepper.h>

/********************************/

int main(void) {
  arena_t *arena = arena_new(MiB(16), MiB(1));
  string url = string_from_cstr(arena, "https://example.com/");
  pepper_request_t request = {.url = &url};
  pepper_response_t response = {0};
  string err = {0};

  if (!pepper_request_sync(arena, &request, &response, &err)) {
    fprintf(stderr, "request failed: %.*s\n", (i32)err.len, err.base);
    arena_free(arena);
    return 1;
  }

  printf("status %u, body %llu bytes\n", response.status_code,
         response.body ? response.body->len : 0);

  u32 header_count = da_len(response.headers);
  for (u32 i = 0; i < header_count; i++)
    printf("%.*s: %.*s\n", (i32)response.headers[i].name->len,
           response.headers[i].name->base,
           (i32)response.headers[i].value->len,
           response.headers[i].value->base);


  arena_free(arena);
  return 0;
}
```

## Requests and responses

`pepper_request_t` fields are borrowed until the call returns; background
submit copies them before returning.

- `method`: `pepper_method_t`, GET when zero-initialized. Built-ins are GET,
  HEAD, POST, PUT, PATCH, DELETE, OPTIONS, TRACE, CONNECT; `HEAD` disables the
  body.
- `custom_method`: method token used only when `method == PEPPER_METHOD_CUSTOM`,
  otherwise null.
- `url`: HTTP or HTTPS, printable ASCII without spaces.
- `headers`: optional htils darray of `pepper_request_header_t`, sent in order.
- `body`: optional borrowed bytes; its base must be non-null when non-empty.
- `timeout_ms`: bounds the complete transfer, including redirects; zero selects
  `PEPPER_TIMEOUT_DEFAULT_MS`.
- `follow_redirects`: follows redirects when true; off by default.

`pepper_response_t` holds:

- `status_code`: any value from 100 to 999 is a completed response, not an
  error.
- `effective_url`: arena-owned final URL after any followed redirects, or null
  on failure.
- `headers`: arena-owned htils darray or null. Names preserve received casing;
  values are trimmed, may be empty, and duplicates remain separate entries.
- `body`: arena-owned byte string or null when empty. Transport content coding
  is decoded transparently (see Decompression); bytes may contain null bytes
  and are not parsed or terminated.

`include/pepper.h` exposes no libcurl types. Limits are defined in
`include/pepper/types.h`.

## API

Every call taking `string *err` clears it on entry and leaves it empty on
success. Failures set a borrowed static message.

### Synchronous request

```c
b32 pepper_request_sync(arena_t *arena, const pepper_request_t *request,
                        pepper_response_t *out, string *err);
```

Uses a private client and arena. On success, response data is allocated from
`arena`. On failure, `out` is zeroed and `arena` is untouched.

### Background client

```c
b32 pepper_client_new(arena_t *arena, pepper_client_t **out, string *err);
void pepper_client_free(pepper_client_t *client);
b32 pepper_client_submit(pepper_client_t *client, arena_t *response_arena,
                         const pepper_request_t *request, void *userdata,
                         u32 *out_id, string *err);
b32 pepper_client_cancel(pepper_client_t *client, u32 id, string *err);
pepper_poll_result_t pepper_client_poll(pepper_client_t *client,
                                        u32 timeout_ms,
                                        pepper_completion_t *out,
                                        string *err);
```

- `pepper_client_new` allocates a client in `arena` with one libcurl multi
  handle.
- `pepper_client_submit` copies request inputs into a per-job scratch arena and
  returns a nonzero job id plus caller `userdata`. Failed submit does not touch
  `response_arena`.
- `pepper_client_cancel` removes one pending job, frees its scratch arena, and
  produces no completion. Its response arena is untouched; unknown, completed,
  or already cancelled ids fail with a static error.
- `pepper_client_poll` drives libcurl and returns at most one completion within
  `timeout_ms`; zero is non-blocking.
- `PEPPER_POLL_COMPLETE`: completion is in `out`. On success, `response` lives
  in the job's response arena. On failure, `response` is zeroed and the
  response arena is untouched.
- `PEPPER_POLL_TIMEOUT`: no completion arrived; `out` is zeroed.
- `PEPPER_POLL_ERROR`: polling failed; `out` is zeroed and `err` explains why.
- `pepper_client_free` removes pending handles, frees per-job scratch arenas,
  and cleans up the multi handle. Pending jobs produce no completions.

## Response header lookup

```c
const string *pepper_response_header(const pepper_response_t *response,
                                     const cstr *name);
```

Looks up the first response header with an ASCII case-insensitive name match
and returns the arena-owned value. Returns null for a missing header, a null
response or name, or an empty name; allocates nothing.

## URL encoding

```c
b32 pepper_url_encode(arena_t *arena, string_slice input, string *out,
                      string *err);
```

Percent-encodes bytes using RFC 3986 unreserved rules: ASCII letters, digits,
`-`, `.`, `_`, and `~` pass unchanged, and every other byte (including NUL and
UTF-8 bytes) becomes uppercase `%XX`. Output is an arena-owned NUL-terminated
string bounded by `PEPPER_URL_MAX` including its terminator; failures leave
`out` zeroed and `arena` untouched.

## Redirects

Redirects are off by default. With `follow_redirects` true, libcurl follows up
to `PEPPER_REDIRECTS_MAX` hops using HTTP or HTTPS only. Exceeding the limit or
redirecting to another scheme fails the transfer. The returned status, headers,
and body belong to the final response; intermediate headers and bodies are
discarded. Header bytes across the chain count toward
`PEPPER_HEADERS_TOTAL_MAX`.

## Decompression

Pepper asks libcurl to accept gzip, deflate, brotli, and zstd and decodes the
response body transparently. `response.body` holds decoded bytes, bounded by
`PEPPER_BODY_MAX`; parsed headers remain the wire headers, so
`Content-Encoding` is not removed and `Content-Length` need not match
`body->len`. Decode failures fail the transfer and leave the response arena
untouched.

## Parsing response bodies

Pepper returns raw body bytes. Parse them directly on `response.body` with
htils `json_parse` from `<htils/json.h>` or `xml_parse` from
`<htils/xml.h>`; pepper has no parser API of its own.

JSON:

```c
#include <stdio.h>

#include <htils/basictypes.h>
#include <htils/json.h>
#include <htils/string.h>

#include <pepper.h>

static b32 parse_json_response(arena_t *arena,
                               const pepper_response_t *response) {
  json_error_t err = {0};
  json_value_t *root = json_parse(arena, response->body, &err);
  if (!root) {
    fprintf(stderr, "json parse failed: %s\n", err.message);
    return false;
  }

  if (root->type != JSON_OBJECT)
    return false;

  string_slice name_key = HTILS_STR_SLICE("name");
  const json_value_t *name = json_object_get(root, &name_key);
  if (!name || name->type != JSON_STRING)
    return false;

  printf("name: %.*s\n", (i32)name->as.string.len, name->as.string.base);
  return true;
}
```

XML:

```c
#include <stdio.h>

#include <htils/basictypes.h>
#include <htils/string.h>
#include <htils/xml.h>

#include <pepper.h>

static b32 parse_xml_response(arena_t *arena,
                              const pepper_response_t *response) {
  xml_error_t err = {0};
  xml_node_t *root = xml_parse(arena, response->body, &err);
  if (!root) {
    fprintf(stderr, "xml parse failed: %s\n", err.message);
    return false;
  }

  string_slice id_key = HTILS_STR_SLICE("id");
  const string *id = xml_attr(root, &id_key);
  if (id)
    printf("id: %.*s\n", (i32)id->len, id->base);

  string_slice status_key = HTILS_STR_SLICE("status");
  const xml_node_t *status = xml_child(root, &status_key);
  if (!status || status->type != XML_NODE_ELEMENT ||
      status->as.element.child_len != 1)
    return false;

  const string *text = xml_text(status->as.element.children[0]);
  if (!text)
    return false;

  printf("status: %.*s\n", (i32)text->len, text->base);
  return true;
}
```


## Errors

Errors are returned through `string *err` or `pepper_completion_t.error` as
borrowed static messages. `void pepper_error_set(string *err, const cstr
*message)` assigns a borrowed static message without allocating and ignores
null arguments.

## Memory and threading

Client state lives in the arena passed to `pepper_client_new`. Per-job scratch
arenas are allocated internally and freed when the job completes or the client
is freed. Response data is copied into the caller's response arena. Failed
transfers allocate nothing there.

A client is single-threaded. Separate clients keep no shared mutable state.
`pepper_request_sync` may be called from any thread as long as its arena is not
shared concurrently with another thread.

## Build and tests

```sh
direnv exec . conjure as debug build
direnv exec . conjure as release build
direnv exec . conjure as debug test
direnv exec . conjure as debug test request client
```

Tests live under `src/tests/`, use htils helpers, and run with ASan, UBSan,
and leak checking in the debug profile. Network tests use a loopback server.

## Documentation

The API reference is published at <https://pepper.h4rl.dev> and generated from
the Doxygen comments in `include/pepper/`. The main page is `doxy_mainpage.md`;
`Doxyfile` builds HTML into `doc/html` and DocBook into `doc/docbook`.

`scripts/gen-docs.sh` runs Doxygen and Pandoc to regenerate the Markdown API
pages under `docs/api/` for Context7. Doxygen warnings are treated as errors,
so every documented declaration must match its signature and return type. The
dev shell provides both Doxygen and Pandoc:

```sh
scripts/gen-docs.sh
```

CI regenerates the docs on GitHub and fails on Doxygen warnings or stale
tracked pages. Pushes to the default branch and tags deploy the HTML reference
to the Cloudflare Pages project `pepper-docs` with Wrangler.

## Dependencies

- `htils` (`htils-threadsafe`, public): types, arenas, strings, thread and mutex
  wrappers, test helpers.
- `libcurl` (private): HTTP transport, TLS, redirects, timeouts, and wire
  framing. Redirect protocol restriction requires libcurl 7.85 or newer.

## License

pepper is licensed under The BSD 3-Clause License - See [LICENSE](LICENSE) for more details.
