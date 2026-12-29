# include/pepper/url.h File Reference

Percent-encoding helper for URI components.

    #include <htils/arena.h>
    #include <htils/basictypes.h>
    #include <htils/string.h>
    #include <pepper/error.h>
    #include <pepper/types.h>

## Functions

- b32 pepper_url_encode (arena_t \*arena, string_slice input, string \*out, string \*err)

  Percent-encode bytes using RFC 3986 unreserved rules.

## Detailed Description

Percent-encoding helper for URI components.

## Function Documentation

### pepper_url_encode()

`b32 pepper_url_encode (arena_t * arena, string_slice input, string * out, string * err)`

Percent-encode bytes using RFC 3986 unreserved rules.

Clears `err` on entry and zeroes `out`. Leaves RFC 3986 unreserved bytes (ASCII letters, digits, `'-'`, `'`.', `'_'`, and `'~'`) unchanged and encodes every other input byte, including NUL and UTF-8 bytes, as uppercase `XX`. The result is an arena-owned NUL-terminated string; an empty input still yields a non-null buffer holding one terminator byte. On failure `out` is zeroed and nothing is allocated in `arena`.

**Precondition**

- `arena` must be valid and cannot be null.

- `out` must be valid and cannot be null.

- When `input` has nonzero length, `input.base` must be non-null.

**Parameters**

| Parameter | Description |
|-----------|-------------|
| arena | Arena that owns the encoded string buffer.                 |
| input | Borrowed bytes to encode.                                  |
| out   | Receives the encoded string, or a zeroed value on failure. |
| err   | Optional error string, or null.                            |

**Returns**

True on success, false on a null argument, invalid input, or encoded output that cannot fit in PEPPER_URL_MAX bytes including the terminator.

