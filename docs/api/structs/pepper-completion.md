# pepper_completion Struct Reference

One finished background request.

`#include <types.h>`

## Data Fields

- u32 id

- void \* userdata

- b32 ok

- pepper_response_t response

- string error

## Detailed Description

One finished background request.

The response is allocated in the response arena given to pepper_client_submit and is zeroed when `ok` is false. The error text is a borrowed static message and has length zero on success.

## Field Documentation

### error

`string pepper_completion::error`

Static failure text when `ok` is false.

### id

`u32 pepper_completion::id`

Job id returned by submit.

### ok

`b32 pepper_completion::ok`

True when the request produced a response.

### response

`pepper_response_t pepper_completion::response`

Parsed response when `ok` is true.

### userdata

`void* pepper_completion::userdata`

Caller pointer given to submit.

The documentation for this struct was generated from the following file:

include/pepper/types.h
