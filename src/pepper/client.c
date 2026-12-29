/***********************************/

#include <limits.h>
#include <stdint.h>
#include <string.h>

#include <htils/arena.h>
#include <htils/basictypes.h>
#include <htils/darray.h>
#include <htils/string.h>
#include <htils/string_builder.h>

#include <curl/curl.h>

#include <pepper/client.h>
#include <pepper/error.h>
#include <pepper/types.h>

/***********************************/

#define PEPPER_INITIAL_BODY_CAP 4096u

/** Scratch reserve holds the growing body buffer plus header copies. */
#define PEPPER_SCRATCH_RESERVE                                                 \
  (PEPPER_BODY_MAX * 2u + PEPPER_HEADERS_TOTAL_MAX + MiB(1))

/** @brief Apply one libcurl option or fail the transfer context. */
#define PEPPER_SETOPT(easy, ctx, option, value)                                \
  do {                                                                         \
    if (curl_easy_setopt((easy), (option), (value)) != CURLE_OK) {             \
      pepper_ctx_fail((ctx), "could not configure request");                   \
      goto cleanup;                                                            \
    }                                                                          \
  } while (0)

/** @brief Per-job state shared with the libcurl callbacks. */
typedef struct pepper_transfer {
  arena_t *scratch;         /**< Internal arena for temporary response data. */
  pepper_header_t *headers; /**< Scratch header array. */
  u32 header_count;         /**< Headers collected for the current block. */
  u64 header_bytes;         /**< Total header bytes seen across the transfer. */
  u8 *line;                 /**< Header line accumulation buffer. */
  u32 line_len;             /**< Bytes currently in @c line. */
  string_builder_t *body;   /**< Scratch body builder. */
  const cstr *error;        /**< Static error text, or null. */
  b32 failed;               /**< True once a callback has failed. */
} pepper_transfer_t;

/** @brief One queued or running background request. */
typedef struct pepper_job {
  struct pepper_job *next;
  u32 id;
  void *userdata;
  arena_t *response_arena;
  arena_t *scratch;
  pepper_transfer_t xfer;
  CURL *easy;
  struct curl_slist *slist;
} pepper_job_t;

struct pepper_client {
  arena_t *arena;
  CURLM *multi;
  pepper_job_t *jobs;
  u32 next_id;
};

//
//
//

/**
 * @brief Check whether a byte is an ASCII HTTP token character.
 *
 * @param c Byte to inspect.
 *
 * @return True for ASCII token bytes.
 */
static b32 pepper_token_char(u8 c) {
  if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
      (c >= '0' && c <= '9'))
    return true;
  switch (c) {
  case '!':
  case '#':
  case '$':
  case '%':
  case '&':
  case '\'':
  case '*':
  case '+':
  case '-':
  case '.':
  case '^':
  case '_':
  case '`':
  case '|':
  case '~':
    return true;
  default:
    return false;
  }
}

//
//
//

/**
 * @brief ASCII case-insensitive prefix check.
 *
 * @param text String to inspect.
 * @param prefix Lowercase ASCII prefix.
 * @param size Number of bytes in @p prefix.
 *
 * @return True when @p text starts with @p prefix.
 */
static b32 pepper_prefix_ci(const string *text, const cstr *prefix,
                            size_t size) {
  for (size_t i = 0; i < size; i++) {
    u8 c = text->base[i];
    if (c >= 'A' && c <= 'Z')
      c = (u8)(c + ('a' - 'A'));
    if (c != (u8)prefix[i])
      return false;
  }

  return true;
}

//
//
//

/**
 * @brief Measure a string with a hard upper bound.
 *
 * @param text Null-terminated string.
 * @param max Maximum bytes including the terminator.
 * @param out_len Receives the length excluding the terminator.
 *
 * @return True when terminated before @p max bytes.
 */
static b32 pepper_cstr_len(const cstr *text, u64 max, u64 *out_len) {
  if (!text || max == 0)
    return false;

  for (u64 i = 0; i < max; i++) {
    if (text[i] == '\0') {
      *out_len = i;
      return true;
    }
  }

  return false;
}

