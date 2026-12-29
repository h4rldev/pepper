#ifndef PEPPER_TYPES_H
#define PEPPER_TYPES_H

/**
 * @file types.h
 * @brief Shared pepper types, limits, request, and response values.
 */

/***********************************/

#include <htils/basictypes.h>
#include <htils/string.h>

/***********************************/

/** Largest URL string in bytes, including the null terminator. */
#define PEPPER_URL_MAX 8192u

/** Largest HTTP method string in bytes, including the null terminator. */
#define PEPPER_METHOD_MAX 32u

/** Largest number of request headers on request may carry. */
#define PEPPER_REQUEST_HEADERS_MAX 128u

/** Largest header name in bytes, including the null terminator. */
#define PEPPER_HEADER_NAME_MAX 256u

/** Largest header value in bytes, including the null terminator. */
#define PEPPER_HEADER_VALUE_MAX 8192u

/** Largest number of response headers retained in one response. */
#define PEPPER_HEADERS_MAX 256u

/** Largest single response header line in bytes, including CRLF. */
#define PEPPER_HEADER_LINE_MAX                                                 \
  (PEPPER_HEADER_NAME_MAX + PEPPER_HEADER_VALUE_MAX + 16u)

/** Largest total response header bytes seen across one transfer. */
#define PEPPER_HEADERS_TOTAL_MAX (1024u * 1024u)

/** Largest response body in bytes retained in one response. */
#define PEPPER_BODY_MAX (32u * 1024u * 1024u)

/** Default request timeout in milliseconds when @c timeout_ms is zero. */
#define PEPPER_TIMEOUT_DEFAULT_MS 30000u

/** Largest number of redirects followed when @c follow_redirects is true. */
#define PEPPER_REDIRECTS_MAX 10u

//
//
//

/**
 * @brief One borrowed request header.
 */
typedef struct pepper_request_header {
  string_slice name;  /**< Header name, nonempty HTTP token. */
  string_slice value; /**< Header value, no CR or LF bytes. */
} pepper_request_header_t;

//
//
//

/**
 * @brief One parsed response header.
 * @details Both strings are allocated in the response's owning arena and stay
 * valid while that arena lives. The name keeps its received case; leading and
 * trailing optional whitespace is trimmed from the value. Empty values are
 * valid and have length zero.
 */
typedef struct pepper_header {
  string *name;  /**< Arena owned header name. */
  string *value; /**< Arena owned header value. */
} pepper_header_t;

//
//
//

/**
 * @brief HTTP request method selector.
 * @details @ref PEPPER_METHOD_GET is zero, so a zero-initialized request uses
 * GET. Use @ref PEPPER_METHOD_CUSTOM with @c custom_method for another token.
 */
typedef enum pepper_method {
  PEPPER_METHOD_GET,     /**< HTTP GET. */
  PEPPER_METHOD_HEAD,    /**< HTTP HEAD, without a response body. */
  PEPPER_METHOD_POST,    /**< HTTP POST. */
  PEPPER_METHOD_PUT,     /**< HTTP PUT. */
  PEPPER_METHOD_PATCH,   /**< HTTP PATCH. */
  PEPPER_METHOD_DELETE,  /**< HTTP DELETE. */
  PEPPER_METHOD_OPTIONS, /**< HTTP OPTIONS. */
  PEPPER_METHOD_TRACE,   /**< HTTP TRACE. */
  PEPPER_METHOD_CONNECT, /**< HTTP CONNECT. */
  PEPPER_METHOD_CUSTOM,  /**< Method token from @c custom_method. */
} pepper_method_t;

//
//
//

/**
 * @brief One outbound HTTP request.
 * @details All pointer fields are borrowed for the duration of the call. A
 * zero-initialized @c method selects GET. @c custom_method must be non-null and
 * a valid HTTP token only when @c method is @ref PEPPER_METHOD_CUSTOM, and must
 * be null otherwise. @c body may be null only when its size is zero. Request
 * headers are sent in the order given.
 */
typedef struct pepper_request {
  pepper_method_t method;    /**< HTTP method; GET is zero. */
  const cstr *custom_method; /**< Method token when @c method is
                                  @ref PEPPER_METHOD_CUSTOM, else null. */
  const string *url;         /**< HTTP or HTTPS URL. */
  const pepper_request_header_t
      *headers;         /**< Optional headers as a darray, or null. */
  const string *body;   /**< Borrowed request body, or null. */
  u32 timeout_ms;       /**< Timeout in ms, 0 for default. */
  b32 follow_redirects; /**< Follow up to @ref PEPPER_REDIRECTS_MAX redirects
                             when true. */
} pepper_request_t;

//
//
//

/**
 * @brief One parsed HTTP response.
 * @details Every pointer and string in this value is owned by the caller's
 * arena passed to @ref pepper_request_sync and stays valid while that arena
 * lives. The body is raw bytes, may contain null bytes, and is not
 * null-terminated. An empty body has @c body null and it's size zero.
 * @c effective_url is the final URL after any followed redirects and is null
 * on failure.
 */
typedef struct pepper_response {
  u16 status_code;       /**< HTTP status code, 100 to 999 on success. */
  string *effective_url; /**< Arena-owned final URL, or null on failure. */
  pepper_header_t
      *headers; /**< Arena-owned darray of headers, or null when empty. */
  string *body; /**< Arena-owned raw body bytes, or null. */
} pepper_response_t;

//
//
//

/**
 * @brief Opaque state for one multi-request client.
 */
typedef struct pepper_client pepper_client_t;

//
//
//

/**
 * @brief One finished background request.
 * @details The response is allocated in the response arena given to
 * @ref pepper_client_submit and is zeroed when @c ok is false. The error text
 * is a borrowed static message and has length zero on success.
 */
typedef struct pepper_completion {
  u32 id;                     /**< Job id returned by submit. */
  void *userdata;             /**< Caller pointer given to submit. */
  b32 ok;                     /**< True when the request produced a response. */
  pepper_response_t response; /**< Parsed response when @c ok is true. */
  string error;               /**< Static failure text when @c ok is false. */
} pepper_completion_t;

//
//
//

/**
 * @brief Result of polling a client for one completion.
 */
typedef enum pepper_poll_result {
  PEPPER_POLL_TIMEOUT,  /**< No job completed within the poll wait. */
  PEPPER_POLL_COMPLETE, /**< @c out holds one completion. */
  PEPPER_POLL_ERROR,    /**< Polling failed and @c err explains why. */
} pepper_poll_result_t;

#endif // !PEPPER_TYPES_H
