# pepper

Pepper is an HTTP(S) client library for C built on libcurl and htils. It
provides a synchronous call and a polled background client. Responses carry
the HTTP status, final effective URL, headers parsed by pepper, and raw body
bytes allocated from caller-owned arenas.

## Boundary

Pepper owns outbound HTTP requests only: libcurl handles connections, TLS,
redirects, timeouts, and wire framing, while pepper validates request inputs
and parses status codes, response headers, and response bytes itself. It never
listens for or serves traffic, does not parse JSON or XML, and owns no
authentication, retry, UI, audio, or video policy.

## Public headers

### Umbrella (\ref pepper.h "pepper.h")

Include `<pepper.h>` to pull in every public header.

### Types (\ref pepper/types.h "pepper/types.h")

Defines the shared limits, \ref pepper_request_header_t, \ref pepper_header_t,
\ref pepper_method_t, \ref pepper_request_t, \ref pepper_response_t,
\ref pepper_client_t, \ref pepper_completion_t, and
\ref pepper_poll_result_t.

### Requests (\ref pepper/request.h "pepper/request.h")

Run one request synchronously with \ref pepper_request_sync. A complete HTTP
response allocates status, effective URL, headers, and body in the caller's
arena; any status from 100 to 999 is a response, not an error.

### Client (\ref pepper/client.h "pepper/client.h")

Create a multi-request client with \ref pepper_client_new, submit work with
\ref pepper_client_submit, cancel a pending job with \ref pepper_client_cancel,
drive libcurl and take one completion with \ref pepper_client_poll, and release
the client with \ref pepper_client_free.

### Response lookup (\ref pepper/response.h "pepper/response.h")

Find the first header value by ASCII case-insensitive name with
\ref pepper_response_header.

### URL encoding (\ref pepper/url.h "pepper/url.h")

Percent-encode URI components under RFC 3986 unreserved rules with
\ref pepper_url_encode.

### Errors (\ref pepper/error.h "pepper/error.h")

Set a borrowed static error message with \ref pepper_error_set.

## Contracts

- Request URLs, headers, and bodies are borrowed until the call returns;
  background submit copies them before returning. Requests use GET when the
  \c method field is zero-initialized.
- Redirects are off unless \c follow_redirects is true, and then follow up to
  \ref PEPPER_REDIRECTS_MAX hops over HTTP or HTTPS only.
- Transport content coding is decoded transparently. Response headers remain
  the wire headers, and \c body holds decoded bytes bounded by
  \ref PEPPER_BODY_MAX.
- All response memory lives in the caller's arena. Failed calls leave the
  response arena untouched and zero the output response.
- Malformed, truncated, oversized, or unsupported input fails with \c false
  and a static error string; allocation failure may abort through htils.
- A client is single-threaded. Separate clients share no mutable state, and
  \ref pepper_request_sync may run from any thread with an unshared arena.