//
//
//

/**
 * @brief Validate an HTTP or HTTPS URL within the length cap.
 *
 * @param url Borrowed URL string.
 *
 * @return True when @p url is a valid HTTP(S) URL.
 */
static b32 pepper_url_valid(const string *url) {
  if (!url || !url->base || url->len == 0 || url->len >= PEPPER_URL_MAX)
    return false;

  for (u64 i = 0; i < url->len; i++) {
    u8 c = url->base[i];
    if (c <= 0x20 || c >= 0x7f)
      return false;
  }

  if (url->len > 7 && pepper_prefix_ci(url, "http://", 7))
    return true;

  return url->len > 8 && pepper_prefix_ci(url, "https://", 8);
}

//
//
//

/**
 * @brief Validate a request method selector and optional custom token.
 *
 * @param method Borrowed method selector.
 * @param custom_method Borrowed custom method token, or null.
 *
 * @return True when the selector and custom token combination is valid.
 */
static b32 pepper_method_valid(pepper_method_t method,
                               const cstr *custom_method) {
  if (method != PEPPER_METHOD_CUSTOM) {
    if (custom_method)
      return false;

    switch (method) {
    case PEPPER_METHOD_GET:
    case PEPPER_METHOD_HEAD:
    case PEPPER_METHOD_POST:
    case PEPPER_METHOD_PUT:
    case PEPPER_METHOD_PATCH:
    case PEPPER_METHOD_DELETE:
    case PEPPER_METHOD_OPTIONS:
    case PEPPER_METHOD_TRACE:
    case PEPPER_METHOD_CONNECT:
      return true;
    default:
      return false;
    }
  }

  if (!custom_method)
    return false;

  u64 len = 0;
  if (!pepper_cstr_len(custom_method, PEPPER_METHOD_MAX, &len) || len == 0)
    return false;

  for (u64 i = 0; i < len; i++)
    if (!pepper_token_char((u8)custom_method[i]))
      return false;

  return true;
}

//
//
//

/**
 * @brief Validate an HTTP header value string.
 *
 * @param value Borrowed value slice.
 *
 * @return True when bounded and free of control bytes other than tab.
 */
static b32 pepper_header_value_valid(const string_slice value) {
  if (value.len >= PEPPER_HEADER_VALUE_MAX)
    return false;
  if (value.len > 0 && !value.base)
    return false;

  for (u64 i = 0; i < value.len; i++) {
    u8 c = value.base[i];
    if (c == '\t')
      continue;
    if (c < 0x20 || c == 0x7f)
      return false;
  }

  return true;
}

//
//
//

/**
 * @brief Validate all fields of a request.
 *
 * @param request Request to validate.
 * @param err Optional error string, or null.
 *
 * @return True when every field is within contract.
 */
static b32 pepper_request_validate(const pepper_request_t *request,
                                   string *err) {
  if (!pepper_url_valid(request->url)) {
    pepper_error_set(err, "request URL is invalid");
    return false;
  }

  if (!pepper_method_valid(request->method, request->custom_method)) {
    pepper_error_set(err, "request method is invalid");
    return false;
  }

  u64 header_count = request->headers ? da_len((void *)request->headers) : 0;
  if (header_count > PEPPER_REQUEST_HEADERS_MAX) {
    pepper_error_set(err, "too many request headers");
    return false;
  }

  for (u64 i = 0; i < header_count; i++) {
    const string_slice name = request->headers[i].name;
    const string_slice value = request->headers[i].value;
    if (!name.base || name.len == 0 || name.len >= PEPPER_HEADER_NAME_MAX) {
      pepper_error_set(err, "request header name is invalid");
      return false;
    }

    for (u64 j = 0; j < name.len; j++)
      if (!pepper_token_char(name.base[j])) {
        pepper_error_set(err, "request header name is invalid");
        return false;
      }

    if (!pepper_header_value_valid(value)) {
      pepper_error_set(err, "request header value is invalid");
      return false;
    }
  }

  if (request->body) {
    if (request->body->len > 0 && !request->body->base) {
      pepper_error_set(err, "request body is null");
      return false;
    }

    if (request->body->len > (u64)INT64_MAX) {
      pepper_error_set(err, "request body is too large");
      return false;
    }
  }

  return true;
}

