# include/pepper/client.h File Reference

Multi-request client with polling completions.

    #include <htils/arena.h>
    #include <htils/basictypes.h>
    #include <htils/string.h>
    #include <pepper/error.h>
    #include <pepper/types.h>

## Functions

- b32 pepper_client_new (arena_t \*arena, pepper_client_t \*\*out, string \*err)

  Create a multi-request client.

- void pepper_client_free (pepper_client_t \*client)

  Destroy a client and abandon any pending jobs.

- b32 pepper_client_submit (pepper_client_t \*client, arena_t \*response_arena, const pepper_request_t \*request, void \*userdata, u32 \*out_id, string \*err)

  Submit one background request.

- b32 pepper_client_cancel (pepper_client_t \*client, u32 id, string \*err)

  Cancel one pending background request.

- pepper_poll_result_t pepper_client_poll (pepper_client_t \*client, u32 timeout_ms, pepper_completion_t \*out, string \*err)

  Drive the client and take one completed job, if ready.

## Detailed Description

Multi-request client with polling completions.

## Function Documentation

### pepper_client_cancel()

`b32 pepper_client_cancel (pepper_client_t * client, u32 id, string * err)`

Cancel one pending background request.

Clears `err` on entry. Finds the pending job with `id`, removes its easy handle from the multi handle, and frees its libcurl state and scratch arena. The cancelled job produces no completion and its response arena is untouched. Unknown, already completed, or already cancelled ids fail with a static error.

**Precondition**

- `client` was created by pepper_client_new and is not explicitly freed.

- Called from the same thread that drives other calls on `client`, never concurrently with another call on that client.

**Parameters**

| Parameter | Description |
|-----------|-------------|
| client | Client that owns the job.                        |
| id     | Nonzero job id returned by pepper_client_submit. |
| err    | Optional error string, or null.                  |

**Returns**

True when the pending job was cancelled, false when an argument is null or no pending job has `id`.

### pepper_client_free()

`void pepper_client_free (pepper_client_t * client)`

Destroy a client and abandon any pending jobs.

Removes every pending libcurl easy handle, frees per-job libcurl state and scratch arenas, and cleans up the multi handle. Pending jobs do not produce completions. The arena passed to pepper_client_new is not freed; the caller frees it after this call. Calling this with null does nothing. The client must not be used after this call.

**Precondition**

The client was created by pepper_client_new, or is null.

**Parameters**

| Parameter | Description |
|-----------|-------------|
| client | Client to destroy, or null. |

### pepper_client_new()

`b32 pepper_client_new (arena_t * arena, pepper_client_t ** out, string * err)`

Create a multi-request client.

Clears `err` on entry. Allocates client state in `arena` and initializes one libcurl multi handle. The client can hold several requests in flight at once. The client must be driven by one thread at a time; use separate clients for concurrent driving from separate threads.

**Precondition**

- `arena` must be valid and cannot be null.

- `out` must be valid and cannot be null.

**Parameters**

| Parameter | Description |
|-----------|-------------|
| arena | Arena that owns the client state.                    |
| out   | Receives the new client pointer, or null on failure. |
| err   | Optional error string, or null.                      |

**Returns**

True on success, false when an argument is null or libcurl cannot initialize its multi handle.

### pepper_client_poll()

`pepper_poll_result_t pepper_client_poll (pepper_client_t * client, u32 timeout_ms, pepper_completion_t * out, string * err)`

Drive the client and take one completed job, if ready.

Clears `err` on entry and zeroes `out` on entry. Performs libcurl multi work, then returns at most one completed job. The call blocks no longer than `timeout_ms`, and no longer than the nearest libcurl timer when one is sooner; a value of zero performs no waiting. On PEPPER_POLL_COMPLETE, `out` describes the job: on success its response is parsed and allocated in that job's response arena, and `error` is empty; on transfer or parsing failure `ok` is false, `response` is zeroed, `error` carries a static message, and the response arena is untouched. On PEPPER_POLL_TIMEOUT, `out` remains zeroed. On PEPPER_POLL_ERROR, `out` remains zeroed and `err` receives a message.

**Precondition**

- `client` was created by pepper_client_new and is not explicitly freed.

- `out` must be valid and cannot be null.

- Called from the same thread that drives other calls on `client`, never concurrently with another call on that client.

**Parameters**

| Parameter | Description |
|-----------|-------------|
| client     | Client to drive.                                    |
| timeout_ms | Maximum wait in milliseconds; zero is non-blocking. |
| out        | Receives one completion, or a zeroed value.         |
| err        | Optional error string, or null.                     |

**Returns**

PEPPER_POLL_COMPLETE when `out` holds a completion, PEPPER_POLL_TIMEOUT when none is ready, or PEPPER_POLL_ERROR on an argument or libcurl multi error.

### pepper_client_submit()

`b32 pepper_client_submit (pepper_client_t * client, arena_t * response_arena, const pepper_request_t * request, void * userdata, u32 * out_id, string * err)`

Submit one background request.

Clears `err` on entry and sets `*out_id` to zero on failure. Validates `request`, copies its URL, method, headers, and body into a client-owned scratch arena, and adds a libcurl easy handle to the client's multi handle. The caller may release all borrowed request inputs after this call returns. The job id is nonzero and unique for the lifetime of the client. The response is allocated only in `response_arena`, and only after the job completes successfully; no bytes are allocated there during submit or on failure. Failed transfers still complete through pepper_client_poll with `ok` false and a zeroed response.

**Precondition**

- `client` was created by pepper_client_new and is not explicitly freed.

- `response_arena` must remain alive until the job completes or the client is freed.

- `request` must be valid and cannot be null.

- `out_id` must be valid and cannot be null.

**Parameters**

| Parameter | Description |
|-----------|-------------|
| client         | Client that owns the job.                        |
| response_arena | Arena that will own a successful response.       |
| request        | Request description with borrowed inputs.        |
| userdata       | Caller pointer returned with the completion.     |
| out_id         | Receives the nonzero job id, or zero on failure. |
| err            | Optional error string, or null.                  |

**Returns**

True when the job is queued, false on invalid arguments, invalid request fields, or libcurl setup failure.

