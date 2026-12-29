#ifndef PEPPER_REQUEST_H
#define PEPPER_REQUEST_H

/**
 * @file request.h
 * @brief Synchronous outbound HTTP requests with parsed responses.
 */

/***********************************/

#include <htils/arena.h>
#include <htils/basictypes.h>
#include <htils/string.h>

#include <pepper/error.h>
#include <pepper/types.h>

/***********************************/

/**
 * @brief Perform one HTTP or HTTPS request synchronously.
 * @details Clears @p err on entry. Validates @p request, sends it through
 * libcurl, and returns a parsed response: status code, final effective URL,
 * response headers, and raw body bytes. Any HTTP status in 100 to 999 is a
 * successful call with @p out filled; statuses such as 404 are not treated
 * as errors. The call fails only when arguments are invalid, the transport
 * fails, the timeout expires, response parsing fails, or a size limit in
 * @ref pepper/types.h is exceeded. On failure @p *out is zeroed, @p err
 * receives a short message when non-null, and nothing is allocated in @p
 * arena. All response data is allocated in @p arena and stays valid while
 * that arena lives.
 *
 * Request bodies and header values are borrowed until the call returns; the
 * response body is raw bytes, not copied text and not parsed. Redirects are off
 * unless @p request->follow_redirects is true, and are then followed up to @ref
 * PEPPER_REDIRECTS_MAX hops; the returned response is the final response in the
 * chain. The default timeout is @ref PEPPER_TIMEOUT_DEFAULT_MS when @p
 * request->timeout_ms is zero.
 *
 * @pre
 * - @p arena must be valid and cannot be null.
 * - @p request must be valid and cannot be null, with a valid HTTP(S) @c url
 * and consistent body fields.
 * - @p out must be valid and cannot be null.
 * - Any thread may call this; pepper keeps no shared mutable state. The arena
 * passed must not be shared with another thread while call runs.
 *
 * @param arena Arena that owns the returned response memory.
 * @param request Request description with borrowed inputs.
 * @param out Receives the parsed response, or a zeroed value on failure.
 * @param err Optional error string, or null.
 *
 * @return True on a complete HTTP response, false on validation, transport,
 * timeout, parsing, or a size-limit failure.
 */
b32 pepper_request_sync(arena_t *arena, const pepper_request_t *request,
                        pepper_response_t *out, string *err);

#endif // !PEPPER_REQUEST_H
