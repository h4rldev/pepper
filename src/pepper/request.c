/***********************************/

#include <htils/arena.h>
#include <htils/basictypes.h>
#include <htils/string.h>

#include <pepper/client.h>
#include <pepper/error.h>
#include <pepper/request.h>
#include <pepper/types.h>

/***********************************/

b32 pepper_request_sync(arena_t *arena, const pepper_request_t *request,
                        pepper_response_t *out, string *err) {
  if (err)
    *err = (string){0};
  if (out)
    *out = (pepper_response_t){0};

  if (!out) {
    pepper_error_set(err, "output response is null");
    return false;
  }

  if (!arena) {
    pepper_error_set(err, "arena is null");
    return false;
  }

  if (!request) {
    pepper_error_set(err, "request is null");
    return false;
  }

  arena_t *client_arena = arena_new(MiB(1), KiB(64));
  pepper_client_t *client = null;
  if (!pepper_client_new(client_arena, &client, err)) {
    arena_free(client_arena);
    return false;
  }

  u32 id = 0;
  if (!pepper_client_submit(client, arena, request, null, &id, err)) {
    pepper_client_free(client);
    arena_free(client_arena);
    return false;
  }

  b32 ok = false;
  for (;;) {
    pepper_completion_t completion = {0};
    pepper_poll_result_t result =
        pepper_client_poll(client, 1000u, &completion, err);
    if (result == PEPPER_POLL_ERROR)
      break;
    if (result == PEPPER_POLL_TIMEOUT)
      continue;

    if (completion.ok) {
      *out = completion.response;
      ok = true;
    } else if (completion.error.len > 0)
      pepper_error_set(err, (const cstr *)completion.error.base);
    else
      pepper_error_set(err, "request failed");

    break;
  }

  pepper_client_free(client);
  arena_free(client_arena);
  if (!ok)
    *out = (pepper_response_t){0};

  return ok;
}
