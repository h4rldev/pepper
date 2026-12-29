# include/pepper/types.h File Reference

Shared pepper types, limits, request, and response values.

    #include <htils/basictypes.h>
    #include <htils/string.h>

## Data Structures

- struct pepper_request_header

  One borrowed request header.

- struct pepper_header

  One parsed response header.

- struct pepper_request

  One outbound HTTP request.

- struct pepper_response

  One parsed HTTP response.

- struct pepper_completion

  One finished background request.

## Macros

- \#define PEPPER_URL_MAX   8192u

- \#define PEPPER_METHOD_MAX   32u

- \#define PEPPER_REQUEST_HEADERS_MAX   128u

- \#define PEPPER_HEADER_NAME_MAX   256u

- \#define PEPPER_HEADER_VALUE_MAX   8192u

- \#define PEPPER_HEADERS_MAX   256u

- \#define PEPPER_HEADER_LINE_MAX   (PEPPER_HEADER_NAME_MAX + PEPPER_HEADER_VALUE_MAX + 16u)

- \#define PEPPER_HEADERS_TOTAL_MAX   (1024u \* 1024u)

- \#define PEPPER_BODY_MAX   (32u \* 1024u \* 1024u)

- \#define PEPPER_TIMEOUT_DEFAULT_MS   30000u

- \#define PEPPER_REDIRECTS_MAX   10u

## Typedefs

- typedef struct pepper_request_header pepper_request_header_t

  One borrowed request header.

- typedef struct pepper_header pepper_header_t

  One parsed response header.

- typedef enum pepper_method pepper_method_t

  HTTP request method selector.

- typedef struct pepper_request pepper_request_t

  One outbound HTTP request.

- typedef struct pepper_response pepper_response_t

  One parsed HTTP response.

- typedef struct pepper_client pepper_client_t

  Opaque state for one multi-request client.

- typedef struct pepper_completion pepper_completion_t

  One finished background request.

- typedef enum pepper_poll_result pepper_poll_result_t

  Result of polling a client for one completion.

## Enumerations

- enum pepper_method { PEPPER_METHOD_GET , PEPPER_METHOD_HEAD , PEPPER_METHOD_POST , PEPPER_METHOD_PUT , PEPPER_METHOD_PATCH , PEPPER_METHOD_DELETE , PEPPER_METHOD_OPTIONS , PEPPER_METHOD_TRACE , PEPPER_METHOD_CONNECT , PEPPER_METHOD_CUSTOM }

  HTTP request method selector.

- enum pepper_poll_result { PEPPER_POLL_TIMEOUT , PEPPER_POLL_COMPLETE , PEPPER_POLL_ERROR }

  Result of polling a client for one completion.

## Detailed Description

Shared pepper types, limits, request, and response values.

## Macro Definition Documentation

### PEPPER_BODY_MAX

`#define PEPPER_BODY_MAX (32u * 1024u * 1024u)`

Largest response body in bytes retained in one response.

### PEPPER_HEADER_LINE_MAX

`#define PEPPER_HEADER_LINE_MAX (PEPPER_HEADER_NAME_MAX + PEPPER_HEADER_VALUE_MAX + 16u)`

Largest single response header line in bytes, including CRLF.

### PEPPER_HEADER_NAME_MAX

`#define PEPPER_HEADER_NAME_MAX 256u`

Largest header name in bytes, including the null terminator.

### PEPPER_HEADER_VALUE_MAX

`#define PEPPER_HEADER_VALUE_MAX 8192u`

Largest header value in bytes, including the null terminator.

### PEPPER_HEADERS_MAX

`#define PEPPER_HEADERS_MAX 256u`

Largest number of response headers retained in one response.

### PEPPER_HEADERS_TOTAL_MAX

`#define PEPPER_HEADERS_TOTAL_MAX (1024u * 1024u)`

Largest total response header bytes seen across one transfer.

### PEPPER_METHOD_MAX

`#define PEPPER_METHOD_MAX 32u`

Largest HTTP method string in bytes, including the null terminator.

### PEPPER_REDIRECTS_MAX

