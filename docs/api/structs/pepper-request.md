# pepper_request Struct Reference

One outbound HTTP request.

`#include <types.h>`

## Data Fields

- pepper_method_t method

- const cstr \* custom_method

- const string \* url

- const pepper_request_header_t \* headers

- const string \* body

- u32 timeout_ms

- b32 follow_redirects

## Detailed Description

One outbound HTTP request.

All pointer fields are borrowed for the duration of the call. A zero-initialized `method` selects GET. `custom_method` must be non-null and a valid HTTP token only when `method` is PEPPER_METHOD_CUSTOM, and must be null otherwise. `body` may be null only when its size is zero. Request headers are sent in the order given.

## Field Documentation

### body

`const string* pepper_request::body`

Borrowed request body, or null.

### custom_method

`const cstr* pepper_request::custom_method`

Method token when `method` is PEPPER_METHOD_CUSTOM, else null.

### follow_redirects

`b32 pepper_request::follow_redirects`

Follow up to PEPPER_REDIRECTS_MAX redirects when true.

### headers

`const pepper_request_header_t* pepper_request::headers`

Optional headers as a darray, or null.

### method

`pepper_method_t pepper_request::method`

HTTP method; GET is zero.

### timeout_ms

`u32 pepper_request::timeout_ms`

Timeout in ms, 0 for default.

### url

`const string* pepper_request::url`

HTTP or HTTPS URL.

The documentation for this struct was generated from the following file:

include/pepper/types.h
