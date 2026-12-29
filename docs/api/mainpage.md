# pepper

Pepper is an HTTP(S) client library for C built on libcurl and htils. It provides a synchronous call and a polled background client. Responses carry the HTTP status, final effective URL, headers parsed by pepper, and raw body bytes allocated from caller-owned arenas.

## Boundary

Pepper owns outbound HTTP requests only: libcurl handles connections, TLS, redirects, timeouts, and wire framing, while pepper validates request inputs and parses status codes, response headers, and response bytes itself. It never listens for or serves traffic, does not parse JSON or XML, and owns no authentication, retry, UI, audio, or video policy.

## Public headers

### Umbrella (pepper.h)

Include `<pepper.h>` to pull in every public header.

### Types (pepper/types.h)

Defines the shared limits, pepper_request_header_t, pepper_header_t, pepper_method_t, pepper_request_t, pepper_response_t, pepper_client_t, pepper_completion_t, and pepper_poll_result_t.

### Requests (pepper/request.h)

Run one request synchronously with pepper_request_sync. A complete HTTP response allocates status, effective URL, headers, and body in the caller's arena; any status from 100 to 999 is a response, not an error.

### Client (pepper/client.h)

Create a multi-request client with pepper_client_new, submit work with pepper_client_submit, cancel a pending job with pepper_client_cancel, drive libcurl and take one completion with pepper_client_poll, and release the client with pepper_client_free.

### Response lookup (pepper/response.h)

Find the first header value by ASCII case-insensitive name with pepper_response_header.

### URL encoding (pepper/url.h)

Percent-encode URI components under RFC 3986 unreserved rules with pepper_url_encode.

### Errors (pepper/error.h)

Set a borrowed static error message with pepper_error_set.

## Contracts

- Request URLs, headers, and bodies are borrowed until the call returns; background submit copies them before returning. Requests use GET when the `method` field is zero-initialized.

- Redirects are off unless `follow_redirects` is true, and then follow up to PEPPER_REDIRECTS_MAX hops over HTTP or HTTPS only.

- Transport content coding is decoded transparently. Response headers remain the wire headers, and `body` holds decoded bytes bounded by PEPPER_BODY_MAX.

- All response memory lives in the caller's arena. Failed calls leave the response arena untouched and zero the output response.

- Malformed, truncated, oversized, or unsupported input fails with `false` and a static error string; allocation failure may abort through htils.

- A client is single-threaded. Separate clients share no mutable state, and pepper_request_sync may run from any thread with an unshared arena.
