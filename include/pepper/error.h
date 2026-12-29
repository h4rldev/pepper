#ifndef PEPPER_ERROR_H
#define PEPPER_ERROR_H

/**
 * @file error.h
 * @brief Static error message helper.
 */

/***********************************/

#include <htils/basictypes.h>
#include <htils/string.h>

/***********************************/

/**
 * @brief Set an error to a static ASCII message.
 * @details Does not allocate. If @p err or @p message is null, does nothing.
 * The caller must ensure @p messages outlives @p err.
 *
 * @pre @p err may be null.
 *
 * @param err The error string to set, or null.
 * @param message The static message, or null.
 */
void pepper_error_set(string *err, const cstr *message);

#endif // !PEPPER_ERROR_H
