# pepper_header Struct Reference

One parsed response header.

`#include <types.h>`

## Data Fields

- string \* name

- string \* value

## Detailed Description

One parsed response header.

Both strings are allocated in the response's owning arena and stay valid while that arena lives. The name keeps its received case; leading and trailing optional whitespace is trimmed from the value. Empty values are valid and have length zero.

## Field Documentation

### name

`string* pepper_header::name`

Arena owned header name.

### value

`string* pepper_header::value`

Arena owned header value.

The documentation for this struct was generated from the following file:

include/pepper/types.h
