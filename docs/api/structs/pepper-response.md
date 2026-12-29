# pepper_response Struct Reference

One parsed HTTP response.

`#include <types.h>`

## Data Fields

- u16 status_code

- string \* effective_url

- pepper_header_t \* headers

- string \* body

## Detailed Description

One parsed HTTP response.

Every pointer and string in this value is owned by the caller's arena passed to pepper_request_sync and stays valid while that arena lives. The body is raw bytes, may contain null bytes, and is not null-terminated. An empty body has `body` null and it's size zero. `effective_url` is the final URL after any followed redirects and is null on failure.

## Field Documentation

### body

`string* pepper_response::body`

Arena-owned raw body bytes, or null.

### effective_url

`string* pepper_response::effective_url`

Arena-owned final URL, or null on failure.

### headers

`pepper_header_t* pepper_response::headers`

Arena-owned darray of headers, or null when empty.

### status_code

`u16 pepper_response::status_code`

HTTP status code, 100 to 999 on success.

The documentation for this struct was generated from the following file:

include/pepper/types.h
