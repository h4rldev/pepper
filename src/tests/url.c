/***********************************/

#include <assert.h>
#include <string.h>
#include <unistd.h>

#include <htils/arena.h>
#include <htils/basictypes.h>
#include <htils/string.h>

#include <pepper.h>

/***********************************/

/**
 * @brief Assert one input encodes to an exact expected string.
 *
 * @param arena Arena for the encoded output.
 * @param bytes Input bytes.
 * @param len Input length.
 * @param expected Expected encoded text.
 * @param err Error string passed through.
 */
static void check_encode(arena_t *arena, const u8 *bytes, u64 len,
                         const cstr *expected, string *err) {
  string_slice input = {.base = (u8 *)bytes, .len = len};
  string out = {0};
  err->base = (u8 *)"stale";
  err->len = 5;
  assert(pepper_url_encode(arena, input, &out, err));
  assert(err->len == 0);
  assert(out.base != null);
  assert(out.len == strlen(expected));
  assert(memcmp(out.base, expected, out.len) == 0);
  assert(out.base[out.len] == '\0');
}

//
//
//

int main(void) {
  alarm(15);

  arena_t *arena = arena_new(MiB(1), KiB(64));
  string err = {0};

  const cstr *unreserved =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~";
  check_encode(arena, (const u8 *)unreserved, strlen(unreserved), unreserved,
               &err);

  const cstr *reserved = " !\"#$%&'()*+,/:;<=>?@[\\]^`{|}";
  const cstr *reserved_encoded =
      "%20%21%22%23%24%25%26%27%28%29%2A%2B%2C%2F%3A%3B%3C%3D%3E%3F%40"
      "%5B%5C%5D%5E%60%7B%7C%7D";
  check_encode(arena, (const u8 *)reserved, strlen(reserved), reserved_encoded,
               &err);

  const u8 utf8[] = {0xc3, 0xa9, 0xe2, 0x9c, 0x93};
  check_encode(arena, utf8, sizeof(utf8), "%C3%A9%E2%9C%93", &err);

  const u8 embedded_nul[] = {'a', 0x00, 'b'};
  check_encode(arena, embedded_nul, sizeof(embedded_nul), "a%00b", &err);

  string empty_out = {.base = (u8 *)"sentinel", .len = 8};
  err.base = (u8 *)"stale";
  err.len = 5;
  string_slice empty = {.base = null, .len = 0};
  assert(pepper_url_encode(arena, empty, &empty_out, &err));
  assert(err.len == 0);
  assert(empty_out.base != null);
  assert(empty_out.len == 0);
  assert(empty_out.base[0] == '\0');

  u8 large[PEPPER_URL_MAX];
  memset(large, 'a', sizeof(large));
  string large_out = {0};
  string_slice large_input = {
      .base = large,
      .len = PEPPER_URL_MAX - 1u,
  };
  assert(pepper_url_encode(arena, large_input, &large_out, &err));
  assert(err.len == 0);
  assert(large_out.len == PEPPER_URL_MAX - 1u);
  assert(large_out.base[large_out.len] == '\0');

  arena_stats_t before = arena_get_stats(arena);
  string out = {.base = (u8 *)"sentinel", .len = 8};
  err = (string){.base = (u8 *)"stale", .len = 5};
  assert(!pepper_url_encode(arena, (string_slice){.base = null, .len = 1}, &out,
                            &err));
  assert(out.base == null && out.len == 0);
  assert(err.len > 0);
  assert(arena_get_stats(arena).used == before.used);

  out = (string){.base = (u8 *)"sentinel", .len = 8};
  err = (string){.base = (u8 *)"stale", .len = 5};
  string_slice one = {.base = (u8 *)"a", .len = 1};
  assert(!pepper_url_encode(arena, one, null, &err));
  assert(err.len > 0);
  assert(arena_get_stats(arena).used == before.used);

  out = (string){.base = (u8 *)"sentinel", .len = 8};
  err = (string){.base = (u8 *)"stale", .len = 5};
  assert(!pepper_url_encode(null, one, &out, &err));
  assert(out.base == null && out.len == 0);
  assert(err.len > 0);

  out = (string){.base = (u8 *)"sentinel", .len = 8};
  err = (string){.base = (u8 *)"stale", .len = 5};
  large_input.len = PEPPER_URL_MAX;
  assert(!pepper_url_encode(arena, large_input, &out, &err));
  assert(out.base == null && out.len == 0);
  assert(err.len > 0);
  assert(arena_get_stats(arena).used == before.used);

  arena_free(arena);
  return 0;
}