//
//
//

/**
 * @brief Mark the transfer context as failed.
 *
 * @param ctx Transfer context.
 * @param message Static error text.
 */
static void pepper_ctx_fail(pepper_transfer_t *ctx, const cstr *message) {
  if (!ctx || ctx->failed)
    return;

  ctx->failed = true;
  ctx->error = message;
}

//
//
//

/**
 * @brief Copy bytes into an arena-owned string with a terminator.
 *
 * @param arena Destination arena.
 * @param bytes Bytes to copy.
 * @param len Number of bytes, may be zero.
 *
 * @return The new string, owned by @p arena.
 */
static string *pepper_string_copy(arena_t *arena, const u8 *bytes, u64 len) {
  if (len == 0) {
    string *empty = string_new(arena, 1);
    empty->len = 0;
    empty->base[0] = '\0';

    return empty;
  }

  string src = {.base = (u8 *)bytes, .len = len};
  string *out = string_dup(arena, &src);

  out->base[out->len] = '\0';
  return out;
}

//
//
//

/**
 * @brief Validate a received HTTP status line.
 *
 * @param line Status line bytes without CRLF.
 * @param len Status line length.
 *
 * @return True when the version and three digit status code are present.
 */
static b32 pepper_status_line_valid(const u8 *line, u32 len) {
  if (len < 10 || memcmp(line, "HTTP/", 5) != 0)
    return false;

  u32 pos = 5;
  while (pos < len && line[pos] != ' ') {
    u8 c = line[pos];
    if (!((c >= '0' && c <= '9') || c == '.'))
      return false;

    pos++;
  }

  if (pos == 5 || pos >= len || line[pos] != ' ' || pos + 3u >= len)
    return false;

  for (u32 i = 1; i <= 3; i++)
    if (line[pos + i] < '0' || line[pos + i] > '9')
      return false;

  return true;
}

//
//
//

/**
 * @brief Parse one complete response header line.
 *
 * @param ctx Transfer context with @c line and @c line_len set.
 *
 * @return True on success; on failure the context is marked failed.
 */
static b32 pepper_header_line(pepper_transfer_t *ctx) {
  u32 raw_len = ctx->line_len;
  if (raw_len < 2 || ctx->line[raw_len - 2] != '\r' ||
      ctx->line[raw_len - 1] != '\n') {
    pepper_ctx_fail(ctx, "malformed response header line");
    return false;
  }

  ctx->header_bytes += raw_len;
  if (ctx->header_bytes > PEPPER_HEADERS_TOTAL_MAX) {
    pepper_ctx_fail(ctx, "response headers exceed limit");
    return false;
  }

  u32 len = raw_len - 2u;
  if (len == 0)
    return true;

  if (len >= 5 && memcmp(ctx->line, "HTTP/", 5) == 0) {
    if (!pepper_status_line_valid(ctx->line, len)) {
      pepper_ctx_fail(ctx, "malformed HTTP status line");
      return false;
    }

    ctx->header_count = 0;
    if (ctx->body)
      ctx->body->str->len = 0;

    return true;
  }

  u32 colon = 0;
  while (colon < len && ctx->line[colon] != ':')
    colon++;

  if (colon == 0 || colon >= len || colon >= PEPPER_HEADER_NAME_MAX) {
    pepper_ctx_fail(ctx, "malformed response header");
    return false;
  }

  for (u32 i = 0; i < colon; i++)
    if (!pepper_token_char(ctx->line[i])) {
      pepper_ctx_fail(ctx, "malformed response header");
      return false;
    }

  u32 start = colon + 1u;
  while (start < len && (ctx->line[start] == ' ' || ctx->line[start] == '\t'))
    start++;

  u32 end = len;
  while (end > start &&
         (ctx->line[end - 1u] == ' ' || ctx->line[end - 1u] == '\t'))
    end--;

  u32 value_len = end - start;
  if (value_len >= PEPPER_HEADER_VALUE_MAX) {
    pepper_ctx_fail(ctx, "response header value too large");
    return false;
  }

  for (u32 i = start; i < end; i++) {
    u8 c = ctx->line[i];
    if (c == '\t')
      continue;

    if (c < 0x20 || c == 0x7f) {
      pepper_ctx_fail(ctx, "malformed response header value");
      return false;
    }
  }

  if (ctx->header_count >= PEPPER_HEADERS_MAX) {
    pepper_ctx_fail(ctx, "too many response headers");
    return false;
  }

  pepper_header_t header;
  header.name = pepper_string_copy(ctx->scratch, ctx->line, colon);
  header.value = pepper_string_copy(ctx->scratch, ctx->line + start, value_len);
  ctx->headers[ctx->header_count++] = header;
  return true;
}

