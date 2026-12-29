# pepper_request_header Struct Reference

One borrowed request header.

`#include <types.h>`

## Data Fields

- string_slice name

- string_slice value

## Detailed Description

One borrowed request header.

## Field Documentation

### name

`string_slice pepper_request_header::name`

Header name, nonempty HTTP token.

### value

`string_slice pepper_request_header::value`

Header value, no CR or LF bytes.

The documentation for this struct was generated from the following file:

include/pepper/types.h
