#ifndef PEPPER_URL_H
#define PEPPER_URL_H

/**
 * @file url.h
 * @brief Percent-encoding helper for URI components.
 */

/***********************************/

#include <htils/arena.h>
#include <htils/basictypes.h>
#include <htils/string.h>

#include <pepper/error.h>
#include <pepper/types.h>

/***********************************/

/**
 * @brief Percent-encode bytes using RFC 3986 unreserved rules.
 * @details Clears @p err on entry and zeroes @p out. Leaves RFC 3986
 * unreserved bytes (ASCII letters, digits, @c '-', @c '.', @c '_', and @c '~')
 * unchanged and encodes every other input byte, including NUL and UTF-8 bytes,
 * as uppercase @c %XX. The result is an arena-owned NUL-terminated string; an
 * empty input still yields a non-null buffer holding one terminator byte. On
 * failure @p out is zeroed and nothing is allocated in @p arena.
 *
 * @pre
 * - @p arena must be valid and cannot be null.
 * - @p out must be valid and cannot be null.
 * - When @p input has nonzero length, @p input.base must be non-null.
 *
 * @param arena Arena that owns the encoded string buffer.
 * @param input Borrowed bytes to encode.
 * @param out Receives the encoded string, or a zeroed value on failure.
 * @param err Optional error string, or null.
 *
 * @return True on success, false on a null argument, invalid input, or encoded
 * output that cannot fit in @ref PEPPER_URL_MAX bytes including the terminator.
 */
b32 pepper_url_encode(arena_t *arena, string_slice input, string *out,
                      string *err);

#endif // !PEPPER_URL_H