//
//
//

/**
 * @brief libcurl header callback that accumulates parsed headers.
 *
 * @param buffer Received bytes.
 * @param size Element size.
 * @param nmemb Element count.
 * @param userdata The @ref pepper_transfer_t for this job.
 *
 * @return Bytes accepted, or zero to abort the transfer.
 */
static size_t pepper_header_cb(char *buffer, size_t size, size_t nmemb,
                               void *userdata) {
  pepper_transfer_t *ctx = userdata;
  if (!ctx || ctx->failed)
    return 0;

  if (size != 0 && nmemb > ((size_t)-1) / size) {
    pepper_ctx_fail(ctx, "response header too large");
    return 0;
  }

  size_t total = size * nmemb;
  for (size_t i = 0; i < total; i++) {
    if (ctx->line_len >= PEPPER_HEADER_LINE_MAX) {
      pepper_ctx_fail(ctx, "response header line too long");
      return 0;
    }

    u8 c = (u8)buffer[i];
    ctx->line[ctx->line_len++] = c;
    if (c == '\n') {
      if (!pepper_header_line(ctx))
        return 0;

      ctx->line_len = 0;
    }
  }

  return total;
}

//
//
//

/**
 * @brief libcurl body callback that grows a scratch buffer.
 *
 * @param data Received bytes.
 * @param size Element size.
 * @param nmemb Element count.
 * @param userdata The @ref pepper_transfer_t for this job.
 *
 * @return Bytes accepted, or zero to abort the transfer.
 */
static size_t pepper_body_cb(void *data, size_t size, size_t nmemb,
                             void *userdata) {
  pepper_transfer_t *ctx = userdata;
  if (!ctx || ctx->failed)
    return 0;

  if (size != 0 && nmemb > ((size_t)-1) / size) {
    pepper_ctx_fail(ctx, "response body too large");
    return 0;
  }

  size_t total = size * nmemb;
  if (total > 0 && !data) {
    pepper_ctx_fail(ctx, "response body is null");
    return 0;
  }

  u64 body_len = ctx->body->str->len;
  if ((u64)total > PEPPER_BODY_MAX - body_len) {
    pepper_ctx_fail(ctx, "response body too large");
    return 0;
  }

  if (total > 0) {
    string_slice chunk = string_slice_from_cstr((u8 *)data, (u64)total);
    sb_append(ctx->body, &chunk);
  }

  return total;
}

//
//
//

/**
 * @brief Copy a completed scratch transfer into a response arena.
 *
 * @param arena Destination arena.
 * @param ctx Completed transfer context.
 * @param status Valid HTTP status code.
 * @param effective_url Valid effective URL bytes.
 * @param effective_url_len Length of @p effective_url.
 * @param out Receives the parsed response.
 */
