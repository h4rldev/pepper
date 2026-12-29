# include/pepper/response.h File Reference

Case-insensitive response header lookup.

    #include <htils/basictypes.h>
    #include <htils/string.h>
    #include <pepper/types.h>

## Functions

- const string \* pepper_response_header (const pepper_response_t \*response, const cstr \*name)

  Find the first response header with a given name.

## Detailed Description

Case-insensitive response header lookup.

## Function Documentation

### pepper_response_header()

`const string * pepper_response_header (const pepper_response_t * response, const cstr * name)`

Find the first response header with a given name.

Compares `name` against each response header name using ASCII case-insensitive comparison and returns the first matching arena-owned value. Allocates nothing and has no error channel.

**Precondition**

- `response` must be a valid response or null.

- `name` must be NUL-terminated or null.

**Parameters**

| Parameter | Description |
|-----------|-------------|
| response | Parsed response, or null.     |
| name     | Header name to find, or null. |

**Returns**

The first matching arena-owned value, or null when no header matches or an argument is null or `name` is empty.

