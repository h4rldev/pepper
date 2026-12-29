/***********************************/

#include <htils/arena.h>
#include <htils/basictypes.h>
#include <htils/string.h>

#include <pepper/error.h>
#include <pepper/types.h>
#include <pepper/url.h>

/***********************************/

/**
 * @brief Check whether a byte is RFC 3986 unreserved.
 *
 * @param c Byte to inspect.
 *
 * @return True for ASCII letters, digits, and - . _ ~.
 */
static b32 pepper_url_unreserved(u8 c) {
  if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
      (c >= '0' && c <= '9'))
    return true;

  switch (c) {
  case '-':
  case '.':
  case '_':
  case '~':
    return true;
  default:
    return false;
  }
}

//
//
//

b32 pepper_url_encode(arena_t *arena, string_slice input, string *out,
                      string *err) {
  if (err)
    *err = (string){0};
  if (out)
    *out = (string){0};

  if (!out) {
    pepper_error_set(err, "output string is null");
    return false;
  }

  if (!arena) {
    pepper_error_set(err, "arena is null");
    return false;
  }

  if (input.len > 0 && !input.base) {
    pepper_error_set(err, "input is null");
    return false;
  }

  u64 encoded_len = 0;
  for (u64 i = 0; i < input.len; i++) {
    u64 add = pepper_url_unreserved(input.base[i]) ? 1u : 3u;
    if (encoded_len > (PEPPER_URL_MAX - 1u) - add) {
      pepper_error_set(err, "encoded URL is too large");
      return false;
    }

    encoded_len += add;
  }

  const cstr *hex = "0123456789ABCDEF";
  u8 *buf = arena_alloc(arena, u8, encoded_len + 1u);
  u64 pos = 0;
  for (u64 i = 0; i < input.len; i++) {
    u8 c = input.base[i];
    if (pepper_url_unreserved(c)) {
      buf[pos++] = c;
    } else {
      buf[pos++] = '%';
      buf[pos++] = (u8)hex[c >> 4];
      buf[pos++] = (u8)hex[c & 0x0fu];
    }
  }

  buf[encoded_len] = '\0';
  out->base = buf;
  out->len = encoded_len;
  return true;
}