static void pepper_response_copy(arena_t *arena, pepper_transfer_t *ctx,
                                 long status, const cstr *effective_url,
                                 u64 effective_url_len,
                                 pepper_response_t *out) {
  out->effective_url =
      pepper_string_copy(arena, (const u8 *)effective_url, effective_url_len);

  if (ctx->header_count > 0) {
    da_new(arena, out->headers, ctx->header_count);
    for (u32 i = 0; i < ctx->header_count; i++) {
      pepper_header_t header;
      header.name = pepper_string_copy(arena, ctx->headers[i].name->base,
                                       ctx->headers[i].name->len);
      header.value = pepper_string_copy(arena, ctx->headers[i].value->base,
                                        ctx->headers[i].value->len);
      da_append(arena, out->headers, header);
    }
  }

  u64 body_len = ctx->body->str->len;
  if (body_len > 0) {
    string *body = string_new(arena, body_len);
    memcpy(body->base, ctx->body->str->base, (size_t)body_len);
    out->body = body;
  }

  out->status_code = (u16)status;
}

//
//
//

/**
 * @brief Configure one libcurl easy handle for a background job.
 *
 * @param job Job with a scratch arena and preallocated scratch fields.
 * @param request Borrowed request fields to copy and configure.
 * @param err Optional error string, or null.
 *
 * @return True when the easy handle is ready to add to the multi handle.
 */
