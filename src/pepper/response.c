/***********************************/

#include <htils/basictypes.h>
#include <htils/darray.h>
#include <htils/string.h>

#include <pepper/response.h>
#include <pepper/types.h>

/***********************************/

/**
 * @brief Match a header name against a NUL-terminated name.
 *
 * @param header_name Arena-owned header name.
 * @param name NUL-terminated name to compare.
 *
 * @return True when both names match ignoring ASCII case.
 */
static b32 pepper_header_name_matches(const string *header_name,
                                      const cstr *name) {
  for (u64 i = 0; i < header_name->len; i++) {
    u8 c = (u8)name[i];
    if (c == '\0')
      return false;

    if (c >= 'A' && c <= 'Z')
      c = (u8)(c + ('a' - 'A'));

    u8 h = header_name->base[i];
    if (h >= 'A' && h <= 'Z')
      h = (u8)(h + ('a' - 'A'));

    if (h != c)
      return false;
  }

  return name[header_name->len] == '\0';
}

//
//
//

const string *pepper_response_header(const pepper_response_t *response,
                                     const cstr *name) {
  if (!response || !name || name[0] == '\0')
    return null;

  for (u64 i = 0; i < da_len(response->headers); i++) {
    const pepper_header_t *header = &response->headers[i];
    if (pepper_header_name_matches(header->name, name))
      return header->value;
  }

  return null;
}