`#define PEPPER_REDIRECTS_MAX 10u`

Largest number of redirects followed when `follow_redirects` is true.

### PEPPER_REQUEST_HEADERS_MAX

`#define PEPPER_REQUEST_HEADERS_MAX 128u`

Largest number of request headers on request may carry.

### PEPPER_TIMEOUT_DEFAULT_MS

`#define PEPPER_TIMEOUT_DEFAULT_MS 30000u`

Default request timeout in milliseconds when `timeout_ms` is zero.

### PEPPER_URL_MAX

`#define PEPPER_URL_MAX 8192u`

Largest URL string in bytes, including the null terminator.

## Typedef Documentation

### pepper_client_t

`typedef struct pepper_client pepper_client_t`

Opaque state for one multi-request client.

### pepper_completion_t

`typedef struct pepper_completion pepper_completion_t`

One finished background request.

The response is allocated in the response arena given to pepper_client_submit and is zeroed when `ok` is false. The error text is a borrowed static message and has length zero on success.

### pepper_header_t

`typedef struct pepper_header pepper_header_t`

One parsed response header.

Both strings are allocated in the response's owning arena and stay valid while that arena lives. The name keeps its received case; leading and trailing optional whitespace is trimmed from the value. Empty values are valid and have length zero.

### pepper_method_t

`typedef enum pepper_method pepper_method_t`

HTTP request method selector.

PEPPER_METHOD_GET is zero, so a zero-initialized request uses GET. Use PEPPER_METHOD_CUSTOM with `custom_method` for another token.

### pepper_poll_result_t

`typedef enum pepper_poll_result pepper_poll_result_t`

Result of polling a client for one completion.

### pepper_request_header_t

`typedef struct pepper_request_header pepper_request_header_t`

One borrowed request header.

### pepper_request_t

`typedef struct pepper_request pepper_request_t`

One outbound HTTP request.

All pointer fields are borrowed for the duration of the call. A zero-initialized `method` selects GET. `custom_method` must be non-null and a valid HTTP token only when `method` is PEPPER_METHOD_CUSTOM, and must be null otherwise. `body` may be null only when its size is zero. Request headers are sent in the order given.

### pepper_response_t

`typedef struct pepper_response pepper_response_t`

One parsed HTTP response.

Every pointer and string in this value is owned by the caller's arena passed to pepper_request_sync and stays valid while that arena lives. The body is raw bytes, may contain null bytes, and is not null-terminated. An empty body has `body` null and it's size zero. `effective_url` is the final URL after any followed redirects and is null on failure.

## Enumeration Type Documentation

### pepper_method

`enum pepper_method`

HTTP request method selector.

PEPPER_METHOD_GET is zero, so a zero-initialized request uses GET. Use PEPPER_METHOD_CUSTOM with `custom_method` for another token.

**Enumerator**

| Enumerator | Description |
|------------|-------------|
| PEPPER_METHOD_GET     | HTTP GET.                           |
| PEPPER_METHOD_HEAD    | HTTP HEAD, without a response body. |
| PEPPER_METHOD_POST    | HTTP POST.                          |
| PEPPER_METHOD_PUT     | HTTP PUT.                           |
| PEPPER_METHOD_PATCH   | HTTP PATCH.                         |
| PEPPER_METHOD_DELETE  | HTTP DELETE.                        |
| PEPPER_METHOD_OPTIONS | HTTP OPTIONS.                       |
| PEPPER_METHOD_TRACE   | HTTP TRACE.                         |
| PEPPER_METHOD_CONNECT | HTTP CONNECT.                       |
| PEPPER_METHOD_CUSTOM  | Method token from `custom_method`.  |

### pepper_poll_result

`enum pepper_poll_result`

Result of polling a client for one completion.

**Enumerator**

| Enumerator | Description |
|------------|-------------|
| PEPPER_POLL_TIMEOUT  | No job completed within the poll wait. |
| PEPPER_POLL_COMPLETE | `out` holds one completion.            |
| PEPPER_POLL_ERROR    | Polling failed and `err` explains why. |