static b32 pepper_job_prepare(pepper_job_t *job,
                              const pepper_request_t *request, string *err) {
  arena_t *scratch = job->scratch;
  pepper_transfer_t *ctx = &job->xfer;
  b32 ok = false;

  cstr *url = string_dup_to_cstr(scratch, request->url);
  CURL *easy = null;
  struct curl_slist *slist = null;

  u64 header_count = request->headers ? da_len((void *)request->headers) : 0;
  for (u64 i = 0; i < header_count; i++) {
    const string_slice name = request->headers[i].name;
    const string_slice value = request->headers[i].value;
    cstr *line = arena_alloc(scratch, cstr, name.len + 2u + value.len + 1u);
    memcpy(line, name.base, (size_t)name.len);

    line[name.len] = ':';
    line[name.len + 1u] = ' ';
    if (value.len > 0)
      memcpy(line + name.len + 2u, value.base, (size_t)value.len);

    line[name.len + 2u + value.len] = '\0';
    struct curl_slist *next = curl_slist_append(slist, line);
    if (!next) {
      pepper_ctx_fail(ctx, "could not build request headers");
      goto cleanup;
    }

    slist = next;
  }

  u8 *body = null;
  u64 body_len = 0;
  if (request->body && request->body->len > 0) {
    body_len = request->body->len;
    body = arena_alloc(scratch, u8, body_len);
    memcpy(body, request->body->base, (size_t)body_len);
  }

  easy = curl_easy_init();
  if (!easy) {
    pepper_ctx_fail(ctx, "could not initialize libcurl");
    goto cleanup;
  }

  u32 timeout_ms =
      request->timeout_ms ? request->timeout_ms : PEPPER_TIMEOUT_DEFAULT_MS;
  PEPPER_SETOPT(easy, ctx, CURLOPT_URL, url);
  PEPPER_SETOPT(easy, ctx, CURLOPT_ACCEPT_ENCODING, "");
  PEPPER_SETOPT(easy, ctx, CURLOPT_NOSIGNAL, 1L);
  PEPPER_SETOPT(easy, ctx, CURLOPT_FOLLOWLOCATION,
                request->follow_redirects ? 1L : 0L);
  PEPPER_SETOPT(easy, ctx, CURLOPT_MAXREDIRS, (long)PEPPER_REDIRECTS_MAX);
  PEPPER_SETOPT(easy, ctx, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
  PEPPER_SETOPT(easy, ctx, CURLOPT_TIMEOUT_MS, (long)timeout_ms);
  PEPPER_SETOPT(easy, ctx, CURLOPT_WRITEFUNCTION, pepper_body_cb);
  PEPPER_SETOPT(easy, ctx, CURLOPT_WRITEDATA, ctx);
  PEPPER_SETOPT(easy, ctx, CURLOPT_HEADERFUNCTION, pepper_header_cb);
  PEPPER_SETOPT(easy, ctx, CURLOPT_HEADERDATA, ctx);
  PEPPER_SETOPT(easy, ctx, CURLOPT_PRIVATE, job);
  if (slist)
    PEPPER_SETOPT(easy, ctx, CURLOPT_HTTPHEADER, slist);

  switch (request->method) {
  case PEPPER_METHOD_GET:
    PEPPER_SETOPT(easy, ctx, CURLOPT_HTTPGET, 1L);
    break;

  case PEPPER_METHOD_HEAD:
    PEPPER_SETOPT(easy, ctx, CURLOPT_NOBODY, 1L);
    break;

  case PEPPER_METHOD_POST:
    PEPPER_SETOPT(easy, ctx, CURLOPT_POST, 1L);
    break;

  case PEPPER_METHOD_PUT:
    PEPPER_SETOPT(easy, ctx, CURLOPT_CUSTOMREQUEST, "PUT");
    break;

  case PEPPER_METHOD_PATCH:
    PEPPER_SETOPT(easy, ctx, CURLOPT_CUSTOMREQUEST, "PATCH");
    break;

  case PEPPER_METHOD_DELETE:
    PEPPER_SETOPT(easy, ctx, CURLOPT_CUSTOMREQUEST, "DELETE");
    break;

  case PEPPER_METHOD_OPTIONS:
    PEPPER_SETOPT(easy, ctx, CURLOPT_CUSTOMREQUEST, "OPTIONS");
    break;

  case PEPPER_METHOD_TRACE:
    PEPPER_SETOPT(easy, ctx, CURLOPT_CUSTOMREQUEST, "TRACE");
    break;

  case PEPPER_METHOD_CONNECT:
    PEPPER_SETOPT(easy, ctx, CURLOPT_CUSTOMREQUEST, "CONNECT");
    break;

  case PEPPER_METHOD_CUSTOM: {
    u64 method_len = 0;
    if (!pepper_cstr_len(request->custom_method, PEPPER_METHOD_MAX,
                         &method_len)) {
      pepper_ctx_fail(ctx, "request method is invalid");
      goto cleanup;
    }

    cstr *method_copy = arena_alloc(scratch, cstr, method_len + 1u);
    memcpy(method_copy, request->custom_method, (size_t)method_len + 1u);
    PEPPER_SETOPT(easy, ctx, CURLOPT_CUSTOMREQUEST, method_copy);
    break;
  }

  default:
    pepper_ctx_fail(ctx, "request method is invalid");
    goto cleanup;
  }

  if (body_len > 0) {
    PEPPER_SETOPT(easy, ctx, CURLOPT_POSTFIELDS, body);
    PEPPER_SETOPT(easy, ctx, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)body_len);
  }

  job->easy = easy;
  job->slist = slist;
  easy = null;
  slist = null;
  ok = true;

cleanup:
  if (!ok && ctx && ctx->error)
    pepper_error_set(err, ctx->error);
  else if (!ok)
    pepper_error_set(err, "request setup failed");

  if (easy)
    curl_easy_cleanup(easy);
  if (slist)
    curl_slist_free_all(slist);

  return ok;
}

//
//
//

/**
 * @brief Remove and clean up one completed libcurl job.
 *
 * @param client Client owning the job.
 * @param job Completed job.
 */
static void pepper_job_remove(pepper_client_t *client, pepper_job_t *job) {
  pepper_job_t **link = &client->jobs;
  while (*link && *link != job)
    link = &(*link)->next;

  if (*link)
    *link = job->next;

  job->next = null;
  if (client->multi && job->easy)
    curl_multi_remove_handle(client->multi, job->easy);

  if (job->easy)
    curl_easy_cleanup(job->easy);

  if (job->slist)
    curl_slist_free_all(job->slist);

  if (job->scratch)
    arena_free(job->scratch);

  job->easy = null;
  job->slist = null;
  job->scratch = null;
}

