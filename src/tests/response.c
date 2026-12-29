/***********************************/

#include <assert.h>
#include <string.h>
#include <unistd.h>

#include <htils/arena.h>
#include <htils/basictypes.h>
#include <htils/darray.h>
#include <htils/string.h>

#include <pepper.h>

/***********************************/

/** @brief Initialize a non-owning string view over a literal. */
#define TEST_STRING(var, text)                                                 \
  u8 var##_bytes[] = text;                                                     \
  string var = {                                                               \
      .base = var##_bytes,                                                     \
      .len = sizeof(var##_bytes) - 1u,                                         \
  }

//
//
//

/**
 * @brief Assert a lookup returns an exact expected value.
 *
 * @param response Response to query.
 * @param name Lookup name.
 * @param expected Expected returned value.
 */
static void check_header_value(const pepper_response_t *response,
                               const cstr *name, const string *expected) {
  const string *found = pepper_response_header(response, name);
  assert(found == expected);
}

//
//
//

int main(void) {
  alarm(15);

  arena_t *arena = arena_new(MiB(1), KiB(64));
  TEST_STRING(content_type_name, "Content-Type");
  TEST_STRING(content_type_value, "text/plain");
  TEST_STRING(dup_name, "X-Dup");
  TEST_STRING(dup_value_one, "one");
  TEST_STRING(dup_value_two, "two");

  pepper_header_t *headers = null;
  da_new(arena, headers, 4);
  da_append(arena, headers,
            ((pepper_header_t){.name = &content_type_name,
                               .value = &content_type_value}));
  da_append(arena, headers,
            ((pepper_header_t){.name = &dup_name, .value = &dup_value_one}));
  da_append(arena, headers,
            ((pepper_header_t){.name = &dup_name, .value = &dup_value_two}));

  pepper_response_t response = {.headers = headers};
  arena_stats_t before = arena_get_stats(arena);

  check_header_value(&response, "content-type", &content_type_value);
  check_header_value(&response, "CONTENT-TYPE", &content_type_value);
  check_header_value(&response, "x-DUP", &dup_value_one);
  assert(pepper_response_header(&response, "content") == null);
  assert(pepper_response_header(&response, "content-type-extra") == null);
  assert(pepper_response_header(&response, "x-missing") == null);
  assert(pepper_response_header(null, "content-type") == null);
  assert(pepper_response_header(&response, null) == null);
  assert(pepper_response_header(&response, "") == null);

  pepper_response_t empty_response = {0};
  assert(pepper_response_header(&empty_response, "content-type") == null);
  assert(arena_get_stats(arena).used == before.used);

  arena_free(arena);
  return 0;
}
