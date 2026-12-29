#ifndef PEPPER_RESPONSE_H
#define PEPPER_RESPONSE_H

/**
 * @file response.h
 * @brief Case-insensitive response header lookup.
 */

/***********************************/

#include <htils/basictypes.h>
#include <htils/string.h>

#include <pepper/types.h>

/***********************************/

/**
 * @brief Find the first response header with a given name.
 * @details Compares @p name against each response header name using ASCII
 * case-insensitive comparison and returns the first matching arena-owned
 * value. Allocates nothing and has no error channel.
 *
 * @pre
 * - @p response must be a valid response or null.
 * - @p name must be NUL-terminated or null.
 *
 * @param response Parsed response, or null.
 * @param name Header name to find, or null.
 *
 * @return The first matching arena-owned value, or null when no header
 * matches or an argument is null or @p name is empty.
 */
const string *pepper_response_header(const pepper_response_t *response,
                                     const cstr *name);

#endif // !PEPPER_RESPONSE_H