//
//
//

/**
 * @brief Take one finished job from the multi handle if present.
 *
 * @param client Client to inspect.
 * @param out Receives the completion record.
 *
 * @return True when a finished job was taken, false when none is ready.
 */
static b32 pepper_client_take_done(pepper_client_t *client,
                                   pepper_completion_t *out) {
  int queued = 0;
  CURLMsg *msg = null;
  while ((msg = curl_multi_info_read(client->multi, &queued)) != null) {
    if (msg->msg != CURLMSG_DONE)
      continue;

    CURL *easy = msg->easy_handle;
    void *private = null;
    if (curl_easy_getinfo(easy, CURLINFO_PRIVATE, &private) != CURLE_OK ||
        !private)
      continue;

    pepper_job_t *job = private;
    CURLcode result = msg->data.result;
    i64 status = 0;
    b32 status_ok = false;
    if (!job->xfer.failed && result == CURLE_OK &&
        (curl_easy_getinfo(easy, CURLINFO_RESPONSE_CODE, &status) == CURLE_OK &&
         status >= 100 && status <= 999))
      status_ok = true;

    cstr *effective_url = null;
    u64 effective_url_len = 0;
    b32 effective_ok = false;
    if (status_ok && curl_easy_getinfo(easy, CURLINFO_EFFECTIVE_URL,
                                       &effective_url) == CURLE_OK)
      effective_ok =
          pepper_cstr_len(effective_url, PEPPER_URL_MAX, &effective_url_len) &&
          effective_url_len > 0;

    out->id = job->id;
    out->userdata = job->userdata;
    if (status_ok && effective_ok) {
      out->ok = true;
      pepper_response_copy(job->response_arena, &job->xfer, status,
                           effective_url, effective_url_len, &out->response);
    } else {
      out->ok = false;
      const cstr *message = "request failed";
      if (job->xfer.failed)
        message = job->xfer.error ? job->xfer.error : "request failed";
      else if (result != CURLE_OK)
        message = curl_easy_strerror(result);
      else if (!status_ok)
        message = "invalid HTTP response status";
      else
        message = "invalid effective URL";

      pepper_error_set(&out->error, message);
    }

    pepper_job_remove(client, job);
    return true;
  }

  return false;
}

//
//
//

b32 pepper_client_new(arena_t *arena, pepper_client_t **out, string *err) {
  if (err)
    *err = (string){0};

  if (out)
    *out = null;

  if (!out) {
    pepper_error_set(err, "output client is null");
    return false;
  }

  if (!arena) {
    pepper_error_set(err, "arena is null");
    return false;
  }

  CURLM *multi = curl_multi_init();
  if (!multi) {
    pepper_error_set(err, "could not initialize libcurl multi");
    return false;
  }

  pepper_client_t *client = arena_alloc_zeroed(arena, pepper_client_t, 1);
  client->arena = arena;
  client->multi = multi;
  client->next_id = 1;

  *out = client;
  return true;
}

void pepper_client_free(pepper_client_t *client) {
  if (!client)
    return;

  pepper_job_t *job = client->jobs;
  while (job) {
    pepper_job_t *next = job->next;
    pepper_job_remove(client, job);
    job = next;
  }

  client->jobs = null;
  if (client->multi)
    curl_multi_cleanup(client->multi);

  client->multi = null;
}

