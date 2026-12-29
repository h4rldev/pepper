# include/pepper/error.h File Reference

Static error message helper.

    #include <htils/basictypes.h>
    #include <htils/string.h>

## Functions

- void pepper_error_set (string \*err, const cstr \*message)

  Set an error to a static ASCII message.

## Detailed Description

Static error message helper.

## Function Documentation

### pepper_error_set()

`void pepper_error_set (string * err, const cstr * message)`

Set an error to a static ASCII message.

Does not allocate. If `err` or `message` is null, does nothing. The caller must ensure `messages` outlives `err`.

**Precondition**

`err` may be null.

**Parameters**

| Parameter | Description |
|-----------|-------------|
| err     | The error string to set, or null. |
| message | The static message, or null.      |

