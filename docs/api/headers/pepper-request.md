# include/pepper/request.h File Reference

Synchronous outbound HTTP requests with parsed responses.

    #include <htils/arena.h>
    #include <htils/basictypes.h>
    #include <htils/string.h>
    #include <pepper/error.h>
    #include <pepper/types.h>

## Functions

- b32 pepper_request_sync (arena_t \*arena, const pepper_request_t \*request, pepper_response_t \*out, string \*err)

  Perform one HTTP or HTTPS request synchronously.

## Detailed Description

Synchronous outbound HTTP requests with parsed responses.

## Function Documentation

### pepper_request_sync()

`b32 pepper_request_sync (arena_t * arena, const pepper_request_t * request, pepper_response_t * out, string * err)`

Perform one HTTP or HTTPS request synchronously.

Clears `err` on entry. Validates `request`, sends it through libcurl, and returns a parsed response: status code, final effective URL, response headers, and raw body bytes. Any HTTP status in 100 to 999 is a successful call with `out` filled; statuses such as 404 are not treated as errors. The call fails only when arguments are invalid, the transport fails, the timeout expires, response parsing fails, or a size limit in pepper/types.h is exceeded. On failure `*out` is zeroed, `err` receives a short message when non-null, and nothing is allocated in `arena`. All response data is allocated in `arena` and stays valid while that arena lives.

Request bodies and header values are borrowed until the call returns; the response body is raw bytes, not copied text and not parsed. Redirects are off unless `request->follow_redirects` is true, and are then followed up to PEPPER_REDIRECTS_MAX hops; the returned response is the final response in the chain. The default timeout is PEPPER_TIMEOUT_DEFAULT_MS when `request->timeout_ms` is zero.

**Precondition**

- `arena` must be valid and cannot be null.

- `request` must be valid and cannot be null, with a valid HTTP(S) `url` and consistent body fields.

- `out` must be valid and cannot be null.

- Any thread may call this; pepper keeps no shared mutable state. The arena passed must not be shared with another thread while call runs.

**Parameters**

| Parameter | Description |
|-----------|-------------|
| arena   | Arena that owns the returned response memory.               |
| request | Request description with borrowed inputs.                   |
| out     | Receives the parsed response, or a zeroed value on failure. |
| err     | Optional error string, or null.                             |

**Returns**

True on a complete HTTP response, false on validation, transport, timeout, parsing, or a size-limit failure.

