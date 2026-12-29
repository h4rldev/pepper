#ifndef PEPPER_CLIENT_H
#define PEPPER_CLIENT_H

/**
 * @file client.h
 * @brief Multi-request client with polling completions.
 */

/***********************************/

#include <htils/arena.h>
#include <htils/basictypes.h>
#include <htils/string.h>

#include <pepper/error.h>
#include <pepper/types.h>

/***********************************/

/**
 * @brief Create a multi-request client.
 * @details Clears @p err on entry. Allocates client state in @p arena and
 * initializes one libcurl multi handle. The client can hold several requests
 * in flight at once. The client must be driven by one thread at a time; use
 * separate clients for concurrent driving from separate threads.
 *
 * @pre
 * - @p arena must be valid and cannot be null.
 * - @p out must be valid and cannot be null.
 *
 * @param arena Arena that owns the client state.
 * @param out Receives the new client pointer, or null on failure.
 * @param err Optional error string, or null.
 *
 * @return True on success, false when an argument is null or libcurl cannot
 * initialize its multi handle.
 */
b32 pepper_client_new(arena_t *arena, pepper_client_t **out, string *err);

//
//
//

/**
 * @brief Destroy a client and abandon any pending jobs.
 * @details Removes every pending libcurl easy handle, frees per-job libcurl
 * state and scratch arenas, and cleans up the multi handle. Pending jobs do
 * not produce completions. The arena passed to @ref pepper_client_new is not
 * freed; the caller frees it after this call. Calling this with null does
 * nothing. The client must not be used after this call.
 *
 * @pre The client was created by @ref pepper_client_new, or is null.
 *
 * @param client Client to destroy, or null.
 */
void pepper_client_free(pepper_client_t *client);

//
//
//

/**
 * @brief Submit one background request.
 * @details Clears @p err on entry and sets @p *out_id to zero on failure.
 * Validates @p request, copies its URL, method, headers, and body into a
 * client-owned scratch arena, and adds a libcurl easy handle to the client's
 * multi handle. The caller may release all borrowed request inputs after this
 * call returns. The job id is nonzero and unique for the lifetime of the
 * client. The response is allocated only in @p response_arena, and only after
 * the job completes successfully; no bytes are allocated there during submit
 * or on failure. Failed transfers still complete through
 * @ref pepper_client_poll with @c ok false and a zeroed response.
 *
 * @pre
 * - @p client was created by @ref pepper_client_new and is not explicitly
 * freed.
 * - @p response_arena must remain alive until the job completes or the client
 * is freed.
 * - @p request must be valid and cannot be null.
 * - @p out_id must be valid and cannot be null.
 *
 * @param client Client that owns the job.
 * @param response_arena Arena that will own a successful response.
 * @param request Request description with borrowed inputs.
 * @param userdata Caller pointer returned with the completion.
 * @param out_id Receives the nonzero job id, or zero on failure.
 * @param err Optional error string, or null.
 *
 * @return True when the job is queued, false on invalid arguments, invalid
 * request fields, or libcurl setup failure.
 */
b32 pepper_client_submit(pepper_client_t *client, arena_t *response_arena,
                         const pepper_request_t *request, void *userdata,
                         u32 *out_id, string *err);

//
//
//

/**
 * @brief Cancel one pending background request.
 * @details Clears @p err on entry. Finds the pending job with @p id, removes
 * its easy handle from the multi handle, and frees its libcurl state and
 * scratch arena. The cancelled job produces no completion and its response
 * arena is untouched. Unknown, already completed, or already cancelled ids
 * fail with a static error.
 *
 * @pre
 * - @p client was created by @ref pepper_client_new and is not explicitly
 * freed.
 * - Called from the same thread that drives other calls on @p client, never
 * concurrently with another call on that client.
 *
 * @param client Client that owns the job.
 * @param id Nonzero job id returned by @ref pepper_client_submit.
 * @param err Optional error string, or null.
 *
 * @return True when the pending job was cancelled, false when an argument is
 * null or no pending job has @p id.
 */
b32 pepper_client_cancel(pepper_client_t *client, u32 id, string *err);

//
//
//

/**
 * @brief Drive the client and take one completed job, if ready.
 * @details Clears @p err on entry and zeroes @p out on entry. Performs libcurl
 * multi work, then returns at most one completed job. The call blocks no
 * longer than @p timeout_ms, and no longer than the nearest libcurl timer when
 * one is sooner; a value of zero performs no waiting. On
 * @ref PEPPER_POLL_COMPLETE, @p out describes the job: on success its response
 * is parsed and allocated in that job's response arena, and @c error is empty;
 * on transfer or parsing failure @c ok is false, @c response is zeroed, @c
 * error carries a static message, and the response arena is untouched. On
 * @ref PEPPER_POLL_TIMEOUT, @p out remains zeroed. On
 * @ref PEPPER_POLL_ERROR, @p out remains zeroed and @p err receives a message.
 *
 * @pre
 * - @p client was created by @ref pepper_client_new and is not explicitly
 * freed.
 * - @p out must be valid and cannot be null.
 * - Called from the same thread that drives other calls on @p client, never
 * concurrently with another call on that client.
 *
 * @param client Client to drive.
 * @param timeout_ms Maximum wait in milliseconds; zero is non-blocking.
 * @param out Receives one completion, or a zeroed value.
 * @param err Optional error string, or null.
 *
 * @return @ref PEPPER_POLL_COMPLETE when @p out holds a completion,
 * @ref PEPPER_POLL_TIMEOUT when none is ready, or @ref PEPPER_POLL_ERROR on an
 * argument or libcurl multi error.
 */
pepper_poll_result_t pepper_client_poll(pepper_client_t *client, u32 timeout_ms,
                                        pepper_completion_t *out, string *err);

#endif // !PEPPER_CLIENT_H
