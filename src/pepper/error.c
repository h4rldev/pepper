/***********************************/

#include <string.h>

#include <htils/basictypes.h>
#include <htils/string.h>

#include <pepper/error.h>

/***********************************/

void pepper_error_set(string *err, const cstr *message) {
  if (!err || !message)
    return;

  err->base = (u8 *)message;
  err->len = strlen(message);
}