b32 pepper_client_submit(pepper_client_t *client, arena_t *response_arena,
                         const pepper_request_t *request, void *userdata,
                         u32 *out_id, string *err) {
  if (err)
    *err = (string){0};
  if (out_id)
    *out_id = 0;

  if (!client) {
    pepper_error_set(err, "client is null");
    return false;
  }

  if (!response_arena) {
    pepper_error_set(err, "response arena is null");
    return false;
  }

  if (!request) {
    pepper_error_set(err, "request is null");
    return false;
  }

  if (!out_id) {
    pepper_error_set(err, "output id is null");
    return false;
  }

  if (!pepper_request_validate(request, err))
    return false;

  arena_t *scratch = arena_new(PEPPER_SCRATCH_RESERVE, KiB(64));
  pepper_job_t *job = arena_alloc_zeroed(client->arena, pepper_job_t, 1);
  job->id = client->next_id++;
  if (client->next_id == 0)
    client->next_id = 1;
  job->userdata = userdata;
  job->response_arena = response_arena;
  job->scratch = scratch;
  job->xfer.scratch = scratch;
  job->xfer.headers =
      arena_alloc_zeroed(scratch, pepper_header_t, PEPPER_HEADERS_MAX);
  job->xfer.line = arena_alloc(scratch, u8, PEPPER_HEADER_LINE_MAX);
  job->xfer.body = sb_new(scratch, PEPPER_INITIAL_BODY_CAP);

  if (!pepper_job_prepare(job, request, err)) {
    arena_free(scratch);
    job->scratch = null;
    return false;
  }

  CURLMcode code = curl_multi_add_handle(client->multi, job->easy);
  if (code != CURLM_OK) {
    pepper_error_set(err, curl_multi_strerror(code));
    if (job->easy)
      curl_easy_cleanup(job->easy);
    if (job->slist)
      curl_slist_free_all(job->slist);
    arena_free(scratch);
    job->easy = null;
    job->slist = null;
    job->scratch = null;
    return false;
  }

  job->next = client->jobs;
  client->jobs = job;
  *out_id = job->id;
  return true;
}

b32 pepper_client_cancel(pepper_client_t *client, u32 id, string *err) {
  if (err)
    *err = (string){0};

  if (!client) {
    pepper_error_set(err, "client is null");
    return false;
  }

  pepper_job_t *job = client->jobs;
  while (job && job->id != id)
    job = job->next;

  if (!job) {
    pepper_error_set(err, "job is not pending");
    return false;
  }

  pepper_job_remove(client, job);
  return true;
}

pepper_poll_result_t pepper_client_poll(pepper_client_t *client, u32 timeout_ms,
                                        pepper_completion_t *out, string *err) {
  if (err)
    *err = (string){0};
  if (out)
    *out = (pepper_completion_t){0};

  if (!client) {
    pepper_error_set(err, "client is null");
    return PEPPER_POLL_ERROR;
  }

  if (!out) {
    pepper_error_set(err, "output completion is null");
    return PEPPER_POLL_ERROR;
  }

  int running = 0;
  CURLMcode code = curl_multi_perform(client->multi, &running);
  if (code != CURLM_OK) {
    pepper_error_set(err, curl_multi_strerror(code));
    return PEPPER_POLL_ERROR;
  }
  if (pepper_client_take_done(client, out))
    return PEPPER_POLL_COMPLETE;
  if (timeout_ms == 0 || !client->jobs)
    return PEPPER_POLL_TIMEOUT;

  int wait = timeout_ms > (u32)INT_MAX ? INT_MAX : (int)timeout_ms;
  long curl_wait = -1;
  code = curl_multi_timeout(client->multi, &curl_wait);
  if (code != CURLM_OK) {
    pepper_error_set(err, curl_multi_strerror(code));
    return PEPPER_POLL_ERROR;
  }
  if (curl_wait >= 0 && curl_wait < (long)wait)
    wait = (int)curl_wait;
  if (wait > 0) {
    code = curl_multi_poll(client->multi, null, 0, wait, null);
    if (code != CURLM_OK) {
      pepper_error_set(err, curl_multi_strerror(code));
      return PEPPER_POLL_ERROR;
    }
  }
  code = curl_multi_perform(client->multi, &running);
  if (code != CURLM_OK) {
    pepper_error_set(err, curl_multi_strerror(code));
    return PEPPER_POLL_ERROR;
  }
  if (pepper_client_take_done(client, out))
    return PEPPER_POLL_COMPLETE;
  return PEPPER_POLL_TIMEOUT;
}

#undef PEPPER_SETOPT
